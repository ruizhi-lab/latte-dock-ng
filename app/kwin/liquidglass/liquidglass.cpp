/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "liquidglass.h"

#include "core/output.h"
#include "core/rendertarget.h"
#include "core/renderviewport.h"
#include "effect/effecthandler.h"
#include "effect/effectwindow.h"
#include "opengl/glplatform.h"
#include "opengl/glutils.h"
#include "scene/backgroundeffectitem.h"
#include "scene/windowitem.h"

#include <QDBusConnection>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMatrix4x4>
#include <QVector2D>
#include <QVector4D>
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <csignal>

namespace KWin {

namespace {
constexpr qreal kMargin = 72.0;
constexpr int kLiquidGlassProtocolVersion = 5;

qint64 glassViewIdFromCaption(const QString &caption)
{
    const QString prefix = QStringLiteral("#view#");
    if (!caption.startsWith(prefix)) {
        return -1;
    }
    qsizetype i = prefix.size();
    const qsizetype start = i;
    while (i < caption.size() && caption.at(i).isDigit()) {
        ++i;
    }
    if (i == start || (i < caption.size() && !caption.at(i).isSpace())) {
        return -1;
    }
    return caption.mid(start, i - start).toLongLong();
}

const QByteArray &vertexSource()
{
    static const QByteArray source = QByteArrayLiteral(R"GLSL(#version 140

uniform mat4 modelViewProjectionMatrix;

in vec2 position;
in vec2 texcoord;

out vec2 uv;

void main(void)
{
    gl_Position = modelViewProjectionMatrix * vec4(position, 0.0, 1.0);
    uv = texcoord;
}
)GLSL");
    return source;
}

const QByteArray &blurAndSdfGlsl()
{
    static const QByteArray source = QByteArrayLiteral(R"GLSL(
vec3 tapValid(sampler2D tex, vec2 uv, vec2 uvMin, vec2 uvMax)
{
    return texture(tex, clamp(uv, uvMin, uvMax)).rgb;
}

vec3 diskBlur(sampler2D tex, vec2 uv, vec2 r, vec2 uvMin, vec2 uvMax)
{
    vec3 sum = tapValid(tex, uv, uvMin, uvMax) * 4.0;
    sum += tapValid(tex, uv + vec2(r.x, 0.0), uvMin, uvMax);
    sum += tapValid(tex, uv - vec2(r.x, 0.0), uvMin, uvMax);
    sum += tapValid(tex, uv + vec2(0.0, r.y), uvMin, uvMax);
    sum += tapValid(tex, uv - vec2(0.0, r.y), uvMin, uvMax);
    sum += tapValid(tex, uv + vec2(r.x, r.y) * 0.7071, uvMin, uvMax);
    sum += tapValid(tex, uv + vec2(-r.x, r.y) * 0.7071, uvMin, uvMax);
    sum += tapValid(tex, uv + vec2(r.x, -r.y) * 0.7071, uvMin, uvMax);
    sum += tapValid(tex, uv - vec2(r.x, r.y) * 0.7071, uvMin, uvMax);
    sum += tapValid(tex, uv + vec2(r.x * 1.7, r.y * 0.6), uvMin, uvMax) * 0.5;
    sum += tapValid(tex, uv + vec2(-r.x * 1.7, -r.y * 0.6), uvMin, uvMax) * 0.5;
    sum += tapValid(tex, uv + vec2(r.x * 0.6, -r.y * 1.7), uvMin, uvMax) * 0.5;
    sum += tapValid(tex, uv + vec2(-r.x * 0.6, r.y * 1.7), uvMin, uvMax) * 0.5;
    return sum / 14.0;
}

float sdRoundBox(vec2 p, vec2 b, vec4 radii)
{
    float r = min(p.y > 0.0 ? (p.x > 0.0 ? radii.z : radii.w) : (p.x > 0.0 ? radii.y : radii.x), min(b.x, b.y));
    vec2 q = abs(p) - b + vec2(r);
    return length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - r;
}
)GLSL");
    return source;
}

const QByteArray &frostedFragmentSource()
{
    static const QByteArray source = QByteArrayLiteral(R"GLSL(#version 140

uniform sampler2D uTex;
uniform vec2 uBackgroundSize;
uniform vec2 uPillOrigin;
uniform vec2 uPillSize;
uniform vec4 uCornerRadii;
uniform float uSaturation;
uniform float uOpacity;
uniform vec2 uValidUvMin;
uniform vec2 uValidUvMax;

in vec2 uv;

out vec4 fragColor;

)GLSL") + blurAndSdfGlsl() + QByteArrayLiteral(R"GLSL(

void main(void)
{
    vec2 localInBg = vec2(uv.x, 1.0 - uv.y) * uBackgroundSize;
    vec2 p = localInBg - (uPillOrigin + uPillSize * 0.5);
    vec2 halfSize = uPillSize * 0.5;
    float d = sdRoundBox(p, halfSize, uCornerRadii);

    float aa = max(fwidth(d), 0.6);
    float coverage = clamp(0.5 - d / aa, 0.0, 1.0);
    if (coverage <= 0.001) {
        discard;
    }

    vec2 sampleUv = vec2(localInBg.x / uBackgroundSize.x, 1.0 - localInBg.y / uBackgroundSize.y);
    vec2 blurUv = vec2(12.0 / uBackgroundSize.x, 12.0 / uBackgroundSize.y);
    vec3 color = diskBlur(uTex, sampleUv, blurUv, uValidUvMin, uValidUvMax);

    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = mix(vec3(luma), color, uSaturation);

    float alpha = coverage * uOpacity;
    fragColor = vec4(clamp(color, 0.0, 1.0) * alpha, alpha);
}
)GLSL");
    return source;
}

const QByteArray &lensFragmentSource()
{
    static const QByteArray source = QByteArrayLiteral(R"GLSL(#version 140

uniform sampler2D uTex;
uniform vec2 uBackgroundSize;
uniform vec2 uPillOrigin;
uniform vec2 uPillSize;
uniform vec4 uCornerRadii;
uniform float uMagnification;
uniform float uRimBend;
uniform float uRimWidth;
uniform float uRimStrength;
uniform float uSaturation;
uniform float uOpacity;
uniform vec3 uTintColor;
uniform float uTintOpacity;
uniform vec2 uValidUvMin;
uniform vec2 uValidUvMax;

in vec2 uv;

out vec4 fragColor;

)GLSL") + blurAndSdfGlsl() + QByteArrayLiteral(R"GLSL(

vec2 lensUv(vec2 pillPoint, vec2 originInBg, vec2 bgSize)
{
    vec2 posInBg = pillPoint + originInBg;
    return vec2(posInBg.x / bgSize.x, 1.0 - posInBg.y / bgSize.y);
}

void main(void)
{
    vec2 localInBg = vec2(uv.x, 1.0 - uv.y) * uBackgroundSize;
    vec2 originInBg = uPillOrigin + uPillSize * 0.5;
    vec2 p = localInBg - originInBg;

    vec2 halfSize = uPillSize * 0.5;
    float d = sdRoundBox(p, halfSize, uCornerRadii);

    float aa = max(fwidth(d), 0.6);
    float coverage = clamp(0.5 - d / aa, 0.0, 1.0);
    if (coverage <= 0.001) {
        discard;
    }

    vec2 grad = vec2(
        sdRoundBox(p + vec2(1.0, 0.0), halfSize, uCornerRadii) - sdRoundBox(p - vec2(1.0, 0.0), halfSize, uCornerRadii),
        sdRoundBox(p + vec2(0.0, 1.0), halfSize, uCornerRadii) - sdRoundBox(p - vec2(0.0, 1.0), halfSize, uCornerRadii));
    vec2 normal = grad / max(length(grad), 1e-4);

    float inwardDepth = max(-d, 0.0);
    float rimT = clamp(inwardDepth / max(uRimWidth, 1.0), 0.0, 1.0);
    float curve = pow(1.0 - rimT, 2.0);

    vec2 normPos = p / halfSize;
    float radial = length(normPos);
    float centerWeight = 1.0 - smoothstep(0.15, 0.95, radial);
    float localScale = mix(1.0, 1.0 / uMagnification, centerWeight);
    vec2 refractedPoint = p * localScale + normal * (uRimBend * curve);

    float dispersion = 1.1 * curve;
    vec2 uvCenter = lensUv(refractedPoint, originInBg, uBackgroundSize);
    vec2 uvRed = lensUv(refractedPoint - normal * dispersion, originInBg, uBackgroundSize);
    vec2 uvBlue = lensUv(refractedPoint + normal * dispersion, originInBg, uBackgroundSize);

    float blurScale = uTintOpacity >= 0.0 ? mix(0.75, 1.6, uTintOpacity) : 1.0;
    float blurPx = mix(5.5, 9.5, curve) * blurScale;
    vec2 blurUv = vec2(blurPx / uBackgroundSize.x, blurPx / uBackgroundSize.y);
    vec3 color = diskBlur(uTex, uvCenter, blurUv, uValidUvMin, uValidUvMax);
    float dispMix = 0.22 * curve;
    color.r = mix(color.r, texture(uTex, clamp(uvRed, uValidUvMin, uValidUvMax)).r, dispMix);
    color.b = mix(color.b, texture(uTex, clamp(uvBlue, uValidUvMin, uValidUvMax)).b, dispMix);

    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = mix(vec3(luma), color, uSaturation);

    float tintLuma = dot(uTintColor, vec3(0.299, 0.587, 0.114));
    float modeScale = mix(1.2, 0.85, smoothstep(0.3, 0.7, tintLuma));
    float haze = uTintOpacity >= 0.0 ? mix(0.02, 0.46, uTintOpacity) * mix(0.88, 1.12, 1.0 - centerWeight) : mix(0.17, 0.08, centerWeight) * modeScale;
    float topness = clamp((-p.y / max(halfSize.y, 1.0)) * 0.5 + 0.5, 0.0, 1.0);
    float sheenBand = exp(-pow((d + 12.0) / 12.0, 2.0)) * smoothstep(0.2, 0.95, topness) * 0.035 * modeScale;
    float veil = clamp(haze + sheenBand, 0.0, 0.55);
    color = mix(color, uTintColor, veil);

    float lightDir = clamp(0.5 + 0.5 * dot(normal, normalize(vec2(-0.3, -0.95))), 0.0, 1.0);
    float topInnerShadow = exp(-pow((d + 5.0) / 3.5, 2.0)) * smoothstep(0.0, 0.8, topness) * 0.09;
    color *= (1.0 - topInnerShadow);

    float specLine = exp(-pow((d + 1.4) / 1.15, 2.0));
    float specAlpha = clamp(specLine * (0.18 + 0.22 * lightDir) * uRimStrength, 0.0, 0.4);
    color = mix(color, vec3(1.0), specAlpha);

    float alpha = coverage * uOpacity;
    fragColor = vec4(clamp(color, 0.0, 1.0) * alpha, alpha);
}
)GLSL");
    return source;
}

}

LiquidGlassEffect::LiquidGlassEffect()
{
    connect(effects, &EffectsHandler::windowDeleted, this, &LiquidGlassEffect::slotWindowDeleted);
    connect(effects, &EffectsHandler::viewRemoved, this, &LiquidGlassEffect::slotViewRemoved);

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.registerObject(QStringLiteral("/LiquidGlass"), this, QDBusConnection::ExportAllSlots)) {
        m_serviceRegistered = bus.registerService(QStringLiteral("org.kde.LatteDock.LiquidGlass"));
    }
}

