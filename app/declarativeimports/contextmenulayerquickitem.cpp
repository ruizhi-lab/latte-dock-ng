/*
    SPDX-FileCopyrightText: 2022 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <latte_debug.h>
#include "contextmenulayerquickitem.h"

// local
#include "pluginids.h"
#include "../lattecorona.h"
#include "../layouts/storage.h"
#include "../view/view.h"
#include "../view/windowstracker/currentscreentracker.h"
#include "../view/windowstracker/allscreenstracker.h"
#include "../wm/tracker/lastactivewindow.h"

// Qt
#include <QMouseEvent>
#include <QPointer>
#include <QVersionNumber>
#include <QLatin1String>
#include <QIcon>

// std
#include <memory>

// KDE
#include <KAcceleratorManager>
#include <KActionCollection>
#include <KAuthorized>
#include <KLocalizedString>

// Plasma
#include <Plasma/Applet>
#include <Plasma/Containment>
#include <Plasma/ContainmentActions>
#include <Plasma/Corona>
#include <PlasmaQuick/AppletQuickItem>

namespace Latte {

ContextMenuLayerQuickItem::ContextMenuLayerQuickItem(QQuickItem *parent) :
    QQuickItem(parent)
{
    setAcceptedMouseButtons(Qt::AllButtons);
}

ContextMenuLayerQuickItem::~ContextMenuLayerQuickItem()
{
}

bool ContextMenuLayerQuickItem::menuIsShown() const
{
    return m_contextMenu != nullptr;
}

QObject *ContextMenuLayerQuickItem::view() const
{
    return m_latteView;
}

void ContextMenuLayerQuickItem::setView(QObject *view)
{
    if (m_latteView == view) {
        return;
    }

    m_latteView = qobject_cast<Latte::View *>(view);
    Q_EMIT viewChanged();
}

void ContextMenuLayerQuickItem::onMenuAboutToHide()
{
    if (!m_latteView) {
        return;
    }

    m_latteView->containment()->setStatus(m_lastContainmentStatus);
    m_contextMenu = nullptr;
    Q_EMIT menuChanged();
}

QPoint ContextMenuLayerQuickItem::popUpRelevantToParent(const QRect &parentItem, const QRect popUpRect)
{
    QPoint resultPoint;

    if (!m_latteView) {
        return resultPoint;
    }

    if (m_latteView->location() == Plasma::Types::TopEdge) {
        resultPoint.setX(parentItem.left());
        resultPoint.setY(parentItem.bottom());
    } else if (m_latteView->location() == Plasma::Types::BottomEdge) {
        resultPoint.setX(parentItem.left());
        resultPoint.setY(parentItem.top() - popUpRect.height() - 1);
    } else if (m_latteView->location() == Plasma::Types::LeftEdge) {
        resultPoint.setX(parentItem.right());
        resultPoint.setY(parentItem.top());
    } else if (m_latteView->location() == Plasma::Types::RightEdge) {
        resultPoint.setX(parentItem.left() - popUpRect.width());
        resultPoint.setY(parentItem.top());
    }

    return resultPoint;
}

QPoint ContextMenuLayerQuickItem::popUpRelevantToGlobalPoint(const QRect &, const QRect popUpRect)
{
    QPoint resultPoint;

    if (!m_latteView) {
        return resultPoint;
    }

    if (m_latteView->location() == Plasma::Types::TopEdge) {
        resultPoint.setX(popUpRect.x());
        resultPoint.setY(popUpRect.y() + 1);
    } else if (m_latteView->location() == Plasma::Types::BottomEdge) {
        resultPoint.setX(popUpRect.x());
        resultPoint.setY(popUpRect.y() - popUpRect.height() - 1);
    } else if (m_latteView->location() == Plasma::Types::LeftEdge) {
        resultPoint.setX(popUpRect.x() + 1);
        resultPoint.setY(popUpRect.y());
    } else if (m_latteView->location() == Plasma::Types::RightEdge) {
        resultPoint.setX(popUpRect.x() - popUpRect.width() - 1);
        resultPoint.setY(popUpRect.y());
    }

    return resultPoint;
}

QPoint ContextMenuLayerQuickItem::popUpTopLeft(Plasma::Applet *applet, const QRect popUpRect)
{
    PlasmaQuick::AppletQuickItem *ai = PlasmaQuick::AppletQuickItem::itemForApplet(applet);

    QRect globalItemRect = m_latteView->absoluteGeometry();

    if (ai && applet != m_latteView->containment()) {
        QPointF appletGlobalTopLeft = ai->mapToGlobal(QPointF(ai->x(), ai->y()));
        globalItemRect = QRect(appletGlobalTopLeft.x(), appletGlobalTopLeft.y(), ai->width(), ai->height());
    }

    int itemLength = (m_latteView->formFactor() == Plasma::Types::Horizontal ? globalItemRect.width() : globalItemRect.height());
    int menuLength = (m_latteView->formFactor() == Plasma::Types::Horizontal ? popUpRect.width() : popUpRect.height());

    if ((itemLength > menuLength)
        || (applet == m_latteView->containment())
        || (m_latteView && Layouts::Storage::self()->isSubContainment(m_latteView->corona(), applet))) {
        return popUpRelevantToGlobalPoint(globalItemRect, popUpRect);
    } else {
        return popUpRelevantToParent(globalItemRect, popUpRect);
    }
}


bool ContextMenuLayerQuickItem::closeActiveWindowEnabled() const
{
    return m_closeActiveWindowEnabled;
}

void ContextMenuLayerQuickItem::setCloseActiveWindowEnabled(bool enabled)
{
    if (m_closeActiveWindowEnabled == enabled) {
        return;
    }

    m_closeActiveWindowEnabled = enabled;
    Q_EMIT closeActiveWindowEnabledChanged();
}

void ContextMenuLayerQuickItem::mouseReleaseEvent(QMouseEvent *event)
{
    if (!event || !m_latteView || !m_latteView->containment()) {
        return;
    }

    const QString trigger = Plasma::ContainmentActions::eventToString(event);
    Plasma::ContainmentActions *plugin = m_latteView->containment()->containmentActions().value(trigger);

    // Only consume the release event when there is a real plugin with
    // contextual actions registered for this trigger.  Otherwise let the
    // event propagate so that lower MouseArea items (e.g. the middle-click
    // "Close Active Window" handler in EnvironmentActions) can receive it.
    // Only consume the release event when there is a real plugin with
    // contextual actions registered for this trigger.  Otherwise let the
    // event propagate so that lower MouseArea items can receive it.
    event->setAccepted(plugin && !plugin->contextualActions().isEmpty());
    Q_EMIT menuChanged();
}

void ContextMenuLayerQuickItem::mousePressEvent(QMouseEvent *event)
{
    if (!event || !m_latteView || !m_latteView->containment()) {
        return;
    }

    //even if the menu is executed synchronously, other events may be processed
    //by the qml incubator when plasma is loading, so we need to guard there
    if (m_contextMenu) {
        m_contextMenu->close();
        m_contextMenu = nullptr;
        return;
    }

    const QString trigger = Plasma::ContainmentActions::eventToString(event);
    Plasma::ContainmentActions *plugin = m_latteView->containment()->containmentActions().value(trigger);

    if (!plugin || plugin->contextualActions().isEmpty()) {
        // Middle-click "Close Active Window" from empty areas.
        // The EnvironmentActions MouseArea sits below us in z-order and
        // cannot receive middle-button events that this layer accepts,
        // so handle this action directly.
        if (m_closeActiveWindowEnabled && event->button() == Qt::MiddleButton) {
            auto *tracker = m_latteView->windowsTracker()->currentScreen();

            if (tracker && tracker->lastActiveWindow()) {
                tracker->lastActiveWindow()->requestClose();
            }
        }

        event->setAccepted(false);
        return;
    }

    // the plugin can be a single action or a context menu
    // Don't have an action list? execute as single action
    // and set the event position as action data
    if (plugin->contextualActions().length() == 1) {
        QAction *action = plugin->contextualActions().at(0);
        action->setData(event->pos());
        action->trigger();
        event->accept();
        return;
    }

    //the plugin can be a single action or a context menu
    //Don't have an action list? execute as single action
    //and set the event position as action data
    /*if (plugin->contextualActions().length() == 1) {
            QAction *action = plugin->contextualActions().at(0);
            action->setData(event->pos());
            action->trigger();
            event->accept();
            return;
        }*/
    //FIXME: very inefficient appletAt() implementation
    Plasma::Applet *applet = nullptr;

    //! initialize the appletContainsMethod on the first right click
    if (!m_appletContainsMethod.isValid()) {
        updateAppletContainsMethod();
    }

    for (const auto applets = m_latteView->containment()->applets(); const Plasma::Applet *appletTemp : applets) {
        PlasmaQuick::AppletQuickItem *ai = PlasmaQuick::AppletQuickItem::itemForApplet(const_cast<Plasma::Applet *>(appletTemp));

        if (!ai) {
            continue;
        }

        bool appletContainsMouse = false;

        //! A recreated containment can leave the cached method valid while its
        //! item is gone; use the geometric fallback until it is rediscovered.
        if (m_appletContainsMethod.isValid() && m_appletContainsMethodItem) {
            QVariant retVal;
            m_appletContainsMethod.invoke(m_appletContainsMethodItem, Qt::DirectConnection, Q_RETURN_ARG(QVariant, retVal)
                                          , Q_ARG(QVariant, appletTemp->id()), Q_ARG(QVariant, event->pos()));
            appletContainsMouse = retVal.toBool();
        } else {
            appletContainsMouse = ai->contains(ai->mapFromItem(this, event->pos()));
        }

        if (ai->isVisible() && appletContainsMouse) {
            applet = ai->applet();
            break;
        }
    }

    if (!applet) {
        QPointF sp = event->scenePosition();
        std::function<QQuickItem*(QQuickItem*)> findApplet = [&](QQuickItem * p) -> QQuickItem* {
            for (const auto childItems = p->childItems(); auto *c : childItems) {
                auto *ai = qobject_cast<PlasmaQuick::AppletQuickItem *>(c);

                if (ai && ai->applet() && ai->applet() != m_latteView->containment()
                    && ai->isVisible() && ai->contains(ai->mapFromScene(sp)))
                    return c;

                auto *f = findApplet(c);

                if (f) return f;
            }

            return nullptr;
        };
        QQuickItem *found = findApplet(m_latteView->contentItem());

        if (found) {
            auto *ai = qobject_cast<PlasmaQuick::AppletQuickItem *>(found);
            applet = const_cast<Plasma::Applet *>(ai->applet());
        }
    }

    if (!applet) {
        applet = m_latteView->containment();
    }


    showMenu(applet, trigger, event->globalPosition().toPoint());
    event->accept();
}

