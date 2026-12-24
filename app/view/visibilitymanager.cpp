/*
    SPDX-FileCopyrightText: 2016 Smith AR <audoban@openmailbox.org>
    SPDX-FileCopyrightText: 2016 Michail Vourlakos <mvourlakos@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <latte_debug.h>
#include <kconfigsync.h>
#include "visibilitymanager.h"

// local
#include "positioner.h"
#include "view.h"
#include "helpers/floatinggapwindow.h"
#include "helpers/screenedgeghostwindow.h"
#include "windowstracker/currentscreentracker.h"
#include "../apptypes.h"
#include "../lattecorona.h"
#include "../screenpool.h"
#include "../layouts/manager.h"
#include "../layouts/synchronizer.h"
#include "../wm/abstractwindowinterface.h"

// Qt
#include <QDebug>

// C++
#include <utility>

// KDE
#include <KWindowSystem>
#include <KWayland/Client/plasmashell.h>
#include <KWayland/Client/surface.h>

//! Hide Timer can create cases that when it is low it does not allow the
//! view to be show. For example !compositing+kwin_edges+hide interval<50ms
//!   FIXED: As it appears because we dont hide any view anymore before its sliding in
//!   animation has ended that probably allows to set the hide minimum interval to zero
//!   without any further issues, such as to not show the view even though the
//!   user is touching the screen edge
const int HIDEMINIMUMINTERVAL = 0;
//! After calling SidebarAutoHide panel to show for example through Sidebar button
//! or global shortcuts we make sure bar will be shown enough time
//! in order for the user to observe its contents
const int SIDEBARAUTOHIDEMINIMUMSHOW = 1000;


namespace Latte {
namespace ViewPart {

//! BEGIN: VisiblityManager implementation
const QRect VisibilityManager::ISHIDDENMASK = QRect(-1, -1, 1, 1);

VisibilityManager::VisibilityManager(PlasmaQuick::ContainmentView *view)
    : QObject(view)
{
    qCDebug(latteView) << "VisibilityManager creating...";

    m_latteView = qobject_cast<Latte::View *>(view);
    m_corona = qobject_cast<Latte::Corona *>(view->corona());
    m_wm = m_corona->wm();

    connect(this, &VisibilityManager::hidingIsBlockedChanged, this, &VisibilityManager::onHidingIsBlockedChanged);

    connect(this, &VisibilityManager::slideOutFinished, this, &VisibilityManager::updateHiddenState);
    connect(this, &VisibilityManager::slideInFinished, this, &VisibilityManager::updateHiddenState);

    connect(this, &VisibilityManager::enableKWinEdgesChanged, this, &VisibilityManager::updateKWinEdgesSupport);
    connect(this, &VisibilityManager::modeChanged, this, &VisibilityManager::updateKWinEdgesSupport);
    connect(this, &VisibilityManager::modeChanged, this, &VisibilityManager::updateSidebarState);

    connect(this, &VisibilityManager::isFloatingGapWindowEnabledChanged, this, &VisibilityManager::onIsFloatingGapWindowEnabledChanged);
    connect(this, &VisibilityManager::showOnMouseScreenChanged, this, &VisibilityManager::scheduleMouseScreenGhostWindowsUpdate);
    connect(this, &VisibilityManager::modeChanged, this, &VisibilityManager::scheduleMouseScreenGhostWindowsUpdate);

    m_mouseScreenGhostTimer.setSingleShot(true);
    connect(&m_mouseScreenGhostTimer, &QTimer::timeout, this, &VisibilityManager::updateMouseScreenGhostWindows);

    connect(qGuiApp, &QGuiApplication::screenAdded, this, &VisibilityManager::scheduleMouseScreenGhostWindowsUpdate);
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, &VisibilityManager::scheduleMouseScreenGhostWindowsUpdate);
    connect(m_latteView->positioner(), &Latte::ViewPart::Positioner::currentScreenChanged, this, &VisibilityManager::scheduleMouseScreenGhostWindowsUpdate);
    connect(m_corona->layoutsManager(), &Layouts::Manager::centralLayoutsChanged, this, [this]() {
        updateMouseScreenLayoutConnections();
        scheduleMouseScreenGhostWindowsUpdate();
    });
    updateMouseScreenLayoutConnections();

    connect(this, &VisibilityManager::mustBeShown, this, [this]() {
        if (m_latteView && !m_latteView->isVisible()) {
            m_latteView->setVisible(true);
        }
    });

    if (m_latteView) {
        connect(m_latteView, &Latte::View::eventTriggered, this, &VisibilityManager::viewEventManager);

        connect(m_latteView, &Latte::View::inEditModeChanged, this, &VisibilityManager::initViewFlags);

        //! Frame Extents
        connect(m_latteView, &Latte::View::headThicknessGapChanged, this, &VisibilityManager::onHeadThicknessChanged);
        connect(m_latteView, &Latte::View::locationChanged, this, [this]() {
            //! Resend frame extents because their geometry has changed
            const bool forceUpdate{true};
            publishFrameExtents(forceUpdate);
            scheduleMouseScreenGhostWindowsUpdate();
        });

        connect(m_latteView, &Latte::View::typeChanged, this, [this]() {
            if (m_latteView->inEditMode()) {
                //! Resend frame extents because type has changed
                const bool forceUpdate{true};
                publishFrameExtents(forceUpdate);
            }
        });

        connect(m_latteView, &Latte::View::forcedShown, this, [this]() {
            //! Resend frame extents to compositor otherwise because compositor cleared
            //! them with no reason when the user is closing an activity
            const bool forceUpdate{true};
            publishFrameExtents(forceUpdate);
        });

        connect(this, &VisibilityManager::modeChanged, this, [this]() {
            Q_EMIT m_latteView->availableScreenRectChangedFrom(m_latteView);
        });

        //! Send frame extents on startup, this is really necessary when recreating a view.
        const bool forceUpdate{true};
        publishFrameExtents(forceUpdate);
    }

    m_timerShow.setSingleShot(true);
    m_timerHide.setSingleShot(true);

    connect(&m_timerShow, &QTimer::timeout, this, [this]() {
        if (m_isHidden ||  m_isBelowLayer) {
            Q_EMIT mustBeShown();
        }
    });

    connect(&m_timerHide, &QTimer::timeout, this, [this]() {
        if (!hidingIsBlocked() && !m_isHidden && !m_isBelowLayer && !m_dragEnter) {
            if (m_isFloatingGapWindowEnabled) {
                //! first check if mouse is inside the floating gap
                checkMouseInFloatingArea();
            } else {
                //! immediate call
                Q_EMIT mustBeHide();
            }
        }
    });

    m_timerPublishFrameExtents.setInterval(1500);
    m_timerPublishFrameExtents.setSingleShot(true);
    connect(&m_timerPublishFrameExtents, &QTimer::timeout, this, [this]() { publishFrameExtents(); });

    m_timerBlockStrutsUpdate.setInterval(1000);
    m_timerBlockStrutsUpdate.setSingleShot(true);
    connect(&m_timerBlockStrutsUpdate, &QTimer::timeout, this, [this]() { updateStrutsBasedOnLayoutsAndActivities(); });

    if (auto *containment = m_latteView->containment()) {
        // Plasma keeps a removed containment alive while Undo is available.
        // Release its exclusive zone immediately and republish it on Undo.
        connect(containment, &Plasma::Containment::destroyedChanged, this, [this]() {
            if (m_mode == Types::AlwaysVisible) {
                updateStrutsBasedOnLayoutsAndActivities();
            }
        });
    }

    restoreConfig();

    //! connect save values after they have been restored
    connect(this, &VisibilityManager::enableKWinEdgesChanged, this, &VisibilityManager::saveConfig);
    connect(this, &VisibilityManager::showOnMouseScreenChanged, this, &VisibilityManager::saveConfig);
    connect(this, &VisibilityManager::modeChanged, this, &VisibilityManager::saveConfig);
    connect(this, &VisibilityManager::raiseOnDesktopChanged, this, &VisibilityManager::saveConfig);
    connect(this, &VisibilityManager::raiseOnActivityChanged, this, &VisibilityManager::saveConfig);
    connect(this, &VisibilityManager::timerShowChanged, this, &VisibilityManager::saveConfig);
    connect(this, &VisibilityManager::timerHideChanged, this, &VisibilityManager::saveConfig);
}

VisibilityManager::~VisibilityManager()
{
    qCDebug(latteView) << "VisibilityManager deleting...";
    deleteMouseScreenGhostWindows();
    m_wm->removeViewStruts(*m_latteView);

    if (m_edgeGhostWindow) {
        m_edgeGhostWindow->deleteLater();
    }

    if (m_floatingGapWindow) {
        m_floatingGapWindow->deleteLater();
    }
}

//! Struts
int VisibilityManager::strutsThickness() const
{
    return m_strutsThickness;
}

void VisibilityManager::setStrutsThickness(int thickness)
{
    if (m_strutsThickness == thickness) {
        return;
    }

    m_strutsThickness = thickness;
    Q_EMIT strutsThicknessChanged();
}

Types::Visibility VisibilityManager::mode() const
{
    return m_mode;
}

void VisibilityManager::initViewFlags()
{
    if ((m_mode == Types::WindowsCanCover || m_mode == Types::WindowsAlwaysCover) && (!m_latteView->inEditMode())) {
        setViewOnBackLayer();
    } else if (isSidebar() && m_latteView->inEditMode()) {
        m_wm->setViewExtraFlags(m_latteView, true, Types::AlwaysVisible);
        setIsBelowLayer(false);
    } else {
        setViewOnFrontLayer();
    }
}

void VisibilityManager::setViewOnBackLayer()
{
    m_wm->setViewExtraFlags(m_latteView, false, Types::WindowsAlwaysCover);
    setIsBelowLayer(true);
}

void VisibilityManager::setViewOnFrontLayer()
{
    m_wm->setViewExtraFlags(m_latteView, true, m_mode);
    setIsBelowLayer(false);
}

void VisibilityManager::setMode(Latte::Types::Visibility mode)
{
    if (m_mode == mode) {
        return;
    }

    qCDebug(latteView) << "Updating visibility mode to  :::: " << mode;

    Q_ASSERT_X(mode != Types::None, staticMetaObject.className(), "set visibility to Types::None");

    // clear mode
    for (auto &c : m_connections) {
        disconnect(c);
    }

    int base{0};

    m_timerBlockStrutsUpdate.stop();
    m_publishedStruts = QRect();
    m_publishedStrutsScreen.clear();

    if (m_mode == Types::AlwaysVisible) {
        //! remove struts for old always visible mode
        m_wm->removeViewStruts(*m_latteView);
    }

    m_timerShow.stop();
    m_timerHide.stop();
    m_mode = mode;

    initViewFlags();

    if (mode != Types::AlwaysVisible && mode != Types::WindowsGoBelow) {
        m_connections[0] = connect(m_wm, &WindowSystem::AbstractWindowInterface::currentDesktopChanged, this, [this] {
            if (m_raiseOnDesktopChange) {
                raiseViewTemporarily();
            }
        });
        m_connections[1] = connect(m_wm, &WindowSystem::AbstractWindowInterface::currentActivityChanged, this, [this]() {
            if (m_raiseOnActivityChange) {
                raiseViewTemporarily();
            } else {
                updateHiddenState();
            }
        });

        base = 2;
    }

    switch (m_mode) {
        case Types::AlwaysVisible: {
            if (m_latteView->containment() && m_latteView->screen()) {
                updateStrutsBasedOnLayoutsAndActivities();
            }

            m_connections[base] = connect(this, &VisibilityManager::strutsThicknessChanged, this, &VisibilityManager::updateStrutsAfterTimer);

            // disabling this call because it was creating too many struts calls and   ???
            // could create reduced responsiveness for DynamicStruts Scenario(for example ??
            // when dragging active window from a floating dock) ???
            m_connections[base + 1] = connect(m_latteView, &Latte::View::absoluteGeometryChanged, this, &VisibilityManager::updateStrutsAfterTimer);

            m_connections[base + 2] = connect(m_corona->activitiesConsumer(), &KActivities::Consumer::currentActivityChanged, this, [this]() {
                if (m_corona && m_corona->layoutsManager()->memoryUsage() == MemoryUsage::MultipleLayouts) {
                    updateStrutsBasedOnLayoutsAndActivities(true);
                }
            });

            //! Recompute struts when screen geometry changes on multi-screen setups.
            m_connections[base + 3] = connect(m_corona->screenPool(), &Latte::ScreenPool::screenGeometryChanged, this, &VisibilityManager::updateStrutsAfterTimer);

            m_connections[base + 4] = connect(m_latteView, &Latte::View::activitiesChanged, this, [this]() {
                updateStrutsBasedOnLayoutsAndActivities(true);
            });

            m_connections[base + 5] = connect(m_latteView, &Latte::View::screenGeometryChanged, this, &VisibilityManager::updateStrutsAfterTimer);

            raiseView(true);
            break;
        }

        case Types::AutoHide: {
            m_connections[base] = connect(this, &VisibilityManager::containsMouseChanged, this, [this]() {
                raiseView(m_containsMouse);
            });

            raiseView(m_containsMouse);
            break;
        }

        case Types::DodgeActive: {
            m_connections[base] = connect(this, &VisibilityManager::containsMouseChanged
                                          , this, &VisibilityManager::dodgeActive);
            m_connections[base + 1] = connect(m_latteView->windowsTracker()->currentScreen(), &TrackerPart::CurrentScreenTracker::activeWindowTouchingChanged
                                              , this, &VisibilityManager::dodgeActive);

            dodgeActive();
            break;
        }

        case Types::DodgeMaximized: {
            m_connections[base] = connect(this, &VisibilityManager::containsMouseChanged
                                          , this, &VisibilityManager::dodgeMaximized);
            m_connections[base + 1] = connect(m_latteView->windowsTracker()->currentScreen(), &TrackerPart::CurrentScreenTracker::activeWindowMaximizedChanged
                                              , this, &VisibilityManager::dodgeMaximized);

            dodgeMaximized();
            break;
        }

        case Types::DodgeAllWindows: {
            m_connections[base] = connect(this, &VisibilityManager::containsMouseChanged
                                          , this, &VisibilityManager::dodgeAllWindows);

            m_connections[base + 1] = connect(m_latteView->windowsTracker()->currentScreen(), &TrackerPart::CurrentScreenTracker::existsWindowTouchingChanged
                                              , this, &VisibilityManager::dodgeAllWindows);

            dodgeAllWindows();
            break;
        }

        case Types::WindowsGoBelow:
            break;

        case Types::WindowsCanCover:
            m_connections[base] = connect(this, &VisibilityManager::containsMouseChanged, this, [this]() {
                raiseView(m_containsMouse);
            });

            raiseView(m_containsMouse);
            break;

        case Types::WindowsAlwaysCover:
            break;

        case Types::SidebarOnDemand:
            m_connections[base] = connect(m_latteView, &Latte::View::inEditModeChanged, this, [this]() {
                if (!m_latteView->inEditMode()) {
                    m_isRequestedShownSidebarOnDemand = false;
                    updateHiddenState();
                }
            });

            m_isRequestedShownSidebarOnDemand = false;
            updateHiddenState();
            break;

        case Types::SidebarAutoHide:
            m_connections[base] = connect(this, &VisibilityManager::containsMouseChanged, this, [this]() {
                if (!m_latteView->inEditMode()) {
                    updateHiddenState();
                }
            });

            m_connections[base + 1] = connect(m_latteView, &Latte::View::inEditModeChanged, this, [this]() {
                if (m_latteView->inEditMode() && !m_isHidden) {
                    updateHiddenState();
                }
            });

            toggleHiddenState();
            break;

        default:
            break;
    }

    Q_EMIT modeChanged();
}

void VisibilityManager::updateStrutsAfterTimer()
{
    bool execute = !m_timerBlockStrutsUpdate.isActive();

    m_timerBlockStrutsUpdate.start();

    if (execute) {
        updateStrutsBasedOnLayoutsAndActivities();
    }
}

void VisibilityManager::updateSidebarState()
{
    bool cursidebarstate = ((m_mode == Types::SidebarOnDemand)
                            || (m_mode == Types::SidebarAutoHide));

    if (m_isSidebar == cursidebarstate) {
        return;
    }

    m_isSidebar = cursidebarstate;
    Q_EMIT isSidebarChanged();

}

void VisibilityManager::updateStrutsBasedOnLayoutsAndActivities(bool forceUpdate)
{
    bool inMultipleLayoutsAndCurrent = (m_corona->layoutsManager()->memoryUsage() == MemoryUsage::MultipleLayouts
                                        && m_latteView->layout() && !m_latteView->positioner()->inRelocationAnimation()
                                        && m_latteView->layout()->isCurrent());

    // The positioner owns the intended output. On Wayland, a surface spanning
    // a fractional boundary can temporarily report its neighbour via QWindow.
    // Publishing from that screen stacks both struts on the same output.
    auto *screen = m_latteView->positioner()->screenToFollow();

    if (screen && m_strutsThickness > 0 && canSetStrut() && (m_corona->layoutsManager()->memoryUsage() == MemoryUsage::SingleLayout || inMultipleLayoutsAndCurrent)) {
        const QRect computedStruts = acceptableStruts(screen->geometry());
        const QString screenName = screen->name();

        if (m_publishedStruts != computedStruts || m_publishedStrutsScreen != screenName || forceUpdate) {
            //! Force update is needed when very important events happen in DE and there is a chance
            //! that previously even though struts where sent the DE did not accept them.
            //! Such a case is when STOPPING an Activity and windows faulty become invisible even
            //! though they should not. In such case setting struts when the windows are hidden
            //! the struts do not take any effect
            m_publishedStruts = computedStruts;
            m_publishedStrutsScreen = screenName;
            m_wm->setViewStruts(*m_latteView, *screen, m_publishedStruts, m_latteView->location());
        }
    } else {
        m_publishedStruts = QRect();
        m_publishedStrutsScreen.clear();
        m_wm->removeViewStruts(*m_latteView);
    }
}

bool VisibilityManager::canSetStrut() const
{
    const auto *containment = m_latteView->containment();
    if (!containment || containment->destroyed() || m_latteView->positioner()->isOffScreen()) {
        return false;
    }

    // Wayland-only build: trust compositor-provided struts behavior.
    return true;
}

QRect VisibilityManager::acceptableStruts(const QRect &screenGeometry) const
{
    QRect calcs;

    switch (m_latteView->location()) {
        case Plasma::Types::TopEdge: {
            calcs = QRect(screenGeometry.x(), screenGeometry.top(), screenGeometry.width(), m_strutsThickness);
            break;
        }

        case Plasma::Types::BottomEdge: {
            int y = screenGeometry.bottom() - m_strutsThickness + 1 /* +1, is needed in order to not leave a gap at screen_edge*/;
            calcs = QRect(screenGeometry.x(), y, screenGeometry.width(), m_strutsThickness);
            break;
        }

        case Plasma::Types::LeftEdge: {
            calcs = QRect(screenGeometry.left(), screenGeometry.y(), m_strutsThickness, screenGeometry.height());
            break;
        }

        case Plasma::Types::RightEdge: {
            int x = screenGeometry.right() - m_strutsThickness + 1 /* +1, is needed in order to not leave a gap at screen_edge*/;
            calcs = QRect(x, screenGeometry.y(), m_strutsThickness, screenGeometry.height());
            break;
        }

        case Plasma::Types::Floating:
        case Plasma::Types::Desktop:
        case Plasma::Types::FullScreen:
        default:
            // Struts only apply to edge-aligned panels.
            break;
    }

    return calcs;
}