LiquidGlassEffect::~LiquidGlassEffect()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.unregisterObject(QStringLiteral("/LiquidGlass"));
    if (m_serviceRegistered) {
        bus.unregisterService(QStringLiteral("org.kde.LatteDock.LiquidGlass"));
    }

    effects->makeOpenGLContextCurrent();
    m_windowData.clear();
    m_lensShader.reset();
    m_frostedShader.reset();
}

int
LiquidGlassEffect::protocolVersion() const
{ return kLiquidGlassProtocolVersion; }

bool
LiquidGlassEffect::supported()
{ return effects->isOpenGLCompositing(); }

bool
LiquidGlassEffect::enabledByDefault()
{ return false; }

bool
LiquidGlassEffect::ensureShaders()
{
    if (m_shadersTried) {
        return m_shadersReady;
    }

    m_shadersTried = true;
    if (!effects->makeOpenGLContextCurrent()) {
        return false;
    }

    m_lensShader = ShaderManager::instance()->generateCustomShader(ShaderTraits(), vertexSource(), lensFragmentSource());
    m_frostedShader = ShaderManager::instance()->generateCustomShader(ShaderTraits(), vertexSource(), frostedFragmentSource());
    m_shadersReady = m_lensShader && m_frostedShader;
    return m_shadersReady;
}

