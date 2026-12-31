/*
    SPDX-FileCopyrightText: 2018 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <latte_debug.h>
#include "effects.h"

// local
#include <config-latte.h>
#include <coretypes.h>
#include "panelshadows_p.h"
#include "view.h"
#include "viewgeometryhelpers.h"
#include "../wm/schemecolors.h"
#include "../lattecorona.h"
#include "../wm/abstractwindowinterface.h"

// Qt
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QRegion>
#include <QScreen>

// KDE
#include <KWindowEffects>


namespace Latte {
namespace ViewPart {

namespace {
constexpr int kLiquidGlassProtocolVersion = 5;

float liquidGlassTintOpacityFor(float backgroundOpacity)
{
    return (backgroundOpacity >= 0.0f && backgroundOpacity <= 1.0f) ? backgroundOpacity : -1.0f;
}

int liquidGlassCornerMask(bool topLeft, bool topRight, bool bottomLeft, bool bottomRight)
{
    return (topLeft ? 1 : 0) | (topRight ? 2 : 0) | (bottomLeft ? 4 : 0) | (bottomRight ? 8 : 0);
}
}

Effects::Effects(Latte::View *parent)
    : QObject(parent),
      m_view(parent)
{
    m_corona = qobject_cast<Latte::Corona *>(m_view->corona());

    init();
}

Effects::~Effects()
{
    if (m_liquidGlassRegionSent) {
        sendLiquidGlassRegion(false);
        m_liquidGlassRegionSent = false;
    }
}

void Effects::init()
{
    connect(this, &Effects::backgroundOpacityChanged, this, &Effects::updateEffects);
    connect(this, &Effects::backgroundOpacityChanged, this, &Effects::updateBackgroundContrastValues);
    connect(this, &Effects::effectiveBackgroundOpacityChanged, this, &Effects::updateEffects);
    connect(this, &Effects::backgroundCornersMaskChanged, this, &Effects::updateEffects);
    connect(this, &Effects::backgroundRadiusEnabledChanged, this, &Effects::updateEffects);
    connect(this, &Effects::backgroundBlurInsetChanged, this, &Effects::updateEffects);
    connect(this, &Effects::drawEffectsChanged, this, &Effects::updateEffects);
    connect(this, &Effects::liquidGlassRequestedChanged, this, &Effects::updateEffects);
    connect(this, &Effects::glassMaterialChanged, this, &Effects::updateEffects);
    connect(this, &Effects::enabledBordersChanged, this, &Effects::updateEffects);
    connect(this, &Effects::rectChanged, this, &Effects::updateEffects);


    connect(this, &Effects::backgroundCornersMaskChanged, this, &Effects::updateMask);
    connect(this, &Effects::backgroundRadiusEnabledChanged, this, &Effects::updateMask);
    connect(this, &Effects::subtractedMaskRegionsChanged, this, &Effects::updateMask);
    connect(this, &Effects::unitedMaskRegionsChanged, this, &Effects::updateMask);
    connect(m_view, &QQuickWindow::widthChanged, this, &Effects::updateMask);
    connect(m_view, &QQuickWindow::heightChanged, this, &Effects::updateMask);
    // On Wayland compositing is always active; the non-compositing mask fallback is not needed.

    connect(this, &Effects::backgroundRadiusChanged, this, &Effects::updateBackgroundCorners);

    connect(this, &Effects::backgroundAllCornersChanged, this, &Effects::updateEnabledBorders);

    connect(this, &Effects::popUpMarginChanged, this, &Effects::onPopUpMarginChanged);

    connect(m_view, &Latte::View::alignmentChanged, this, &Effects::updateEnabledBorders);
    connect(m_view, &Latte::View::maxLengthChanged, this, &Effects::updateEnabledBorders);
    connect(m_view, &Latte::View::offsetChanged, this, &Effects::updateEnabledBorders);
    connect(m_view, &Latte::View::screenEdgeMarginEnabledChanged, this, &Effects::updateEnabledBorders);
    connect(this, &Effects::drawShadowsChanged, this, &Effects::updateShadows);
    connect(m_view, &Latte::View::configWindowGeometryChanged, this, &Effects::updateMask);
    connect(m_view, &Latte::View::layoutChanged, this, &Effects::onPopUpMarginChanged);

    connect(&m_theme, &Plasma::Theme::themeChanged, this, [this]() {
        updateBackgroundContrastValues();
        updateEffects();
    });

    m_liquidGlassRetryTimer.setSingleShot(true);
    m_liquidGlassRetryTimer.setInterval(4000);
    connect(&m_liquidGlassRetryTimer, &QTimer::timeout, this, [this]() {
        if (m_liquidGlassRequested && !m_liquidGlassServiceAvailable) {
            requestLiquidGlassEffect();
        }
    });

    m_liquidGlassWatcher = new QDBusServiceWatcher(QStringLiteral("org.kde.LatteDock.LiquidGlass"),
                                                   QDBusConnection::sessionBus(),
                                                   QDBusServiceWatcher::WatchForRegistration | QDBusServiceWatcher::WatchForUnregistration,
                                                   this);
    connect(m_liquidGlassWatcher, &QDBusServiceWatcher::serviceRegistered, this, [this](const QString &) {
        refreshLiquidGlassServiceState();
        m_liquidGlassLoadAttempts = 0;
        m_liquidGlassRetryTimer.stop();
        updateEffects();
        if (m_view) {
            m_view->update();
        }
    });
    connect(m_liquidGlassWatcher, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &) {
        m_liquidGlassServiceAvailable = false;
        m_liquidGlassCompatible = false;
        m_liquidGlassIncompatibleWarned = false;
        m_liquidGlassLoadAttempts = 0;
        m_liquidGlassRetryTimer.stop();
        if (m_liquidGlassRequested) {
            requestLiquidGlassEffect();
        }
        updateEffects();
        if (m_view) {
            m_view->update();
        }
    });

    refreshLiquidGlassServiceState();

    connect(m_view, &QWindow::screenChanged, this, [this](QScreen *) {
        updateEffects();
    });

    if (m_corona && m_corona->themeExtended()) {
        connect(m_corona->themeExtended(), &PlasmaExtended::Theme::themeChanged, this, &Effects::updateLiquidGlassTintColor);
    }
    updateLiquidGlassTintColor();
}

bool Effects::animationsBlocked() const
{
    return m_animationsBlocked;
}

void Effects::setAnimationsBlocked(bool blocked)
{
    if (m_animationsBlocked == blocked) {
        return;
    }

    m_animationsBlocked = blocked;
    Q_EMIT animationsBlockedChanged();
}

bool Effects::backgroundAllCorners() const
{
    return m_backgroundAllCorners;
}

void Effects::setBackgroundAllCorners(bool allcorners)
{
    if (m_backgroundAllCorners == allcorners) {
        return;
    }

    m_backgroundAllCorners = allcorners;
    m_bordersCacheValid = false;
    Q_EMIT backgroundAllCornersChanged();
}

bool Effects::backgroundRadiusEnabled() const
{
    return m_backgroundRadiusEnabled;
}

void Effects::setBackgroundRadiusEnabled(bool enabled)
{
    if (m_backgroundRadiusEnabled == enabled) {
        return;
    }

    m_backgroundRadiusEnabled = enabled;
    Q_EMIT backgroundRadiusEnabledChanged();
}

bool Effects::drawShadows() const
{
    return m_drawShadows;
}

void Effects::setDrawShadows(bool draw)
{
    if (m_drawShadows == draw) {
        return;
    }

    m_drawShadows = draw;

    Q_EMIT drawShadowsChanged();

    // Trigger a repaint so the compositor applies the new shadows state.
    if (m_view) {
        m_view->update();
    }
}

bool Effects::drawEffects() const
{
    return m_drawEffects;
}

void Effects::setDrawEffects(bool draw)
{
    if (m_drawEffects == draw) {
        return;
    }

    m_drawEffects = draw;

    Q_EMIT drawEffectsChanged();

    // Trigger a repaint so the compositor applies the new effects state.
    // Without this, blur/enable toggles have no visual effect until the
    // next geometry change or user interaction forces a frame commit.
    if (m_view) {
        m_view->update();
    }
}

int Effects::glassMaterial() const
{
    return m_glassMaterial;
}

void Effects::setGlassMaterial(int material)
{
    material = material == 0 || material == 1 ? material : -1;
    if (m_glassMaterial == material) {
        return;
    }

    m_glassMaterial = material;
    Q_EMIT glassMaterialChanged();
}

bool Effects::liquidGlassRequested() const
{
    return m_liquidGlassRequested;
}

void Effects::setLiquidGlassRequested(bool requested)
{
    if (m_liquidGlassRequested == requested) {
        return;
    }

    m_liquidGlassRequested = requested;
    if (requested) {
        m_liquidGlassLoadAttempts = 0;
        if (m_liquidGlassServiceAvailable) {
            refreshLiquidGlassServiceState();
        } else {
            requestLiquidGlassEffect();
        }
    } else {
        m_liquidGlassRetryTimer.stop();
    }
    Q_EMIT liquidGlassRequestedChanged();
}

bool Effects::liquidGlassActive() const
{
    return m_liquidGlassActive;
}

QColor Effects::liquidGlassTintColor() const
{
    return m_liquidGlassTintColor;
}

bool Effects::liquidGlassIsDark() const
{
    const qreal luminance = m_liquidGlassTintColor.redF() * 0.299 + m_liquidGlassTintColor.greenF() * 0.587 + m_liquidGlassTintColor.blueF() * 0.114;
    return luminance < 0.5;
}

void Effects::updateLiquidGlassTintColor()
{
    QColor tint(36, 38, 44);
    if (m_corona && m_corona->themeExtended() && m_corona->themeExtended()->defaultTheme()) {
        tint = m_corona->themeExtended()->defaultTheme()->backgroundColor();
    }

    if (m_liquidGlassTintColor != tint) {
        m_liquidGlassTintColor = tint;
        Q_EMIT liquidGlassTintColorChanged();
        if (m_liquidGlassActive) {
            updateEffects();
        }
    }
}

void Effects::refreshLiquidGlassServiceState()
{
    m_liquidGlassServiceAvailable = false;
    m_liquidGlassCompatible = false;

    if (QDBusConnectionInterface *iface = QDBusConnection::sessionBus().interface()) {
        m_liquidGlassServiceAvailable = iface->isServiceRegistered(QStringLiteral("org.kde.LatteDock.LiquidGlass")).value();
    }

    if (m_liquidGlassServiceAvailable) {
        QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.LatteDock.LiquidGlass"),
                                                             QStringLiteral("/LiquidGlass"),
                                                             QStringLiteral("org.kde.LatteDock.LiquidGlass"),
                                                             QStringLiteral("protocolVersion"));
        const QDBusMessage reply = QDBusConnection::sessionBus().call(message, QDBus::Block, 500);
        m_liquidGlassCompatible = (reply.type() == QDBusMessage::ReplyMessage
                                   && reply.arguments().value(0).toInt() == kLiquidGlassProtocolVersion);
        if (!m_liquidGlassCompatible && !m_liquidGlassIncompatibleWarned) {
            m_liquidGlassIncompatibleWarned = true;
            qCWarning(latteApp) << "Latte liquid glass KWin effect has an incompatible protocol version; keeping native blur fallback. "
                                   "Reload the matching effect binary or restart the Plasma session.";
        }
    }
}

QString Effects::liquidGlassPluginName() const
{
    const QString overrideName = qEnvironmentVariable("LATTE_LIQUID_GLASS_PLUGIN_ID");
    return overrideName.isEmpty() ? QStringLiteral("latteliquidglass") : overrideName;
}

bool Effects::computeLiquidGlassActive() const
{
    if (!m_liquidGlassRequested || !m_liquidGlassServiceAvailable || !m_liquidGlassCompatible || !m_view) {
        return false;
    }
    if (m_rect.width() < 32 || m_rect.height() < 16 || m_rect == VisibilityManager::ISHIDDENMASK) {
        return false;
    }
    return true;
}

void Effects::sendLiquidGlassRegion(bool active)
{
    if (!m_view) {
        return;
    }

    const QPoint screenOrigin = m_view->screen() ? m_view->screen()->geometry().topLeft() : QPoint(0, 0);
    QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.LatteDock.LiquidGlass"),
                                                          QStringLiteral("/LiquidGlass"),
                                                          QStringLiteral("org.kde.LatteDock.LiquidGlass"),
                                                          QStringLiteral("setRegion"));
    message.setArguments(QVariantList{
        static_cast<int>(QCoreApplication::applicationPid()),
        static_cast<qint64>(reinterpret_cast<quintptr>(this)),
        static_cast<qint64>(m_view->containment() ? m_view->containment()->id() : 0),
        static_cast<double>(m_view->width()),
        static_cast<double>(m_view->height()),
        static_cast<double>(screenOrigin.x()),
        static_cast<double>(screenOrigin.y()),
        static_cast<double>(m_rect.x()),
        static_cast<double>(m_rect.y()),
        static_cast<double>(m_rect.width()),
        static_cast<double>(m_rect.height()),
        static_cast<double>(qMax(0, m_backgroundRadius)),
        m_glassMaterial >= 0 || m_hasTopLeftCorner,
        m_glassMaterial >= 0 || m_hasTopRightCorner,
        m_glassMaterial >= 0 || m_hasBottomLeftCorner,
        m_glassMaterial >= 0 || m_hasBottomRightCorner,
        active,
        m_glassMaterial,
        static_cast<double>(m_liquidGlassTintColor.redF()),
        static_cast<double>(m_liquidGlassTintColor.greenF()),
        static_cast<double>(m_liquidGlassTintColor.blueF()),
        static_cast<double>(liquidGlassTintOpacityFor(m_backgroundOpacity)),
    });
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (active) {
        bus.send(message);
    } else {
        bus.call(message, QDBus::Block, 200);
    }
}

void Effects::requestLiquidGlassEffect()
{
    if (m_liquidGlassLoadAttempts >= 4) {
        return;
    }
    ++m_liquidGlassLoadAttempts;

    QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"),
                                                          QStringLiteral("/Effects"),
                                                          QStringLiteral("org.kde.kwin.Effects"),
                                                          QStringLiteral("loadEffect"));
    message.setArguments({liquidGlassPluginName()});
    QDBusConnection::sessionBus().send(message);
    m_liquidGlassRetryTimer.start();
}

void Effects::setForceBottomBorder(bool draw)
{
    if (m_forceBottomBorder == draw) {
        return;
    }

    m_forceBottomBorder = draw;
    m_bordersCacheValid = false;
    updateEnabledBorders();
}

void Effects::setForceTopBorder(bool draw)
{
    if (m_forceTopBorder == draw) {
        return;
    }

    m_forceTopBorder = draw;
    m_bordersCacheValid = false;
    updateEnabledBorders();
}

int Effects::backgroundBlurInset() const
{
    return m_backgroundBlurInset;
}

void Effects::setBackgroundBlurInset(int inset)
{
    inset = qMax(0, inset);
    if (m_backgroundBlurInset == inset) {
        return;
    }

    m_backgroundBlurInset = inset;
    Q_EMIT backgroundBlurInsetChanged();

    if (m_view) {
        m_view->update();
    }
}

int Effects::backgroundRadius()
{
    return m_backgroundRadius;
}

void Effects::setBackgroundRadius(const int &radius)
{
    if (m_backgroundRadius == radius) {
        return;
    }

    m_backgroundRadius = radius;
    Q_EMIT backgroundRadiusChanged();
}

float Effects::backgroundOpacity() const
{
    return m_backgroundOpacity;
}

void Effects::setBackgroundOpacity(float opacity)
{
    if (m_backgroundOpacity == opacity) {
        return;
    }

    m_backgroundOpacity = opacity;

    updateBackgroundContrastValues();
    Q_EMIT backgroundOpacityChanged();
}

float Effects::effectiveBackgroundOpacity() const
{
    return m_effectiveBackgroundOpacity;
}

void Effects::setEffectiveBackgroundOpacity(float opacity)
{
    if (m_effectiveBackgroundOpacity == opacity) {
        return;
    }

    m_effectiveBackgroundOpacity = opacity;
    Q_EMIT effectiveBackgroundOpacityChanged();
}

int Effects::editShadow() const
{
    return m_editShadow;
}

void Effects::setEditShadow(int shadow)
{
    if (m_editShadow == shadow) {
        return;
    }

    m_editShadow = shadow;
    Q_EMIT editShadowChanged();
}

int Effects::innerShadow() const
{
    return m_innerShadow;
}

void Effects::setInnerShadow(int shadow)
{
    if (m_innerShadow == shadow)
        return;

    m_innerShadow = shadow;

    Q_EMIT innerShadowChanged();
}

int Effects::popUpMargin() const
{
    return m_view->layout() ? m_view->layout()->popUpMargin() : -1/*default*/;
}

