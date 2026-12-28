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
constexpr int kBlurIterations = 3;
constexpr float kBlurOffset = 0.8f;
constexpr int kFrostBlurIterations = 5;
constexpr float kFrostBlurOffset = 1.5f;

const QByteArray kVertexSource = QByteArrayLiteral(R"GLSL(#version 140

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

const QByteArray kDownsampleSource = QByteArrayLiteral(R"GLSL(#version 140

uniform sampler2D texUnit;
uniform float offset;
uniform vec2 halfpixel;

in vec2 uv;

out vec4 fragColor;

void main(void)
{
    vec4 sum = texture(texUnit, uv) * 4.0;
    sum += texture(texUnit, uv - halfpixel.xy * offset);
    sum += texture(texUnit, uv + halfpixel.xy * offset);
    sum += texture(texUnit, uv + vec2(halfpixel.x, -halfpixel.y) * offset);
    sum += texture(texUnit, uv - vec2(halfpixel.x, -halfpixel.y) * offset);

    fragColor = sum / 8.0;
}
)GLSL");

const QByteArray kUpsampleSource = QByteArrayLiteral(R"GLSL(#version 140

uniform sampler2D texUnit;
uniform float offset;
uniform vec2 halfpixel;

in vec2 uv;

out vec4 fragColor;

void main(void)
{
    vec4 sum = texture(texUnit, uv + vec2(-halfpixel.x * 2.0, 0.0) * offset);
    sum += texture(texUnit, uv + vec2(-halfpixel.x, halfpixel.y) * offset) * 2.0;
    sum += texture(texUnit, uv + vec2(0.0, halfpixel.y * 2.0) * offset);
    sum += texture(texUnit, uv + vec2(halfpixel.x, halfpixel.y) * offset) * 2.0;
    sum += texture(texUnit, uv + vec2(halfpixel.x * 2.0, 0.0) * offset);
    sum += texture(texUnit, uv + vec2(halfpixel.x, -halfpixel.y) * offset);
    sum += texture(texUnit, uv + vec2(0.0, -halfpixel.y * 2.0) * offset);
    sum += texture(texUnit, uv + vec2(-halfpixel.x, -halfpixel.y) * offset);

    fragColor = sum / 12.0;
}
)GLSL");

const QByteArray kFrostedFragmentSource = QByteArrayLiteral(R"GLSL(#version 140

uniform sampler2D uBlurTex;
uniform vec2 uBackgroundSize;
uniform vec2 uPillOrigin;
uniform vec2 uPillSize;
uniform float uRadius;
uniform float uSaturation;
uniform float uOpacity;

in vec2 uv;

out vec4 fragColor;

float sdRoundBox(vec2 p, vec2 b, float r)
{
    vec2 q = abs(p) - b + vec2(r);
    return length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - r;
}

void main(void)
{
    vec2 localInBg = vec2(uv.x, 1.0 - uv.y) * uBackgroundSize;
    vec2 p = localInBg - (uPillOrigin + uPillSize * 0.5);
    vec2 halfSize = uPillSize * 0.5;
    float r = min(uRadius, min(uPillSize.x, uPillSize.y) * 0.5);
    float d = sdRoundBox(p, halfSize, r);

    float aa = max(fwidth(d), 0.6);
    float coverage = clamp(0.5 - d / aa, 0.0, 1.0);
    if (coverage <= 0.001) {
        discard;
    }

    vec2 sampleUv = vec2(localInBg.x / uBackgroundSize.x, 1.0 - localInBg.y / uBackgroundSize.y);
    vec3 color = texture(uBlurTex, sampleUv).rgb;
    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = mix(vec3(luma), color, uSaturation);

    float alpha = coverage * uOpacity;
    fragColor = vec4(clamp(color, 0.0, 1.0) * alpha, alpha);
}
)GLSL");

const QByteArray kLensFragmentSource = QByteArrayLiteral(R"GLSL(#version 140

uniform sampler2D uBlurTex;
uniform sampler2D uSharpTex;
uniform vec2 uBackgroundSize;
uniform vec2 uPillOrigin;
uniform vec2 uPillSize;
uniform float uRadius;
uniform float uMagnification;
uniform float uRimBend;
uniform float uRimWidth;
uniform float uSharpness;
uniform float uRimStrength;
uniform float uSaturation;
uniform float uOpacity;

in vec2 uv;

out vec4 fragColor;

float sdRoundBox(vec2 p, vec2 b, float r)
{
    vec2 q = abs(p) - b + vec2(r);
    return length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - r;
}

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
    float r = min(uRadius, min(uPillSize.x, uPillSize.y) * 0.5);
    float d = sdRoundBox(p, halfSize, r);

    float aa = max(fwidth(d), 0.6);
    float coverage = clamp(0.5 - d / aa, 0.0, 1.0);
    if (coverage <= 0.001) {
        discard;
    }

    vec2 grad = vec2(
        sdRoundBox(p + vec2(1.0, 0.0), halfSize, r) - sdRoundBox(p - vec2(1.0, 0.0), halfSize, r),
        sdRoundBox(p + vec2(0.0, 1.0), halfSize, r) - sdRoundBox(p - vec2(0.0, 1.0), halfSize, r));
    vec2 normal = grad / max(length(grad), 1e-4);

    float inwardDepth = max(-d, 0.0);
    float rimT = clamp(inwardDepth / max(uRimWidth, 1.0), 0.0, 1.0);
    float curve = pow(1.0 - rimT, 2.2);

    vec2 basePoint = p / uMagnification;
    vec2 refractedPoint = basePoint + normal * (uRimBend * curve);

    float dispersion = 2.4 * curve;
    vec2 uvCenter = lensUv(refractedPoint, originInBg, uBackgroundSize);
    vec2 uvRed = lensUv(refractedPoint - normal * dispersion, originInBg, uBackgroundSize);
    vec2 uvBlue = lensUv(refractedPoint + normal * dispersion, originInBg, uBackgroundSize);

    vec3 blurred;
    blurred.r = texture(uBlurTex, uvRed).r;
    blurred.g = texture(uBlurTex, uvCenter).g;
    blurred.b = texture(uBlurTex, uvBlue).b;

    vec3 sharp;
    sharp.r = texture(uSharpTex, uvRed).r;
    sharp.g = texture(uSharpTex, uvCenter).g;
    sharp.b = texture(uSharpTex, uvBlue).b;

    vec3 color = mix(blurred, sharp, uSharpness * (1.0 - 0.55 * curve));

    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = mix(vec3(luma), color, uSaturation);

    float lightDir = clamp(0.5 + 0.5 * dot(normal, normalize(vec2(-0.3, -0.95))), 0.0, 1.0);
    float outerHairline = exp(-pow((d + 0.55) / 0.85, 2.0));
    float rimLine = exp(-pow((d + 2.3) / 1.55, 2.0));
    float innerBand = exp(-pow((d + 8.0) / 4.5, 2.0));
    float innerGlow = exp(-pow((d + 15.0) / 8.0, 2.0));

    color *= 1.0 - 0.13 * innerBand * (0.8 + 0.2 * (1.0 - lightDir));
    color *= 1.0 - 0.14 * outerHairline * (1.0 - 0.55 * uRimStrength * lightDir);
    color += vec3(0.03) * innerGlow * lightDir;
    color = mix(color, vec3(1.0), clamp(rimLine * (0.62 + 0.38 * lightDir) * uRimStrength, 0.0, 0.92));

    float alpha = coverage * uOpacity;
    fragColor = vec4(clamp(color, 0.0, 1.0) * alpha, alpha);
}
)GLSL");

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
    m_downsampleShader.reset();
    m_upsampleShader.reset();
    m_lensShader.reset();
    m_frostedShader.reset();
}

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

    m_downsampleShader = ShaderManager::instance()->generateCustomShader(ShaderTraits(), kVertexSource, kDownsampleSource);
    m_upsampleShader = ShaderManager::instance()->generateCustomShader(ShaderTraits(), kVertexSource, kUpsampleSource);
    m_lensShader = ShaderManager::instance()->generateCustomShader(ShaderTraits(), kVertexSource, kLensFragmentSource);
    m_frostedShader = ShaderManager::instance()->generateCustomShader(ShaderTraits(), kVertexSource, kFrostedFragmentSource);
    m_shadersReady = m_downsampleShader && m_upsampleShader && m_lensShader && m_frostedShader;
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
                             double viewWidth,
                             double viewHeight,
                             double screenX,
                             double screenY,
                             double x,
                             double y,
                             double width,
                             double height,
                             double radius,
                             bool active,
                             int material)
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

    LiquidGlassRegion region;
    region.token = token;
    region.viewSize = QSizeF(viewWidth, viewHeight);
    region.screenOrigin = QPointF(screenX, screenY);
    region.localRect = QRectF(x, y, width, height);
    region.radius = std::clamp(radius, 0.0, std::min(width, height) * 0.5);
    region.material = material == 1 ? 1 : 0;

    const QRectF localRect = region.localRect;
    m_regions[pid].insert(token, region);

    for (EffectWindow *w : effects->stackingOrder()) {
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

    const RectF bufferGeo = w->bufferGeometry();
    for (auto it = pidIt->constBegin(); it != pidIt->constEnd(); ++it) {
        const LiquidGlassRegion &region = it.value();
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
        renderLens(renderTarget, viewport, w, *match.region, match.globalPillRect, data);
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
                              const WindowPaintData &data)
{
    if (!m_currentView || !renderTarget.framebuffer() || !ensureShaders()) {
        return false;
    }

    updateEffectItem(w, region);

    const RectF expandedF(globalPillRect.x() - kMargin, globalPillRect.y() - kMargin, globalPillRect.width() + 2.0 * kMargin, globalPillRect.height() + 2.0 * kMargin);
    const Rect backgroundRect = expandedF.rounded();
    const RectF scaledRectF(backgroundRect.scaled(viewport.scale()));
    const Rect scaledBackgroundRect = scaledRectF.rounded();
    if (backgroundRect.width() < 16 || backgroundRect.height() < 16 || scaledBackgroundRect.width() < 4 || scaledBackgroundRect.height() < 4) {
        return false;
    }

    LiquidGlassRenderBuffers &buffers = m_windowData[w].render[m_currentView];
    GLenum textureFormat = GL_RGBA8;
    if (renderTarget.texture()) {
        textureFormat = renderTarget.texture()->internalFormat();
    }

    const QSize textureSize(backgroundRect.width(), backgroundRect.height());
    const bool frosted = region.material == 1;
    const int blurIterations = frosted ? kFrostBlurIterations : kBlurIterations;
    const float blurOffset = frosted ? kFrostBlurOffset : kBlurOffset;

    if (buffers.size != textureSize || static_cast<int>(buffers.framebuffers.size()) != blurIterations + 1) {
        buffers.framebuffers.clear();
        buffers.textures.clear();
        buffers.size = textureSize;

        glClearColor(0, 0, 0, 0);
        for (int i = 0; i <= blurIterations; ++i) {
            const QSize levelSize(std::max(2, backgroundRect.width() / (1 << i)), std::max(2, backgroundRect.height() / (1 << i)));
            auto texture = GLTexture::allocate(textureFormat, levelSize);
            if (!texture) {
                buffers.framebuffers.clear();
                buffers.textures.clear();
                return false;
            }
            texture->setFilter(GL_LINEAR);
            texture->setWrapMode(GL_CLAMP_TO_EDGE);

            auto framebuffer = std::make_unique<GLFramebuffer>(texture.get());
            if (!framebuffer->valid()) {
                buffers.framebuffers.clear();
                buffers.textures.clear();
                return false;
            }
            GLFramebuffer::pushFramebuffer(framebuffer.get());
            glClear(GL_COLOR_BUFFER_BIT);
            GLFramebuffer::popFramebuffer();

            buffers.textures.push_back(std::move(texture));
            buffers.framebuffers.push_back(std::move(framebuffer));
        }
    }

    const Rect renderBounds = viewport.mapFromDeviceCoordinates(RectF(viewport.deviceRect().x(), viewport.deviceRect().y(), viewport.deviceRect().width(), viewport.deviceRect().height())).rounded();
    const Rect sourceRect = backgroundRect.intersected(renderBounds);
    if (!sourceRect.isEmpty()) {
        buffers.framebuffers[0]->blitFromRenderTarget(renderTarget, viewport, sourceRect, sourceRect.translated(-backgroundRect.x(), -backgroundRect.y()));
    }

    GLVertexBuffer *vbo = GLVertexBuffer::streamingBuffer();
    vbo->reset();
    vbo->setAttribLayout(std::span(GLVertexBuffer::GLVertex2DLayout), sizeof(GLVertex2D));

    const float x0 = 0.0f;
    const float y0 = 0.0f;
    const float x1 = static_cast<float>(backgroundRect.width());
    const float y1 = static_cast<float>(backgroundRect.height());
    const float sx1 = static_cast<float>(scaledBackgroundRect.width());
    const float sy1 = static_cast<float>(scaledBackgroundRect.height());

    if (auto result = vbo->map<GLVertex2D>(12)) {
        auto map = *result;
        const float xs[6] = { x0, x1, x0, x0, x1, x1 };
        const float ys[6] = { y0, y1, y1, y0, y1, y0 };
        const float txs[6] = { 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f };
        const float tys[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f };

        for (int i = 0; i < 6; ++i) {
            map[i] = GLVertex2D{ .position = QVector2D(xs[i], ys[i]), .texcoord = QVector2D(txs[i], tys[i]) };
            map[6 + i] = GLVertex2D{ .position = QVector2D(xs[i] / x1 * sx1, ys[i] / y1 * sy1), .texcoord = QVector2D(txs[i], tys[i]) };
        }
        vbo->unmap();
    } else {
        return false;
    }

    vbo->bindArrays();

    QMatrix4x4 blurProjection;
    blurProjection.ortho(QRectF(0.0, 0.0, backgroundRect.width(), backgroundRect.height()));

    ShaderManager::instance()->pushShader(m_downsampleShader.get());
    m_downsampleShader->setUniform("modelViewProjectionMatrix", blurProjection);
    m_downsampleShader->setUniform("offset", blurOffset);
    for (size_t i = 1; i < buffers.framebuffers.size(); ++i) {
        const auto &read = buffers.framebuffers[i - 1];
        m_downsampleShader->setUniform("halfpixel", QVector2D(0.5f / read->colorAttachment()->width(), 0.5f / read->colorAttachment()->height()));
        read->colorAttachment()->bind();

        GLFramebuffer::pushFramebuffer(buffers.framebuffers[i].get());
        vbo->draw(GL_TRIANGLES, 0, 6);
        GLFramebuffer::popFramebuffer();
    }
    ShaderManager::instance()->popShader();

    ShaderManager::instance()->pushShader(m_upsampleShader.get());
    m_upsampleShader->setUniform("modelViewProjectionMatrix", blurProjection);
    m_upsampleShader->setUniform("offset", blurOffset);
    for (int i = blurIterations; i >= 2; --i) {
        const auto &read = buffers.framebuffers[i];
        m_upsampleShader->setUniform("halfpixel", QVector2D(0.5f / read->colorAttachment()->width(), 0.5f / read->colorAttachment()->height()));
        read->colorAttachment()->bind();

        GLFramebuffer::pushFramebuffer(buffers.framebuffers[i - 1].get());
        vbo->draw(GL_TRIANGLES, 0, 6);
        GLFramebuffer::popFramebuffer();
    }
    ShaderManager::instance()->popShader();

    GLShader *activeShader = (frosted ? m_frostedShader : m_lensShader).get();
    ShaderManager::instance()->pushShader(activeShader);
    QMatrix4x4 mvp = viewport.projectionMatrix();
    mvp.translate(scaledBackgroundRect.x(), scaledBackgroundRect.y());

    activeShader->setUniform("modelViewProjectionMatrix", mvp);
    activeShader->setUniform("uBackgroundSize", QVector2D(static_cast<float>(backgroundRect.width()), static_cast<float>(backgroundRect.height())));
    const QPointF pillOriginInBg(globalPillRect.x() - backgroundRect.x(), globalPillRect.y() - backgroundRect.y());
    activeShader->setUniform("uPillOrigin", QVector2D(static_cast<float>(pillOriginInBg.x()), static_cast<float>(pillOriginInBg.y())));
    activeShader->setUniform("uPillSize", QVector2D(static_cast<float>(globalPillRect.width()), static_cast<float>(globalPillRect.height())));
    activeShader->setUniform("uRadius", static_cast<float>(region.radius));

    if (!frosted) {
        activeShader->setUniform("uMagnification", static_cast<float>(m_magnification));
        activeShader->setUniform("uRimBend", static_cast<float>(m_rimBend));
        activeShader->setUniform("uRimWidth", 30.0f);
        activeShader->setUniform("uSharpness", static_cast<float>(m_sharpness));
        activeShader->setUniform("uRimStrength", static_cast<float>(m_rimStrength));
        activeShader->setUniform("uSaturation", 1.14f);
        glActiveTexture(GL_TEXTURE1);
        buffers.textures[0]->bind();
        activeShader->setUniform("uSharpTex", 1);
        glActiveTexture(GL_TEXTURE0);
    } else {
        activeShader->setUniform("uSaturation", 1.08f);
    }

    const float opacity = static_cast<float>(std::clamp(w->opacity() * data.opacity(), 0.0, 1.0));
    activeShader->setUniform("uOpacity", opacity);

    buffers.textures[1]->bind();
    activeShader->setUniform("uBlurTex", 0);

    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    vbo->draw(GL_TRIANGLES, 6, 6);

    glDisable(GL_BLEND);
    glActiveTexture(GL_TEXTURE0);
    ShaderManager::instance()->popShader();
    vbo->unbindArrays();

    return true;
}

}