void
LiquidGlassEffect::prePaintScreen(ScreenPrePaintData &data)
{
    m_currentView = data.view;
    effects->prePaintScreen(data);
}

void
LiquidGlassEffect::setRegion(int pid,
                             qint64 token,
                             qint64 viewId,
                             double viewWidth,
                             double viewHeight,
                             double screenX,
                             double screenY,
                             double x,
                             double y,
                             double width,
                             double height,
                             double radius,
                             bool topLeftCorner,
                             bool topRightCorner,
                             bool bottomLeftCorner,
                             bool bottomRightCorner,
                             bool active,
                             int material,
                             double tintR,
                             double tintG,
                             double tintB,
                             double tintOpacity)
{
    if (pid <= 0 || token == 0) {
        return;
    }

    if (!active) {
        auto pidIt = m_regions.find(pid);
        if (pidIt != m_regions.end()) {
            pidIt->remove(token);
            if (pidIt->isEmpty()) {
                m_regions.erase(pidIt);
            }
        }
        effects->addRepaintFull();
        return;
    }

    for (auto it = m_regions.begin(); it != m_regions.end();) {
        const int otherPid = it.key();
        if (otherPid != pid && ::kill(otherPid, 0) != 0 && errno == ESRCH) {
            it = m_regions.erase(it);
        } else {
            ++it;
        }
    }

    if (width < 8.0 || height < 8.0) {
        return;
    }

    const auto clampedRadius = static_cast<float>(std::clamp(radius, 0.0, std::min(width, height) * 0.5));
    LiquidGlassRegion region;
    region.token = token;
    region.viewId = viewId;
    region.viewSize = QSizeF(viewWidth, viewHeight);
    region.screenOrigin = QPointF(screenX, screenY);
    region.localRect = QRectF(x, y, width, height);
    region.cornerRadii = QVector4D(topLeftCorner ? clampedRadius : 0.0f,
                                   topRightCorner ? clampedRadius : 0.0f,
                                   bottomRightCorner ? clampedRadius : 0.0f,
                                   bottomLeftCorner ? clampedRadius : 0.0f);
    region.material = material == 1 ? 1 : 0;
    region.tintR = static_cast<float>(tintR);
    region.tintG = static_cast<float>(tintG);
    region.tintB = static_cast<float>(tintB);
    region.tintOpacity = tintOpacity < 0.0 ? -1.0f : static_cast<float>(std::clamp(tintOpacity, 0.0, 1.0));

    const QRectF localRect = region.localRect;
    m_regions[pid].insert(token, region);

    const QList<EffectWindow *> stacking = effects->stackingOrder();
    for (EffectWindow *w : stacking) {
        if (w && w->pid() == pid && w->isDock()) {
            const MatchResult match = matchRegion(w);
            if (match.region && match.region->token == token) {
                const QRectF globalQ = match.globalPillRect;
                effects->addRepaint(RectF(globalQ.x(), globalQ.y(), globalQ.width(), globalQ.height()).grownBy(QMarginsF(90, 90, 90, 90)));
                if (auto dataIt = m_windowData.find(w); dataIt != m_windowData.end() && dataIt->second.effectItem) {
                    dataIt->second.effectItem->setEffectBoundingRect(RectF(localRect.x(), localRect.y(), localRect.width(), localRect.height()));
                }
            }
        }
    }
}