bool VisibilityManager::raiseOnDesktop() const
{
    return m_raiseOnDesktopChange;
}

void VisibilityManager::setRaiseOnDesktop(bool enable)
{
    if (enable == m_raiseOnDesktopChange)
        return;

    m_raiseOnDesktopChange = enable;
    Q_EMIT raiseOnDesktopChanged();
}

bool VisibilityManager::raiseOnActivity() const
{
    return m_raiseOnActivityChange;
}

void VisibilityManager::setRaiseOnActivity(bool enable)
{
    if (enable == m_raiseOnActivityChange)
        return;

    m_raiseOnActivityChange = enable;
    Q_EMIT raiseOnActivityChanged();
}

bool VisibilityManager::isBelowLayer() const
{
    return m_isBelowLayer;
}

void VisibilityManager::setIsBelowLayer(bool below)
{
    if (m_isBelowLayer == below) {
        return;
    }

    m_isBelowLayer = below;

    updateGhostWindowState();

    Q_EMIT isBelowLayerChanged();
}

bool VisibilityManager::isHidden() const
{
    return m_isHidden;
}

void VisibilityManager::setIsHidden(bool isHidden)
{
    if (m_isHidden == isHidden)
        return;

    m_isHidden = isHidden;
    updateGhostWindowState();

    Q_EMIT isHiddenChanged();
}