QRect Effects::rect() const
{
    return m_rect;
}

void Effects::setRect(QRect area)
{
    if (m_rect == area) {
        return;
    }

    m_rect = area;

    Q_EMIT rectChanged();
}

QRect Effects::mask() const
{
    return m_mask;
}

void Effects::setMask(QRect area)
{
    if (m_mask == area)
        return;

    m_mask = area;
    updateMask();

    Q_EMIT maskChanged();
}

QRect Effects::inputMask() const
{
    return m_inputMask;
}

void Effects::setInputMask(QRect area)
{
    if (m_inputMask == area) {
        return;
    }

    m_inputMask = area;

    // Under Wayland mask() is providing the input area.
    m_view->setMask(area);

    Q_EMIT inputMaskChanged();
}

QRect Effects::appletsLayoutGeometry() const
{
    return m_appletsLayoutGeometry;
}

void Effects::setAppletsLayoutGeometry(const QRect &geom)
{
    if (m_appletsLayoutGeometry == geom) {
        return;
    }

    m_appletsLayoutGeometry = geom;
    m_view->setProperty("_applets_layout_geometry", QVariant(m_appletsLayoutGeometry));

    Q_EMIT appletsLayoutGeometryChanged();
}

QQuickItem *Effects::panelBackgroundSvg() const
{
    return m_panelBackgroundSvg;
}