void
LiquidGlassEffect::setOptics(double magnification, double rimBend, double sharpness, double rimStrength)
{
    m_magnification = std::clamp(magnification, 0.9, 1.3);
    m_rimBend = std::clamp(rimBend, -60.0, 60.0);
    m_sharpness = std::clamp(sharpness, 0.0, 1.0);
    m_rimStrength = std::clamp(rimStrength, 0.0, 2.0);
    effects->addRepaintFull();
}

QString
LiquidGlassEffect::diagnostics() const
{
    QJsonObject obj;
    obj.insert(QStringLiteral("shadersReady"), m_shadersReady);
    obj.insert(QStringLiteral("shadersTried"), m_shadersTried);
    obj.insert(QStringLiteral("trackedWindows"), static_cast<qint64>(m_windowData.size()));
    int regionCount = 0;
    for (auto it = m_regions.cbegin(); it != m_regions.cend(); ++it) {
        regionCount += it->size();
    }
    obj.insert(QStringLiteral("regions"), regionCount);
    obj.insert(QStringLiteral("serviceRegistered"), m_serviceRegistered);
    obj.insert(QStringLiteral("protocolVersion"), protocolVersion());
    return QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

LiquidGlassEffect::MatchResult
LiquidGlassEffect::matchRegion(EffectWindow *w) const
{
    MatchResult result;
    if (!w || w->pid() <= 0) {
        return result;
    }

    const auto pidIt = m_regions.constFind(static_cast<int>(w->pid()));
    if (pidIt == m_regions.constEnd()) {
        return result;
    }

    const qint64 viewId = glassViewIdFromCaption(w->caption());
    if (viewId <= 0) {
        return result;
    }

    const RectF bufferGeo = w->bufferGeometry();
    for (auto it = pidIt->constBegin(); it != pidIt->constEnd(); ++it) {
        const LiquidGlassRegion &region = it.value();
        if (region.viewId != viewId) {
            continue;
        }
        if (region.viewSize.width() > 1.0 && qAbs(bufferGeo.width() - region.viewSize.width()) > 4.0) {
            continue;
        }
        if (region.viewSize.height() > 1.0 && qAbs(bufferGeo.height() - region.viewSize.height()) > 4.0) {
            continue;
        }
        if (w->screen()) {
            const QPointF screenOrigin = w->screen()->geometry().topLeft();
            if (qAbs(screenOrigin.x() - region.screenOrigin.x()) > 4.0 || qAbs(screenOrigin.y() - region.screenOrigin.y()) > 4.0) {
                continue;
            }
        }

        const QPointF base = w->pos() + (bufferGeo.topLeft() - w->frameGeometry().topLeft());
        const QRectF local = region.localRect;
        result.region = &region;
        result.globalPillRect = QRectF(base.x() + local.x(), base.y() + local.y(), local.width(), local.height());
        return result;
    }

    return result;
}

bool
LiquidGlassEffect::shouldRenderWindow(const EffectWindow *w, int mask, const WindowPaintData &data) const
{
    if (!w || w->isDesktop() || w->opacity() <= 0.0) {
        return false;
    }

    if (effects->activeFullScreenEffect() && !w->data(WindowForceBlurRole).toBool()) {
        return false;
    }

    const bool scaled = !qFuzzyCompare(data.xScale(), 1.0) || !qFuzzyCompare(data.yScale(), 1.0);
    const bool translated = data.xTranslation() || data.yTranslation();
    if ((scaled || translated || (mask & PAINT_WINDOW_TRANSFORMED)) && !w->data(WindowForceBlurRole).toBool()) {
        return false;
    }

    return true;
}

void
LiquidGlassEffect::updateEffectItem(EffectWindow *w, const LiquidGlassRegion &region)
{
    auto &windowData = m_windowData[w];
    if (!windowData.effectItem && w->windowItem()) {
        windowData.effectItem = std::make_unique<BackgroundEffectItem>(w->windowItem());
        windowData.effectItem->setPixelsToExpandRepaintsBelowOpaqueRegions(64);
    }
    if (windowData.effectItem) {
        const QRectF local = region.localRect;
        windowData.effectItem->setEffectBoundingRect(RectF(local.x(), local.y(), local.width(), local.height()));
    }
}

void
LiquidGlassEffect::removeWindowData(EffectWindow *w)
{
    auto it = m_windowData.find(w);
    if (it != m_windowData.end()) {
        effects->makeOpenGLContextCurrent();
        m_windowData.erase(it);
    }
}

void
LiquidGlassEffect::slotWindowDeleted(EffectWindow *w)
{ removeWindowData(w); }

void
LiquidGlassEffect::slotViewRemoved(KWin::RenderView *view)
{
    effects->makeOpenGLContextCurrent();
    for (auto &entry : m_windowData) {
        entry.second.render.erase(view);
    }
}

LiquidGlassDrawResult
LiquidGlassEffect::drawWindow(const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *w, int mask, const Region &deviceRegion, WindowPaintData &data)
{
    const MatchResult match = matchRegion(w);
    if (match.region && shouldRenderWindow(w, mask, data)) {
        renderLens(renderTarget, viewport, w, *match.region, match.globalPillRect, data, deviceRegion);
    } else if (m_windowData.find(w) != m_windowData.end()) {
        removeWindowData(w);
    }

#if LATTE_LIQUID_GLASS_KWIN68_DRAW
    return effects->drawWindow(renderTarget, viewport, w, mask, deviceRegion, data);
#else
    effects->drawWindow(renderTarget, viewport, w, mask, deviceRegion, data);
#endif
}

bool
LiquidGlassEffect::renderLens(const RenderTarget &renderTarget,
                              const RenderViewport &viewport,
                              EffectWindow *w,
                              const LiquidGlassRegion &region,
                              const QRectF &globalPillRect,
                              const WindowPaintData &data,
                              const Region &deviceRegion)
{
    if (!m_currentView || !renderTarget.framebuffer() || !ensureShaders()) {
        return false;
    }

    updateEffectItem(w, region);

    const RectF expandedF(globalPillRect.x() - kMargin, globalPillRect.y() - kMargin, globalPillRect.width() + 2.0 * kMargin, globalPillRect.height() + 2.0 * kMargin);
    const Rect backgroundRect = expandedF.rounded();
    const Rect scaledBackgroundRect = RectF(backgroundRect.scaled(viewport.scale())).rounded();
    if (backgroundRect.width() < 16 || backgroundRect.height() < 16 || scaledBackgroundRect.width() < 4 || scaledBackgroundRect.height() < 4) {
        return false;
    }

    LiquidGlassRenderBuffers &buffers = m_windowData[w].render[m_currentView];
    GLenum textureFormat = renderTarget.texture() ? renderTarget.texture()->internalFormat() : GL_RGBA8;
    const QSize textureSize(backgroundRect.width(), backgroundRect.height());

    if (!buffers.texture || buffers.size != textureSize || buffers.texture->internalFormat() != static_cast<GLenum>(textureFormat)) {
        buffers.framebuffer.reset();
        buffers.texture.reset();

        auto texture = GLTexture::allocate(textureFormat, textureSize);
        if (!texture) {
            return false;
        }
        texture->setFilter(GL_LINEAR);
        texture->setWrapMode(GL_CLAMP_TO_EDGE);

        auto framebuffer = std::make_unique<GLFramebuffer>(texture.get());
        if (!framebuffer->valid()) {
            return false;
        }
        GLFramebuffer::pushFramebuffer(framebuffer.get());
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        GLFramebuffer::popFramebuffer();

        buffers.texture = std::move(texture);
        buffers.framebuffer = std::move(framebuffer);
        buffers.size = textureSize;
        buffers.validTextureRect = QRect();
    }

    // Like KWin's BlurEffect, cache background across frames and only update damage
    // rects that KWin repainted this frame; copying sourceRect wholesale pulls stale
    // composited dock pixels (icons, rim) from renderTarget into the sampled texture.
    const Region dirtyRegion = viewport.mapFromDeviceCoordinatesContained(deviceRegion) & backgroundRect;
    for (const Rect &dirtyRect : dirtyRegion.rects()) {
        buffers.framebuffer->blitFromRenderTarget(renderTarget, viewport, dirtyRect, dirtyRect.translated(-backgroundRect.x(), -backgroundRect.y()));
        buffers.validTextureRect |= QRect(dirtyRect.x() - backgroundRect.x(), dirtyRect.y() - backgroundRect.y(), dirtyRect.width(), dirtyRect.height());
    }

    if (buffers.validTextureRect.isEmpty()) {
        return false;
    }

    GLVertexBuffer *vbo = GLVertexBuffer::streamingBuffer();
    vbo->reset();
    vbo->setAttribLayout(std::span(GLVertexBuffer::GLVertex2DLayout), sizeof(GLVertex2D));

    const float x1 = static_cast<float>(scaledBackgroundRect.width());
    const float y1 = static_cast<float>(scaledBackgroundRect.height());
    if (auto result = vbo->map<GLVertex2D>(6)) {
        auto map = *result;
        const float xs[6] = { 0.0f, x1, 0.0f, 0.0f, x1, x1 };
        const float ys[6] = { 0.0f, y1, y1, 0.0f, y1, 0.0f };
        const float txs[6] = { 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f };
        const float tys[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f };
        for (int i = 0; i < 6; ++i) {
            map[i] = GLVertex2D{ .position = QVector2D(xs[i], ys[i]), .texcoord = QVector2D(txs[i], tys[i]) };
        }
        vbo->unmap();
    } else {
        return false;
    }

    vbo->bindArrays();

    const bool frosted = region.material == 1;
    GLShader *activeShader = (frosted ? m_frostedShader : m_lensShader).get();
    ShaderManager::instance()->pushShader(activeShader);
    QMatrix4x4 mvp = viewport.projectionMatrix();
    mvp.translate(scaledBackgroundRect.x(), scaledBackgroundRect.y());

    activeShader->setUniform("modelViewProjectionMatrix", mvp);
    activeShader->setUniform("uBackgroundSize", QVector2D(static_cast<float>(backgroundRect.width()), static_cast<float>(backgroundRect.height())));

    // Clamp sampling to the texture bounding rect populated by blitted damage rects
    // so taps never reach unwritten texels.
    const float bgW = static_cast<float>(backgroundRect.width());
    const float bgH = static_cast<float>(backgroundRect.height());
    const QRect &valid = buffers.validTextureRect;
    const float srcLeft = static_cast<float>(valid.x());
    const float srcTop = static_cast<float>(valid.y());
    const float srcRight = srcLeft + static_cast<float>(valid.width());
    const float srcBottom = srcTop + static_cast<float>(valid.height());
    const float minU = std::clamp(srcLeft / bgW + 0.5f / bgW, 0.0f, 1.0f);
    const float maxU = std::clamp(srcRight / bgW - 0.5f / bgW, minU, 1.0f);
    const float minV = std::clamp(1.0f - srcBottom / bgH + 0.5f / bgH, 0.0f, 1.0f);
    const float maxV = std::clamp(1.0f - srcTop / bgH - 0.5f / bgH, minV, 1.0f);
    const QVector2D validUvMin(minU, minV);
    const QVector2D validUvMax(maxU, maxV);
    activeShader->setUniform("uValidUvMin", validUvMin);
    activeShader->setUniform("uValidUvMax", validUvMax);

    const QPointF pillOriginInBg(globalPillRect.x() - backgroundRect.x(), globalPillRect.y() - backgroundRect.y());
    activeShader->setUniform("uPillOrigin", QVector2D(static_cast<float>(pillOriginInBg.x()), static_cast<float>(pillOriginInBg.y())));
    activeShader->setUniform("uPillSize", QVector2D(static_cast<float>(globalPillRect.width()), static_cast<float>(globalPillRect.height())));
    activeShader->setUniform("uCornerRadii", region.cornerRadii);

    if (!frosted) {
        activeShader->setUniform("uMagnification", static_cast<float>(m_magnification));
        activeShader->setUniform("uRimBend", static_cast<float>(m_rimBend));
        activeShader->setUniform("uRimWidth", static_cast<float>(std::clamp(std::min(globalPillRect.width(), globalPillRect.height()) * 0.34, 14.0, 28.0)));
        activeShader->setUniform("uRimStrength", static_cast<float>(m_rimStrength));
        activeShader->setUniform("uSaturation", 1.05f);
        activeShader->setUniform("uTintColor", QVector3D(region.tintR, region.tintG, region.tintB));
        activeShader->setUniform("uTintOpacity", region.tintOpacity);
    } else {
        activeShader->setUniform("uSaturation", 1.5f);
    }

    const float opacity = static_cast<float>(std::clamp(w->opacity() * data.opacity(), 0.0, 1.0));
    activeShader->setUniform("uOpacity", opacity);

    glActiveTexture(GL_TEXTURE0);
    buffers.texture->bind();
    activeShader->setUniform("uTex", 0);

    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    const Region scissorRegion = viewport.transform().map(deviceRegion & renderTarget.transformedRect(), renderTarget.transformedSize());
    if (scissorRegion.isEmpty()) {
        vbo->unbindArrays();
        glDisable(GL_BLEND);
        ShaderManager::instance()->popShader();
        return true;
    }
    const bool hadScissorTest = glIsEnabled(GL_SCISSOR_TEST);
    if (!hadScissorTest) {
        glEnable(GL_SCISSOR_TEST);
    }
    vbo->draw(scissorRegion, GL_TRIANGLES, 0, 6, true);
    if (!hadScissorTest) {
        glDisable(GL_SCISSOR_TEST);
    }

    glDisable(GL_BLEND);
    ShaderManager::instance()->popShader();
    vbo->unbindArrays();

    return true;
}

}