bool VisibilityManager::isShownFully() const
{
    return m_isShownFully;
}

void VisibilityManager::setIsShownFully(bool fully)
{
    if (m_isShownFully == fully) {
        return;
    }

    m_isShownFully = fully;
    Q_EMIT isShownFullyChanged();
}

bool VisibilityManager::hidingIsBlocked() const
{
    return m_blockHidingEvents.isBlocked();
}

bool VisibilityManager::isFloatingGapWindowEnabled() const
{
    return m_isFloatingGapWindowEnabled;
}

void VisibilityManager::setIsFloatingGapWindowEnabled(bool enabled)
{
    if (m_isFloatingGapWindowEnabled == enabled) {
        return;
    }

    m_isFloatingGapWindowEnabled = enabled;
    Q_EMIT isFloatingGapWindowEnabledChanged();
}

bool VisibilityManager::showOnMouseScreen() const
{
    return m_showOnMouseScreen;
}

void VisibilityManager::setShowOnMouseScreen(bool enabled)
{
    if (m_showOnMouseScreen == enabled) {
        return;
    }

    m_showOnMouseScreen = enabled;
    Q_EMIT showOnMouseScreenChanged();
}

bool VisibilityManager::mouseScreenFollowingIsSupported() const
{
    const bool supportedMode = (m_mode == Types::AlwaysVisible || m_mode == Types::AutoHide);

    if (!supportedMode || m_latteView->location() != Plasma::Types::BottomEdge
        || qGuiApp->screens().count() < 2) {
        return false;
    }

    const auto views = m_corona->layoutsManager()->synchronizer()->currentViews();
    return views.count() == 1 && views.constFirst() == m_latteView;
}