void Effects::setPanelBackgroundSvg(QQuickItem *quickitem)
{
    if (m_panelBackgroundSvg == quickitem) {
        return;
    }

    m_panelBackgroundSvg = quickitem;
    Q_EMIT panelBackgroundSvgChanged();
}

void Effects::onPopUpMarginChanged()
{
    m_view->setProperty("_applets_popup_margin", QVariant(popUpMargin()));
}

void Effects::forceMaskRedraw()
{
    updateMask();
}

void Effects::setSubtractedMaskRegion(const QString &regionid, const QRegion &region)
{
    if (m_subtractedMaskRegions.contains(regionid) && m_subtractedMaskRegions[regionid] == region) {
        return;
    }

    m_subtractedMaskRegions[regionid] = region;
    Q_EMIT subtractedMaskRegionsChanged();
}

void Effects::removeSubtractedMaskRegion(const QString &regionid)
{
    if (!m_subtractedMaskRegions.contains(regionid)) {
        return;
    }

    m_subtractedMaskRegions.remove(regionid);
    Q_EMIT subtractedMaskRegionsChanged();
}

void Effects::setUnitedMaskRegion(const QString &regionid, const QRegion &region)
{
    if (m_unitedMaskRegions.contains(regionid) && m_unitedMaskRegions[regionid] == region) {
        return;
    }

    m_unitedMaskRegions[regionid] = region;
    Q_EMIT unitedMaskRegionsChanged();
}