Plasma::Applet *ContextMenuLayerQuickItem::editedWidget(int appletId) const
{
    if (appletId < 0 || !m_latteView || !m_latteView->blueprintEditing() || !m_latteView->containment()) {
        return nullptr;
    }
    const auto applets = m_latteView->containment()->applets();
    for (auto *applet : applets) {
        if (applet->id() == static_cast<uint>(appletId) && !applet->destroyed()) {
            return applet;
        }
    }
    return nullptr;
}

QString ContextMenuLayerQuickItem::widgetName(int appletId) const
{
    auto *applet = editedWidget(appletId);
    return applet ? applet->title() : QString();
}

QVariantList ContextMenuLayerQuickItem::widgetEditActions(int appletId)
{
    auto *applet = editedWidget(appletId);
    if (!applet) {
        return {};
    }

    QMenu menu;
    const auto actions = addAppletActions(&menu, applet, {});
    const QStringList order{QStringLiteral("configure"), QStringLiteral("colors"),
                            QStringLiteral("zoom"), QStringLiteral("remove")};
    QVariantList result;
    for (const QString &id : order) {
        if (auto *action = actions.value(id); action && action->isVisible() && action->isEnabled()) {
            result.append(QVariantMap{{QStringLiteral("actionId"), id},
                                      {QStringLiteral("label"), QString(action->text()).remove(QLatin1Char('&'))},
                                      {QStringLiteral("iconName"), action->icon().name()},
                                      {QStringLiteral("checkable"), action->isCheckable()},
                                      {QStringLiteral("checked"), action->isChecked()}});
        }
    }
    return result;
}