bool VisibilityManager::mouseScreenFollowingIsActive() const
{
    return m_showOnMouseScreen && mouseScreenFollowingIsSupported();
}

bool VisibilityManager::hasBlockHidingEvent(const QString &type)
{
    return m_blockHidingEvents.hasEvent(type);
}

void VisibilityManager::addBlockHidingEvent(const QString &type)
{
    if (m_blockHidingEvents.addEvent(type)) {
        Q_EMIT hidingIsBlockedChanged();
    }
}

void VisibilityManager::removeBlockHidingEvent(const QString &type)
{
    if (m_blockHidingEvents.removeEvent(type)) {
        Q_EMIT hidingIsBlockedChanged();
    }
}

void VisibilityManager::onHidingIsBlockedChanged()
{
    if (hidingIsBlocked()) {
        m_timerHide.stop();
        Q_EMIT mustBeShown();
    } else {
        updateHiddenState();
    }
}

void VisibilityManager::onHeadThicknessChanged()
{
    if (!m_timerPublishFrameExtents.isActive()) {
        m_timerPublishFrameExtents.start();
    }
}

void VisibilityManager::publishFrameExtents(bool forceUpdate)
{
    if (m_frameExtentsHeadThicknessGap != m_latteView->headThicknessGap()
        || m_frameExtentsLocation != m_latteView->location()
        || forceUpdate) {

        m_frameExtentsLocation = m_latteView->location();
        m_frameExtentsHeadThicknessGap = m_latteView->headThicknessGap();

        QMargins frameExtents(0, 0, 0, 0);

        if (m_latteView->location() == Plasma::Types::LeftEdge) {
            frameExtents.setRight(m_frameExtentsHeadThicknessGap);
        } else if (m_latteView->location() == Plasma::Types::TopEdge) {
            frameExtents.setBottom(m_frameExtentsHeadThicknessGap);
        } else if (m_latteView->location() == Plasma::Types::RightEdge) {
            frameExtents.setLeft(m_frameExtentsHeadThicknessGap);
        } else {
            frameExtents.setTop(m_frameExtentsHeadThicknessGap);
        }

        qCDebug(latteView) << " -> Frame Extents :: " << m_frameExtentsLocation << " __ " << " extents :: " << frameExtents;

        if (!frameExtents.isNull()) {
            //! When a view returns its frame extents to zero then that triggers a compositor
            //! strange behavior that moves/hides the view totally and freezes entire Latte
            //! this is why we have blocked that setting
            m_wm->setFrameExtents(m_latteView, frameExtents);
        }
    }
}