void Effects::removeUnitedMaskRegion(const QString &regionid)
{
    if (!m_unitedMaskRegions.contains(regionid)) {
        return;
    }

    m_unitedMaskRegions.remove(regionid);
    Q_EMIT unitedMaskRegionsChanged();
}

QRegion Effects::maskCombinedRegion()
{
    QRegion region = m_mask;

    for (const auto &subregion : std::as_const(m_subtractedMaskRegions)) {
        region = region.subtracted(subregion);
    }

    for (const auto &subregion : std::as_const(m_unitedMaskRegions)) {
        region = region.united(subregion);
    }

    return region;
}

void Effects::updateBackgroundCorners()
{
    if (m_backgroundRadius < 0) {
        return;
    }

    m_corona->themeExtended()->cornersMask(m_backgroundRadius);

    m_cornersMaskRegion = m_corona->themeExtended()->cornersMask(m_backgroundRadius);
    Q_EMIT backgroundCornersMaskChanged();
}

void Effects::updateMask()
{
    // Wayland-only build: compositing is always active, so the historic
    // non-compositing QWidget mask fallback is intentionally disabled.
}

void Effects::clearShadows()
{
    PanelShadows::self()->removeWindow(m_view);
}

void Effects::updateShadows()
{
    PanelShadows::self()->removeWindow(m_view);
}