void ContextMenuLayerQuickItem::triggerWidgetEditAction(int appletId, const QString &actionId)
{
    auto *applet = editedWidget(appletId);
    if (!applet || m_contextMenu) {
        return;
    }

    QMenu menu;
    const auto actions = addAppletActions(&menu, applet, {});
    if (auto *action = actions.value(actionId); action && action->isVisible() && action->isEnabled()) {
        action->trigger();
    }
}

void ContextMenuLayerQuickItem::showMenu(Plasma::Applet *applet, const QString &trigger, const QPoint &position)
{
    QMenu *desktopMenu = new QMenu;

    //this is a workaround where Qt now creates the menu widget
    //in .exec before oxygen can polish it and set the following attribute
    desktopMenu->setAttribute(Qt::WA_TranslucentBackground);
    //end workaround

    if (desktopMenu->winId()) {
        desktopMenu->windowHandle()->setTransientParent(window());
    }

    desktopMenu->setAttribute(Qt::WA_DeleteOnClose);
    m_contextMenu = desktopMenu;
    Q_EMIT menuChanged();

    //end workaround
    //!end of plasma official code(workaround)


    Q_EMIT m_latteView->containment()->contextualActionsAboutToShow();

    if (applet && applet != m_latteView->containment()) {
        Q_EMIT applet->contextualActionsAboutToShow();
        addAppletActions(desktopMenu, applet, trigger);
    } else {
        addContainmentActions(desktopMenu, trigger);
    }

    //!plasma official code
    //this is a workaround where Qt will fail to realize a mouse has been released

    // this happens if a window which does not accept focus spawns a new window that takes focus and X grab
    // whilst the mouse is depressed
    // https://bugreports.qt.io/browse/QTBUG-59044
    // this causes the next click to go missing

    //by releasing manually we avoid that situation
    auto ungrabMouseHack = [this]() {
        if (window() && window()->mouseGrabberItem()) {
            window()->mouseGrabberItem()->ungrabMouse();
        }
    };

    //post 5.8.0 QQuickWindow code is sendEvent(item, mouseEvent); item->grabMouse()
    QTimer::singleShot(0, this, ungrabMouseHack);

    //this is a workaround where Qt now creates the menu widget
    //in .exec before oxygen can polish it and set the following attribute
    desktopMenu->setAttribute(Qt::WA_TranslucentBackground);
    //end workaround
    QPoint globalPos = position;
    desktopMenu->adjustSize();

    QRect popUpRect(globalPos.x(), globalPos.y(), desktopMenu->width(), desktopMenu->height());

    if (applet) {
        globalPos = popUpTopLeft(applet, popUpRect);
    } else {
        globalPos = popUpRelevantToGlobalPoint(QRect(0, 0, 0, 0), popUpRect);
    }


    if (desktopMenu->isEmpty()) {
        delete desktopMenu;
        return;
    }

    // Bug 344205 keep panel visible while menu is open
    m_lastContainmentStatus = m_latteView->containment()->status();
    m_latteView->containment()->setStatus(Plasma::Types::RequiresAttentionStatus);

    connect(desktopMenu, &QMenu::aboutToHide, this, &ContextMenuLayerQuickItem::onMenuAboutToHide);

    KAcceleratorManager::manage(desktopMenu);

    for (const auto actions = desktopMenu->actions(); auto action : actions) {
        if (action->menu()) {
            connect(action->menu(), &QMenu::aboutToShow, desktopMenu, [action, desktopMenu] {
                if (action->menu()->windowHandle()) {
                    // Need to add the transient parent otherwise Qt will create a new toplevel
                    action->menu()->windowHandle()->setTransientParent(desktopMenu->windowHandle());
                }
            });
        }
    }

    desktopMenu->popup(globalPos);
}