int VisibilityManager::timerShow() const
{
    return m_timerShow.interval();
}

void VisibilityManager::setTimerShow(int msec)
{
    if (m_timerShow.interval() == msec) {
        return;
    }

    m_timerShow.setInterval(msec);
    Q_EMIT timerShowChanged();
}

int VisibilityManager::timerHide() const
{
    return m_timerHideInterval;
}

void VisibilityManager::setTimerHide(int msec)
{
    int interval = qMax(HIDEMINIMUMINTERVAL, msec);

    if (m_timerHideInterval == interval) {
        return;
    }

    m_timerHideInterval = interval;
    m_timerHide.setInterval(interval);
    Q_EMIT timerHideChanged();
}

bool VisibilityManager::isSidebar() const
{
    return m_mode == Latte::Types::SidebarOnDemand || m_mode == Latte::Types::SidebarAutoHide;
}

bool VisibilityManager::supportsKWinEdges() const
{
    return (m_edgeGhostWindow != nullptr);
}

void VisibilityManager::setHelperWindowsSuspended(bool suspended)
{
    if (m_helperWindowsSuspended == suspended) {
        return;
    }

    m_helperWindowsSuspended = suspended;

    if (suspended) {
        deleteEdgeGhostWindow();
        deleteMouseScreenGhostWindows();
        deleteFloatingGapWindow();
        return;
    }

    updateKWinEdgesSupport();
    updateMouseScreenGhostWindows();
    onIsFloatingGapWindowEnabledChanged();
    updateGhostWindowState();
}