void Effects::updateEffects()
{
    // Apply effects only after the shell surface is ready.
    if (!m_view->surface()) {
        return;
    }

    const bool liquidGlassNow = computeLiquidGlassActive();
    if (m_liquidGlassActive != liquidGlassNow) {
        m_liquidGlassActive = liquidGlassNow;
        Q_EMIT liquidGlassActiveChanged();
    }

    if (liquidGlassNow) {
        const QPoint screenOrigin = m_view->screen() ? m_view->screen()->geometry().topLeft() : QPoint(0, 0);
        const QSize viewSize(m_view->width(), m_view->height());
        const int radius = qMax(0, m_backgroundRadius);
        const int cornerMask = liquidGlassCornerMask(m_glassMaterial >= 0 || m_hasTopLeftCorner,
                                                     m_glassMaterial >= 0 || m_hasTopRightCorner,
                                                     m_glassMaterial >= 0 || m_hasBottomLeftCorner,
                                                     m_glassMaterial >= 0 || m_hasBottomRightCorner);
        const float tintOpacity = liquidGlassTintOpacityFor(m_backgroundOpacity);

        if (!m_liquidGlassRegionSent
            || m_lastLiquidGlassRect != m_rect
            || m_lastLiquidGlassRadius != radius
            || m_lastLiquidGlassCornerMask != cornerMask
            || m_lastLiquidGlassMaterial != m_glassMaterial
            || m_lastLiquidGlassTintColor != m_liquidGlassTintColor
            || m_lastLiquidGlassTintOpacity != tintOpacity
            || m_lastLiquidGlassViewSize != viewSize
            || m_lastLiquidGlassScreenOrigin != screenOrigin) {
            sendLiquidGlassRegion(true);
            m_lastLiquidGlassRect = m_rect;
            m_lastLiquidGlassRadius = radius;
            m_lastLiquidGlassCornerMask = cornerMask;
            m_lastLiquidGlassMaterial = m_glassMaterial;
            m_lastLiquidGlassTintColor = m_liquidGlassTintColor;
            m_lastLiquidGlassTintOpacity = tintOpacity;
            m_lastLiquidGlassViewSize = viewSize;
            m_lastLiquidGlassScreenOrigin = screenOrigin;
            m_liquidGlassRegionSent = true;
        }

        KWindowEffects::enableBlurBehind(m_view, false);
        KWindowEffects::enableBackgroundContrast(m_view, false);
        return;
    }

    if (m_liquidGlassRegionSent) {
        sendLiquidGlassRegion(false);
        m_liquidGlassRegionSent = false;
    }

    bool clearEffects{true};

    if (m_drawEffects) {
        // At near-full opacity the panel is effectively opaque — blur-behind
        // and background-contrast are barely visible through it. The binary
        // QRegion mask would only create visual artifacts (jagged edges at
        // rounded corners, ghosting when the mask lags during animations).
        // Default (-1) is theme-controlled and always translucent — never skip.
        // Only skip when the user explicitly set near-opaque (>= 95%).
        bool skipForGhosting = (m_backgroundOpacity != -1.0f
                                && m_backgroundOpacity >= 0.95f);
        if (!m_rect.isNull() && !m_rect.isEmpty()
            && m_rect != VisibilityManager::ISHIDDENMASK
            && !skipForGhosting) {
            QRegion backMask;

            if (m_backgroundRadiusEnabled) {
                //! CustomBackground way; keep the binary blur mask beneath the floating pill rim
                const int inset = qBound(0, m_backgroundBlurInset, (qMin(m_rect.width(), m_rect.height()) - 1) / 2);
                const QRect baseRect = QRect(0, 0, m_rect.width(), m_rect.height());
                backMask = roundedBackgroundRegion(baseRect.adjusted(inset, inset, -inset, -inset),
                                                   qMax(0, m_backgroundRadius - inset),
                                                   m_glassMaterial >= 0 || m_hasTopLeftCorner,
                                                   m_glassMaterial >= 0 || m_hasTopRightCorner,
                                                   m_glassMaterial >= 0 || m_hasBottomLeftCorner,
                                                   m_glassMaterial >= 0 || m_hasBottomRightCorner);
            } else {
                //! Plasma::Theme way
                //! this is used when compositing is disabled and provides
                //! the correct way for the mask to be painted in order for
                //! rounded corners to be shown correctly
                if (!m_panelBackgroundSvg) {
                    return;
                }

                if (m_rect == VisibilityManager::ISHIDDENMASK) {
                    clearEffects = true;
                } else {
                    const QVariant maskProperty = m_panelBackgroundSvg->property("mask");

                    if (maskProperty.metaType().id() == QMetaType::QRegion) {
                        backMask = maskProperty.value<QRegion>();
                    }
                }
            }

            //! adjust mask coordinates based on local coordinates
            int fX = m_rect.x(); int fY = m_rect.y();

            //! There are cases that mask is NULL even though it should not.
            QRegion fixedMask;

            if (!backMask.isNull()) {
                fixedMask = backMask;
                fixedMask.translate(fX, fY);
            } else {
                fixedMask = QRect(fX, fY, m_rect.width(), m_rect.height());
            }

            fixedMask = fixedMask.intersected(QRect(0, 0, m_view->width(), m_view->height()));

            // KWin can downsample a blur four times; smaller regions can produce
            // zero-sized framebuffer dimensions during that sequence.
            constexpr int minBlurRegionSize{16};

            if (!fixedMask.isEmpty()
                && fixedMask.boundingRect().width() >= minBlurRegionSize
                && fixedMask.boundingRect().height() >= minBlurRegionSize) {
                clearEffects = false;
                KWindowEffects::enableBlurBehind(m_view, true, fixedMask);
                KWindowEffects::enableBackgroundContrast(m_view,
                        m_theme.backgroundContrastEnabled(),
                        m_backEffectContrast,
                        m_backEffectIntesity,
                        m_backEffectSaturation,
                        fixedMask);
            }
        }
    }

    if (clearEffects) {
        KWindowEffects::enableBlurBehind(m_view, false);
        KWindowEffects::enableBackgroundContrast(m_view, false);
    }
}