//! update the appletContainsPos method from Panel view
void ContextMenuLayerQuickItem::updateAppletContainsMethod()
{
    if (!m_latteView) {
        return;
    }

    for (const auto childItems = m_latteView->contentItem()->childItems(); QQuickItem *item : childItems) {
        if (auto *metaObject = item->metaObject()) {
            // not using QMetaObject::invokeMethod to avoid warnings when calling
            // this on applets that don't have it or other child items since this
            // is pretty much trial and error.
            // Also, "var" arguments are treated as QVariant in QMetaObject

            int methodIndex = metaObject->indexOfMethod("appletContainsPos(QVariant,QVariant)");

            if (methodIndex == -1) {
                continue;
            }

            m_appletContainsMethod = metaObject->method(methodIndex);
            m_appletContainsMethodItem = item;
        }
    }
}

QHash<QString, QAction *> ContextMenuLayerQuickItem::addAppletActions(QMenu *desktopMenu, Plasma::Applet *applet, const QString &trigger)
{
    if (!m_latteView || !m_latteView->containment()) {
        return {};
    }

    QHash<QString, QAction *> editActions;
    desktopMenu->addSection(applet->pluginMetaData().name());

    for (const auto contextualActions = applet->contextualActions(); QAction *action : contextualActions) {
        if (action) {
            desktopMenu->addAction(action);
        }
    }

    //! Per-applet toggle: use the icon theme's original colors instead of
    //! Latte's monochrome/symbolic colorization.
    //! Backed by LayoutManager::setOption("userBlocksColorizing"), which feeds
    //! userBlocksColorizingApplets and the QML userBlocksColorizing gate.
    if (m_latteView->extendedInterface()) {
        if (QPointer<QObject> layoutMgr = m_latteView->extendedInterface()->layoutManager()) {
            const int appletId = static_cast<int>(applet->id());
            const QList<int> disabledColoring = m_latteView->extendedInterface()->layoutManagerDispatcher()->userBlocksColorizingApplets();

            QAction *keepOriginalColorsAction = desktopMenu->addAction(i18nc("@action:inmenu use the icon theme's original colors instead of Latte's colorization", "Use Icon Theme Colors"));
            editActions.insert(QStringLiteral("colors"), keepOriginalColorsAction);
            keepOriginalColorsAction->setIcon(QIcon::fromTheme(QStringLiteral("preferences-desktop-theme")));
            keepOriginalColorsAction->setCheckable(true);
            keepOriginalColorsAction->setChecked(disabledColoring.contains(appletId));

            connect(keepOriginalColorsAction, &QAction::triggered, this, [layoutMgr, appletId](bool checked) {
                Latte::ViewPart::LayoutManagerApiDispatcher dispatcher;
                dispatcher.setObject(layoutMgr.data());
                dispatcher.setOption(appletId, QStringLiteral("userBlocksColorizing"), checked);
            });

            if (m_latteView->containment()->isUserConfiguring() && applet->containment() == m_latteView->containment()) {
                const auto *dispatcher = m_latteView->extendedInterface()->layoutManagerDispatcher();
                QAction *lockZoomAction = desktopMenu->addAction(i18nc("@action:inmenu keep this widget at its base size on hover", "Lock Widget Zoom"));
                editActions.insert(QStringLiteral("zoom"), lockZoomAction);
                lockZoomAction->setIcon(QIcon::fromTheme(QStringLiteral("object-locked")));
                lockZoomAction->setCheckable(true);
                lockZoomAction->setChecked(dispatcher->lockedZoomApplets().contains(appletId));

                // A menu can outlive edit mode or a move to another view.
                // Only update the same containment's live widget and manager.
                connect(lockZoomAction, &QAction::triggered, this, [this, layoutMgr, widget = QPointer<Plasma::Applet>(applet), appletId](bool checked) {
                    if (!widget || !m_latteView || !m_latteView->containment() || widget->containment() != m_latteView->containment() || !m_latteView->containment()->isUserConfiguring() ||
                        !m_latteView->extendedInterface() || m_latteView->extendedInterface()->layoutManager() != layoutMgr) {
                        return;
                    }

                    m_latteView->extendedInterface()->layoutManagerDispatcher()->setOption(appletId, QStringLiteral("lockZoom"), checked);
                });
            }
        }
    }

    if (!applet->failedToLaunch()) {
        QAction *configureApplet = applet->internalAction(QStringLiteral("configure"));

        if (configureApplet && configureApplet->isEnabled()) {
            editActions.insert(QStringLiteral("configure"), configureApplet);
            desktopMenu->addAction(configureApplet);
        }

        QAction *runAssociatedApplication = applet->internalAction(QStringLiteral("run associated application"));

        if (runAssociatedApplication && runAssociatedApplication->isEnabled()) {
            desktopMenu->addAction(runAssociatedApplication);
        }

        QAction *appletAlternatives = applet->internalAction(QStringLiteral("alternatives"));

        if (appletAlternatives && appletAlternatives->isEnabled() && m_latteView->containment()->isUserConfiguring()) {
            desktopMenu->addAction(appletAlternatives);
        }
    }

    QAction *containmentAction = desktopMenu->menuAction();
    containmentAction->setText(i18nc("%1 is the name of the containment", "%1 Options", m_latteView->containment()->title()));

    if (!trigger.isEmpty() && desktopMenu->actions().count() > 1) { /*take into account the Applet Name Section*/
        addContainmentActions(containmentAction->menu(), trigger);
    }

    if (!containmentAction->menu()->isEmpty()) {
        int enabled = 0;
        //count number of real actions
        QListIterator<QAction *> actionsIt(containmentAction->menu()->actions());

        while (enabled < 3 && actionsIt.hasNext()) {
            QAction *action = actionsIt.next();

            if (action->isVisible() && !action->isSeparator()) {
                ++enabled;
            }
        }

        desktopMenu->addSeparator();

        if (enabled) {
            for (const auto actions = containmentAction->menu()->actions(); QAction *action : actions) {
                if (action && action->isVisible()) {
                    desktopMenu->addAction(action);
                }
            }
        }
    }

    // Show "Remove" on all applet context menus — a dock should always let
    // the user remove widgets without entering edit mode.
    {
        QAction *closeApplet = applet->internalAction(QStringLiteral("remove"));

        if (closeApplet && closeApplet->isEnabled()) {
            // Hide the applet container immediately so dock space is
            // reclaimed, but do NOT destroy it — the user may undo via
            // the Plasma notification.  Final cleanup happens when the
            // applet is actually destroyed later.
            QPointer<QObject> layoutMgr = m_latteView->extendedInterface()->layoutManager();
            connect(closeApplet, &QAction::triggered, desktopMenu, [applet, layoutMgr]() mutable {
                //! Every follow-up below only drives the layout manager, so
                //! it is their context: they end with it instead of outliving it.
                if (!layoutMgr) {
                    return;
                }

                Latte::ViewPart::LayoutManagerApiDispatcher dispatcher;
                dispatcher.setObject(layoutMgr.data());
                dispatcher.hideAppletItem(applet);
                // Both connections clean each other up via the shared pointers.
                auto undoConn = std::make_shared<QMetaObject::Connection>();
                auto destroyConn = std::make_shared<QMetaObject::Connection>();

                // Undo: Plasma emits destroyedChanged(false) when the user
                // clicks the Undo notification.
                *undoConn = QObject::connect(applet, &Plasma::Applet::destroyedChanged, layoutMgr.data(),
                                             [applet, layoutMgr, undoConn, destroyConn](bool destroyed)
                {
                    if (!destroyed && layoutMgr) {
                        Latte::ViewPart::LayoutManagerApiDispatcher dispatcher;
                        dispatcher.setObject(layoutMgr.data());
                        dispatcher.showAppletItem(applet);
                    }

                    QObject::disconnect(*undoConn);
                    QObject::disconnect(*destroyConn);
                });

                // Final destruction: notification dismissed or timed out.
                *destroyConn = QObject::connect(applet, &QObject::destroyed, layoutMgr.data(),
                                                [applet, layoutMgr, undoConn, destroyConn]()
                {
                    if (layoutMgr) {
                        Latte::ViewPart::LayoutManagerApiDispatcher dispatcher;
                        dispatcher.setObject(layoutMgr.data());
                        dispatcher.removeAppletItem(applet);
                    }

                    QObject::disconnect(*undoConn);
                    QObject::disconnect(*destroyConn);
                });
            });

            if (!desktopMenu->isEmpty()) {
                desktopMenu->addSeparator();
            }

            editActions.insert(QStringLiteral("remove"), closeApplet);
            desktopMenu->addAction(closeApplet);
        }
    }
    return editActions;
}