void VisibilityManager::updateGhostWindowState()
{
    const bool inCurrentLayout = (m_corona->layoutsManager()->memoryUsage() == MemoryUsage::SingleLayout ||
                                  (m_corona->layoutsManager()->memoryUsage() == MemoryUsage::MultipleLayouts
                                   && m_latteView->layout() && !m_latteView->positioner()->inRelocationAnimation()
                                   && m_latteView->layout()->isCurrent()));

    if (supportsKWinEdges()) {
        if (inCurrentLayout) {
            if (m_mode == Latte::Types::WindowsCanCover) {
                m_wm->setActiveEdge(m_edgeGhostWindow, m_isBelowLayer && !m_containsMouse);
            } else {
                bool activated = (m_isHidden && !windowContainsMouse());

                m_wm->setActiveEdge(m_edgeGhostWindow, activated);
            }
        } else {
            m_wm->setActiveEdge(m_edgeGhostWindow, false);
        }
    }

    for (auto *window : std::as_const(m_mouseScreenGhostWindows)) {
        const bool active = m_isHidden || m_mode == Types::AlwaysVisible;
        m_wm->setActiveEdge(window, inCurrentLayout && active);
    }
}

void VisibilityManager::hide()
{
    // Wayland-only: visibility is managed via mustBeHidden signal + compositor, not setVisible().
}

void VisibilityManager::show()
{
    // Wayland-only: visibility is managed via mustBeShown signal + compositor, not setVisible().
}

void VisibilityManager::toggleHiddenState()
{
    if (!m_latteView->inEditMode()) {
        if (isSidebar()) {
            if (m_mode == Latte::Types::SidebarOnDemand) {
                m_isRequestedShownSidebarOnDemand = !m_isRequestedShownSidebarOnDemand;
                updateHiddenState();
            } else if (m_mode == Latte::Types::SidebarAutoHide) {
                if (m_isHidden) {
                    Q_EMIT mustBeShown();
                    startTimerHide(SIDEBARAUTOHIDEMINIMUMSHOW + m_timerHideInterval);
                } else if (!hidingIsBlocked()) {
                    Q_EMIT mustBeHide();
                }
            }
        } else {
        }
    }
}

void VisibilityManager::updateHiddenState()
{
    if (m_dragEnter)
        return;

    switch (m_mode) {
        case Types::AutoHide:
        case Types::WindowsCanCover:
            raiseView(m_containsMouse);
            break;

        case Types::DodgeActive:
            dodgeActive();
            break;

        case Types::DodgeMaximized:
            dodgeMaximized();
            break;

        case Types::DodgeAllWindows:
            dodgeAllWindows();
            break;

        case Types::SidebarOnDemand:
            raiseView(m_latteView->inEditMode() || m_isRequestedShownSidebarOnDemand);
            break;

        case Types::SidebarAutoHide:
            raiseView(m_latteView->inEditMode() || (m_containsMouse && !m_isHidden));
            break;

        default:
            break;
    }
}

void VisibilityManager::raiseView(bool raise)
{
    if (m_mode == Latte::Types::SidebarOnDemand) {
        if (raise && m_isHidden) {
            Q_EMIT mustBeShown();
        } else if (!raise && !m_isHidden && !m_dragEnter && !hidingIsBlocked()) {
            Q_EMIT mustBeHide();
        }

        return;
    }

    if (raise) {
        m_timerHide.stop();

        if (!m_timerShow.isActive()) {
            m_timerShow.start();
        }
    } else if (!m_dragEnter && !hidingIsBlocked()) {
        m_timerShow.stop();

        if (m_hideNow) {
            m_hideNow = false;
            Q_EMIT mustBeHide();
        } else if (!m_timerHide.isActive()) {
            startTimerHide();
        }
    }
}

void VisibilityManager::raiseViewTemporarily()
{
    if (m_raiseTemporarily)
        return;

    m_raiseTemporarily = true;
    m_timerHide.stop();
    m_timerShow.stop();

    if (m_isHidden)
        Q_EMIT mustBeShown();

    QTimer::singleShot(qBound(1800, 2 * m_timerHide.interval(), 3000), this, [&]() {
        m_raiseTemporarily = false;
        m_hideNow = true;
        updateHiddenState();
    });
}

void VisibilityManager::applyActivitiesToHiddenWindows(const QStringList &activities)
{
    if (m_edgeGhostWindow) {
        m_wm->setWindowOnActivities(m_edgeGhostWindow->trackedWindowId(), activities);
    }

    if (m_floatingGapWindow) {
        m_wm->setWindowOnActivities(m_floatingGapWindow->trackedWindowId(), activities);
    }

    for (auto *window : std::as_const(m_mouseScreenGhostWindows)) {
        m_wm->setWindowOnActivities(window->trackedWindowId(), activities);
    }
}

void VisibilityManager::startTimerHide(const int &msec)
{
    if (msec == 0) {
        m_timerHide.start(m_timerHideInterval);
    } else {
        m_timerHide.start(msec);
    }
}

void VisibilityManager::dodgeActive()
{
    if (m_raiseTemporarily)
        return;

    //!don't send false raiseView signal when containing mouse
    if (m_containsMouse) {
        raiseView(true);
        return;
    }

    raiseView(!m_latteView->windowsTracker()->currentScreen()->activeWindowTouching());
}

void VisibilityManager::dodgeMaximized()
{
    if (m_raiseTemporarily)
        return;

    //!don't send false raiseView signal when containing mouse
    if (m_containsMouse) {
        raiseView(true);
        return;
    }

    raiseView(!m_latteView->windowsTracker()->currentScreen()->activeWindowMaximized());
}