//!BEGIN draw panel shadows outside the dock window
KSvg::FrameSvg::EnabledBorders Effects::enabledBorders() const
{
    return m_enabledBorders;
}

qreal Effects::currentMidValue(const qreal &max, const qreal &factor, const qreal &min) const
{
    if (max == min || factor == 0) {
        return min;
    }

    qreal space = 0;
    qreal distance = 0;

    if (max < min) {
        space = min - max;
        distance = factor * space;
        return 1 - distance;
    } else {
        space = max - min;
        distance = factor * space;
        return 1 + distance;
    }
}

void Effects::updateBackgroundContrastValues()
{
    if (!m_theme.backgroundContrastEnabled()) {
        m_backEffectContrast = 1.0;
        m_backEffectIntesity = 1.0;
        m_backEffectSaturation = 1.0;
        return;
    }

    if (m_backgroundOpacity == -1 /*Default plasma opacity option*/) {
        m_backEffectContrast = m_theme.backgroundContrast();
        m_backEffectIntesity = m_theme.backgroundIntensity();
        m_backEffectSaturation = m_theme.backgroundSaturation();
    } else {
        m_backEffectContrast = currentMidValue(m_theme.backgroundContrast(), m_backgroundOpacity, 1);
        m_backEffectIntesity = currentMidValue(m_theme.backgroundIntensity(), m_backgroundOpacity, 1);
        m_backEffectSaturation = currentMidValue(m_theme.backgroundSaturation(), m_backgroundOpacity, 1);
    }
}

