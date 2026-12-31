/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include "config-kwin.h"
#include "effect/effect.h"

#if PROJECT_VERSION_MAJOR > 6 || (PROJECT_VERSION_MAJOR == 6 && PROJECT_VERSION_MINOR >= 8)
#define LATTE_LIQUID_GLASS_KWIN68_DRAW 1
using LiquidGlassDrawResult = bool;
#else
#define LATTE_LIQUID_GLASS_KWIN68_DRAW 0
using LiquidGlassDrawResult = void;
#endif

#include <QHash>
#include <QRect>
#include <QRectF>
#include <QSizeF>
#include <QVector>
#include <QVector4D>
#include <memory>
#include <unordered_map>

namespace KWin {

class BackgroundEffectItem;
class GLFramebuffer;
class GLShader;
class GLTexture;
class RenderView;

struct LiquidGlassRegion
{
    qint64 token = 0;
    qint64 viewId = 0;
    QSizeF viewSize;
    QPointF screenOrigin;
    QRectF localRect;
    QVector4D cornerRadii;
    int material = 0;
    float tintR = 0.95f;
    float tintG = 0.95f;
    float tintB = 0.97f;
    float tintOpacity = -1.0f;
};

struct LiquidGlassRenderBuffers
{
    std::unique_ptr<GLTexture> texture;
    std::unique_ptr<GLFramebuffer> framebuffer;
    QSize size;
    QRect validTextureRect;
};

struct LiquidGlassWindowData
{
    std::unique_ptr<BackgroundEffectItem> effectItem;
    std::unordered_map<RenderView *, LiquidGlassRenderBuffers> render;
};

class LiquidGlassEffect : public Effect
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.LatteDock.LiquidGlass")

  public:
    explicit LiquidGlassEffect();
    ~LiquidGlassEffect() override;

    static bool supported();
    static bool enabledByDefault();

    void prePaintScreen(ScreenPrePaintData &data) override;
    LiquidGlassDrawResult drawWindow(const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *w, int mask, const Region &deviceRegion, WindowPaintData &data) override;

    int requestedEffectChainPosition() const override { return 20; }

    bool blocksDirectScanout() const override { return false; }

  public Q_SLOTS:
    Q_SCRIPTABLE void setRegion(int pid,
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
                                double tintOpacity);
    Q_SCRIPTABLE void setOptics(double magnification, double rimBend, double sharpness, double rimStrength);
    Q_SCRIPTABLE QString diagnostics() const;
    Q_SCRIPTABLE int protocolVersion() const;

  private Q_SLOTS:
    void slotWindowDeleted(KWin::EffectWindow *w);
    void slotViewRemoved(KWin::RenderView *view);

  private:
    struct MatchResult
    {
        const LiquidGlassRegion *region = nullptr;
        QRectF globalPillRect;
    };

    MatchResult matchRegion(EffectWindow *w) const;
    bool shouldRenderWindow(const EffectWindow *w, int mask, const WindowPaintData &data) const;
    bool renderLens(const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *w, const LiquidGlassRegion &region, const QRectF &globalPillRect, const WindowPaintData &data, const Region &deviceRegion);
    bool ensureShaders();
    void updateEffectItem(EffectWindow *w, const LiquidGlassRegion &region);
    void removeWindowData(EffectWindow *w);

    std::unique_ptr<GLShader> m_lensShader;
    std::unique_ptr<GLShader> m_frostedShader;
    bool m_shadersTried = false;
    bool m_shadersReady = false;
    bool m_serviceRegistered = false;

    qreal m_magnification = 1.035;
    qreal m_rimBend = 15.0;
    qreal m_sharpness = 0.66;
    qreal m_rimStrength = 0.95;

    RenderView *m_currentView = nullptr;
    QHash<int, QHash<qint64, LiquidGlassRegion>> m_regions;
    std::unordered_map<EffectWindow *, LiquidGlassWindowData> m_windowData;
};

}