void VisibilityManager::dodgeAllWindows()
{
    if (m_raiseTemporarily)
        return;

    if (m_containsMouse) {
        raiseView(true);
        return;
    }

    bool windowIntersects{m_latteView->windowsTracker()->currentScreen()->activeWindowTouching() || m_latteView->windowsTracker()->currentScreen()->existsWindowTouching()};

    raiseView(!windowIntersects);
}

void VisibilityManager::saveConfig()
{
    if (!m_latteView->containment()) {
        return;
    }

    auto config = m_latteView->containment()->config();

    config.writeEntry(QStringLiteral("enableKWinEdges"), m_enableKWinEdgesFromUser);
    config.writeEntry(QStringLiteral("showOnMouseScreen"), m_showOnMouseScreen);
    config.writeEntry(QStringLiteral("timerShow"), m_timerShow.interval());
    config.writeEntry(QStringLiteral("timerHide"), m_timerHideInterval);
    config.writeEntry(QStringLiteral("raiseOnDesktopChange"), m_raiseOnDesktopChange);
    config.writeEntry(QStringLiteral("raiseOnActivityChange"), m_raiseOnActivityChange);
    config.writeEntry(QStringLiteral("visibility"), static_cast<int>(m_mode));

    Latte::syncConfig(config);
}

void VisibilityManager::restoreConfig()
{
    auto config = m_latteView->containment()->config();
    setTimerHide(qMax(HIDEMINIMUMINTERVAL, config.readEntry(QStringLiteral("timerHide"), 700)));
    setTimerShow(config.readEntry(QStringLiteral("timerShow"), 0));
    setEnableKWinEdges(config.readEntry(QStringLiteral("enableKWinEdges"), true));
    setShowOnMouseScreen(config.readEntry(QStringLiteral("showOnMouseScreen"), false));
    setRaiseOnDesktop(config.readEntry(QStringLiteral("raiseOnDesktopChange"), false));
    setRaiseOnActivity(config.readEntry(QStringLiteral("raiseOnActivityChange"), false));

    setMode(static_cast<Types::Visibility>(config.readEntry(QStringLiteral("visibility"), static_cast<int>(Types::DodgeActive))));
}

bool VisibilityManager::containsMouse() const
{
    return m_containsMouse;
}

void VisibilityManager::setContainsMouse(bool contains)
{
    if (m_containsMouse == contains) {
        return;
    }

    m_containsMouse = contains;
    Q_EMIT containsMouseChanged();
}

bool VisibilityManager::windowContainsMouse()
{
    return m_containsMouse || (m_edgeGhostWindow && m_edgeGhostWindow->containsMouse());
}

void VisibilityManager::checkMouseInFloatingArea()
{
    if (m_isFloatingGapWindowEnabled) {
        if (!m_floatingGapWindow) {
            createFloatingGapWindow();
        }

        //! No window is created while the helper windows are suspended.
        if (m_floatingGapWindow) {
            m_floatingGapWindow->callAsyncContainsMouse();
        }
    }
}

void VisibilityManager::viewEventManager(QEvent *ev)
{
    switch (ev->type()) {
        case QEvent::Enter:
            setContainsMouse(true);
            break;

        case QEvent::Leave:
            m_dragEnter = false;
            setContainsMouse(false);
            break;

        case QEvent::DragEnter:
            m_dragEnter = true;

            if (m_isHidden && !isSidebar()) {
                Q_EMIT mustBeShown();
            }

            break;

        case QEvent::DragLeave:
        case QEvent::Drop:
            m_dragEnter = false;
            updateHiddenState();
            break;

        default:
            break;
    }
}

//! KWin Edges Support functions
bool VisibilityManager::enableKWinEdges() const
{
    return m_enableKWinEdgesFromUser;
}

void VisibilityManager::setEnableKWinEdges(bool enable)
{
    if (m_enableKWinEdgesFromUser == enable) {
        return;
    }

    m_enableKWinEdgesFromUser = enable;

    Q_EMIT enableKWinEdgesChanged();
}

void VisibilityManager::updateKWinEdgesSupport()
{
    if (m_mode == Types::AutoHide
        || m_mode == Types::DodgeActive
        || m_mode == Types::DodgeAllWindows
        || m_mode == Types::DodgeMaximized) {

        if (m_enableKWinEdgesFromUser) {
            createEdgeGhostWindow();
        } else if (!m_enableKWinEdgesFromUser) {
            deleteEdgeGhostWindow();
        }
    } else if (m_mode == Types::WindowsCanCover) {
        createEdgeGhostWindow();
    } else {
        deleteEdgeGhostWindow();
    }
}

void VisibilityManager::onIsFloatingGapWindowEnabledChanged()
{
    if (m_isFloatingGapWindowEnabled) {
        createFloatingGapWindow();
    } else {
        deleteFloatingGapWindow();
    }
}