void Effects::updateEnabledBorders()
{
    if (!m_view->screen()) {
        return;
    }

    //! Cache check: skip expensive recomputation when inputs are unchanged.
    //! updateEnabledBorders is called on every geometry sync (often 60fps
    //! during animations), but alignment/maxLength/offset rarely change.
    if (m_bordersCacheValid
        && m_cacheLocation == static_cast<int>(m_view->location())
        && m_cacheAlignment == m_view->alignment()
        && qFuzzyCompare(m_cacheMaxLength, m_view->maxLength())
        && qFuzzyCompare(m_cacheOffset, m_view->offset())
        && m_cacheScreenEdgeMargin == m_view->screenEdgeMarginEnabled()
        && m_cacheAllCorners == m_backgroundAllCorners
        && m_cacheForceTop == m_forceTopBorder
        && m_cacheForceBottom == m_forceBottomBorder) {
        return;
    }

    m_cacheLocation = static_cast<int>(m_view->location());
    m_cacheAlignment = m_view->alignment();
    m_cacheMaxLength = m_view->maxLength();
    m_cacheOffset = m_view->offset();
    m_cacheScreenEdgeMargin = m_view->screenEdgeMarginEnabled();
    m_cacheAllCorners = m_backgroundAllCorners;
    m_cacheForceTop = m_forceTopBorder;
    m_cacheForceBottom = m_forceBottomBorder;

    KSvg::FrameSvg::EnabledBorders borders = KSvg::FrameSvg::AllBorders;

    if (!m_view->screenEdgeMarginEnabled()) {
        switch (m_view->location()) {
            case Plasma::Types::TopEdge:
                borders &= ~KSvg::FrameSvg::TopBorder;
                break;

            case Plasma::Types::LeftEdge:
                borders &= ~KSvg::FrameSvg::LeftBorder;
                break;

            case Plasma::Types::RightEdge:
                borders &= ~KSvg::FrameSvg::RightBorder;
                break;

            case Plasma::Types::BottomEdge:
                borders &= ~KSvg::FrameSvg::BottomBorder;
                break;

            default:
                break;
        }
    }

    if ((m_view->location() == Plasma::Types::LeftEdge || m_view->location() == Plasma::Types::RightEdge)) {
        const auto alignment = static_cast<Latte::Types::Alignment>(m_view->alignment());

        if (verticalDockTouchesTopLengthEdge(alignment, m_view->maxLength(), m_view->offset()) && !m_forceTopBorder) {
            borders &= ~KSvg::FrameSvg::TopBorder;
        }

        if (verticalDockTouchesBottomLengthEdge(alignment, m_view->maxLength(), m_view->offset()) && !m_forceBottomBorder) {
            borders &= ~KSvg::FrameSvg::BottomBorder;
        }
    }

    if ((m_view->location() == Plasma::Types::TopEdge || m_view->location() == Plasma::Types::BottomEdge)) {
        const auto alignment = static_cast<Latte::Types::Alignment>(m_view->alignment());

        if (horizontalDockTouchesLeftLengthEdge(alignment, m_view->maxLength(), m_view->offset())) {
            borders &= ~KSvg::FrameSvg::LeftBorder;
        }

        if (horizontalDockTouchesRightLengthEdge(alignment, m_view->maxLength(), m_view->offset())) {
            borders &= ~KSvg::FrameSvg::RightBorder;
        }
    }

    if (!m_backgroundAllCorners) {
        if (m_view->location() == Plasma::Types::TopEdge || m_view->location() == Plasma::Types::BottomEdge) {
            if (m_view->maxLength() == 1 && m_view->alignment() == Latte::Types::Justify) {
                borders &= ~KSvg::FrameSvg::LeftBorder;
                borders &= ~KSvg::FrameSvg::RightBorder;
            }

            if (m_view->alignment() == Latte::Types::Left && m_view->offset() == 0) {
                borders &= ~KSvg::FrameSvg::LeftBorder;
            }

            if (m_view->alignment() == Latte::Types::Right  && m_view->offset() == 0) {
                borders &= ~KSvg::FrameSvg::RightBorder;
            }
        }
    }

    m_hasTopLeftCorner = (borders == KSvg::FrameSvg::AllBorders) || ((borders & KSvg::FrameSvg::TopBorder) && (borders & KSvg::FrameSvg::LeftBorder));
    m_hasTopRightCorner = (borders == KSvg::FrameSvg::AllBorders) || ((borders & KSvg::FrameSvg::TopBorder) && (borders & KSvg::FrameSvg::RightBorder));
    m_hasBottomLeftCorner = (borders == KSvg::FrameSvg::AllBorders) || ((borders & KSvg::FrameSvg::BottomBorder) && (borders & KSvg::FrameSvg::LeftBorder));
    m_hasBottomRightCorner = (borders == KSvg::FrameSvg::AllBorders) || ((borders & KSvg::FrameSvg::BottomBorder) && (borders & KSvg::FrameSvg::RightBorder));

    if (m_enabledBorders != borders) {
        m_enabledBorders = borders;
        Q_EMIT enabledBordersChanged();
        PanelShadows::self()->removeWindow(m_view);
    }

    m_bordersCacheValid = true;
}

//!END draw panel shadows outside the dock window

}
}