void ContextMenuLayerQuickItem::addContainmentActions(QMenu *desktopMenu, const QString &trigger)
{
    if (!m_latteView || !m_latteView->containment()) {
        return;
    }

    if (m_latteView->containment()->corona()->immutability() != Plasma::Types::Mutable &&
        !KAuthorized::authorizeAction(QStringLiteral("plasma/containment_actions"))) {
        return;
    }

    Plasma::ContainmentActions *plugin = m_latteView->containment()->containmentActions().value(trigger);

    if (!plugin) {
        return;
    }

    if (plugin->containment() != m_latteView->containment()) {
        plugin->setContainment(m_latteView->containment());
        // now configure it
        KConfigGroup cfg(m_latteView->containment()->corona()->config(), QStringLiteral("ActionPlugins"));
        cfg = KConfigGroup(&cfg, QString::number(m_latteView->containment()->containmentType()));
        KConfigGroup pluginConfig = KConfigGroup(&cfg, trigger);
        plugin->restore(pluginConfig);
    }

    QList<QAction *> actions = plugin->contextualActions();

    /*   for (const QAction *act : actions) {
        if (act->menu()) {
            //this is a workaround where Qt now creates the menu widget
            //in .exec before oxygen can polish it and set the following attribute
            act->menu()->setAttribute(Qt::WA_TranslucentBackground);
            //end workaround

            if (act->menu()->winId()) {
                act->menu()->windowHandle()->setTransientParent(m_latteView);
            }
        }
    }*/

    desktopMenu->addActions(actions);
}

Plasma::Containment *ContextMenuLayerQuickItem::containmentById(uint id)
{
    if (!m_latteView) {
        return nullptr;
    }

    for (const auto containments = m_latteView->corona()->containments(); const auto containment : containments) {
        if (id == containment->id()) {
            return containment;
        }
    }

    return nullptr;
}

}