void VisibilityManager::createEdgeGhostWindow()
{
    //! A mode or settings change during a logout must not map it again.
    if (m_helperWindowsSuspended) {
        return;
    }

    if (!m_edgeGhostWindow) {
        m_edgeGhostWindow = new ScreenEdgeGhostWindow(m_latteView);

        connect(m_edgeGhostWindow, &ScreenEdgeGhostWindow::containsMouseChanged, this, [=, this](bool contains) {
            if (contains) {
                raiseView(true);
            } else {
                m_timerShow.stop();
                updateGhostWindowState();
            }
        });

        connect(m_edgeGhostWindow, &ScreenEdgeGhostWindow::dragEntered, this, [this]() {
            if (m_isHidden) {
                Q_EMIT mustBeShown();
            }
        });

        m_connectionsKWinEdges[0] = connect(m_wm, &WindowSystem::AbstractWindowInterface::currentActivityChanged,
        this, [&]() {
            bool inCurrentLayout = (m_corona->layoutsManager()->memoryUsage() == MemoryUsage::SingleLayout ||
                                    (m_corona->layoutsManager()->memoryUsage() == MemoryUsage::MultipleLayouts
                                     && m_latteView->layout() && !m_latteView->positioner()->inRelocationAnimation()
                                     && m_latteView->layout()->isCurrent()));

            if (m_edgeGhostWindow) {
                if (inCurrentLayout) {
                    m_wm->setActiveEdge(m_edgeGhostWindow, m_isHidden);
                } else {
                    m_wm->setActiveEdge(m_edgeGhostWindow, false);
                }
            }
        });

        Q_EMIT supportsKWinEdgesChanged();
    }
}

void VisibilityManager::deleteEdgeGhostWindow()
{
    if (m_edgeGhostWindow) {
        m_edgeGhostWindow->deleteLater();
        m_edgeGhostWindow = nullptr;

        for (auto &c : m_connectionsKWinEdges) {
            disconnect(c);
        }

        Q_EMIT supportsKWinEdgesChanged();
    }
}

void VisibilityManager::scheduleMouseScreenGhostWindowsUpdate()
{
    updateMouseScreenFollowingSupported();
    m_mouseScreenGhostTimer.start();
}

void VisibilityManager::updateMouseScreenFollowingSupported()
{
    const bool supported = mouseScreenFollowingIsSupported();

    if (m_mouseScreenFollowingSupported == supported) {
        return;
    }

    m_mouseScreenFollowingSupported = supported;
    Q_EMIT mouseScreenFollowingIsSupportedChanged();
}

void VisibilityManager::updateMouseScreenLayoutConnections()
{
    for (auto &connection : m_mouseScreenLayoutConnections) {
        disconnect(connection);
    }

    m_mouseScreenLayoutConnections.clear();

    const auto layouts = m_corona->layoutsManager()->currentLayouts();

    for (auto *layout : layouts) {
        if (layout) {
            m_mouseScreenLayoutConnections << connect(layout, &Layout::GenericLayout::viewsCountChanged,
                                                      this, &VisibilityManager::scheduleMouseScreenGhostWindowsUpdate);
        }
    }
}

void VisibilityManager::updateMouseScreenGhostWindows()
{
    deleteMouseScreenGhostWindows();

    auto *positioner = m_latteView->positioner();
    const bool active = mouseScreenFollowingIsActive();

    if (!active && !positioner->inRelocationAnimation() && positioner->screenToFollow()
        && positioner->currentScreenName() != positioner->screenToFollow()->name()) {
        m_latteView->reconsiderScreen();
    }

    if (!active || m_helperWindowsSuspended) {
        return;
    }

    for (const auto screens = qGuiApp->screens(); auto *screen : screens) {
        if (!screen || screen == positioner->screenToFollow()) {
            continue;
        }

        auto *window = new ScreenEdgeGhostWindow(m_latteView, screen);
        m_mouseScreenGhostWindows.append(window);
        const QPointer<ScreenEdgeGhostWindow> guardedWindow(window);

        connect(window, &ScreenEdgeGhostWindow::containsMouseChanged, this, [this, guardedWindow](bool contains) {
            if (!contains || !guardedWindow || !mouseScreenFollowingIsActive()) {
                return;
            }

            QScreen *targetScreen = guardedWindow->targetScreen();

            if (!targetScreen) {
                return;
            }

            if (m_latteView->positioner()->screenToFollow() != targetScreen) {
                m_latteView->positioner()->setScreenToFollow(targetScreen, false);
                m_latteView->positioner()->immediateSyncGeometry();
            }

            raiseView(true);
        });

        m_wm->setActiveEdge(window, m_isHidden || m_mode == Types::AlwaysVisible);
    }
}

void VisibilityManager::deleteMouseScreenGhostWindows()
{
    const auto windows = m_mouseScreenGhostWindows;
    m_mouseScreenGhostWindows.clear();

    for (auto *window : windows) {
        window->hideWithMask();
        window->deleteLater();
    }
}

void VisibilityManager::createFloatingGapWindow()
{
    //! See createEdgeGhostWindow().
    if (m_helperWindowsSuspended) {
        return;
    }

    if (!m_floatingGapWindow) {
        m_floatingGapWindow = new FloatingGapWindow(m_latteView);

        connect(m_floatingGapWindow, &FloatingGapWindow::asyncContainsMouseChanged, this, [=, this](bool contains) {
            if (contains) {
                if (m_isFloatingGapWindowEnabled && !m_isHidden) {
                    //! immediate call after contains mouse checks for mouse in sensitive floating areas
                    updateHiddenState();
                }
            } else {
                if (m_isFloatingGapWindowEnabled && !m_isHidden) {
                    //! immediate call after contains mouse checks for mouse in sensitive floating areas
                    Q_EMIT mustBeHide();
                }
            }
        });
    }
}

void VisibilityManager::deleteFloatingGapWindow()
{
    if (m_floatingGapWindow) {
        m_floatingGapWindow->deleteLater();
        m_floatingGapWindow = nullptr;
    }
}

bool VisibilityManager::supportsFloatingGap() const
{
    return (m_floatingGapWindow != nullptr);
}


//! END: VisibilityManager implementation

}
}
