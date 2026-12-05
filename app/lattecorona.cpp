/*
    SPDX-FileCopyrightText: 2016 Smith AR <audoban@openmaibox.org>
    SPDX-FileCopyrightText: 2016 Michail Vourlakos <mvourlakos@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <latte_debug.h>
#include <kconfigsync.h>
#include "lattecorona.h"

// local
#include <coretypes.h>
#include "alternativeshelper.h"
#include "apptypes.h"
#include "lattedockadaptor.h"
#include "screenpool.h"
#include "data/generictable.h"
#include "data/layouticondata.h"
#include "indicator/factory.h"
#include "layout/abstractlayout.h"
#include "layout/containmentscreenresolver.h"
#include "layout/centrallayout.h"
#include "layout/genericlayout.h"
#include "layouts/appletids.h"
#include "layouts/importer.h"
#include "layouts/manager.h"
#include "layouts/synchronizer.h"
#include "shortcuts/globalshortcuts.h"
#include "package/lattepackage.h"
#include "plasma/extended/backgroundcache.h"
#include "plasma/extended/screengeometries.h"
#include "plasma/extended/screenpool.h"
#include "plasma/extended/theme.h"
#include "pluginids.h"
#include "session/shutdownmonitor.h"
#include "session/teardown.h"
#include "settings/universalsettings.h"
#include "templates/templatesmanager.h"
#include "view/originalview.h"
#include "view/view.h"
#include "view/settings/viewsettingsfactory.h"
#include "view/windowstracker/windowstracker.h"
#include "view/windowstracker/allscreenstracker.h"
#include "view/windowstracker/currentscreentracker.h"
#include "wm/abstractwindowinterface.h"
#include "wm/schemecolors.h"
#include "wm/waylandinterface.h"
#include "wm/tracker/lastactivewindow.h"
#include "wm/tracker/schemes.h"
#include "wm/tracker/windowstracker.h"

// Qt
#include <QAction>
#include <QApplication>
#include <QCursor>
#include <QScreen>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QMetaMethod>
#include <QProcess>
#include <QQuickItem>
#include <QQmlContext>
#include <QUrl>

// Plasma
#include <Plasma/Applet>
#include <Plasma/Plasma>
#include <Plasma/Corona>
#include <Plasma/Containment>
#include <PlasmaQuick/AppletQuickItem>
#include <PlasmaQuick/ConfigView>

// KDE
#include <KActionCollection>
#include <KPluginMetaData>
#include <KGlobalAccel>
#include <KLocalizedString>
#include <KPackage/Package>
#include <KPackage/PackageLoader>
#include <KAboutData>
#include <KActivities/Consumer>
#include <KDeclarative/QmlObjectSharedEngine>
#include <KWayland/Client/connection_thread.h>
#include <KWayland/Client/registry.h>
#include <KWayland/Client/plasmashell.h>
#include <KWayland/Client/plasmawindowmanagement.h>

namespace {

bool viewGeometryBelongsToScreen(const Latte::View *view, const QScreen *screen)
{
    if (!view || !view->positioner() || view->positioner()->screenToFollow() != screen) {
        return false;
    }

    // Wayland can update the window's output before its coordinates settle.
    // A stale right or bottom edge from the previous output can invert the
    // destination work area, so only use geometry placed on the chosen output.
    const QRect geometry = view->geometry();
    return !geometry.isEmpty() && screen->geometry().contains(geometry.center());
}

//! libplasma 6.8 hosts the system tray items in a containment nested inside
//! the tray applet instead of in a separate corona containment.
void appendLoadedAppletIds(const Plasma::Containment *containment, QStringList &ids)
{
    for (const auto applets = containment->applets(); const auto applet : applets) {
        ids << QString::number(applet->id());

        if (const auto nested = qobject_cast<const Plasma::Containment *>(applet)) {
            appendLoadedAppletIds(nested, ids);
        }
    }
}

QUrl launcherUrlFromString(const QString &launcherUrl)
{
    const QString trimmed = launcherUrl.trimmed();

    if (trimmed.isEmpty()) {
        return QUrl();
    }

    QUrl parsed(trimmed);

    if (parsed.scheme() == QLatin1String("applications")
        || parsed.scheme() == QLatin1String("file")) {
        return parsed;
    }

    const QFileInfo localFile(trimmed);

    if (localFile.isAbsolute()) {
        return QUrl::fromLocalFile(trimmed);
    }

    return parsed;
}

bool quickItemHasLauncherMethod(QQuickItem *item, const QByteArray &methodName)
{
    if (!item || !item->metaObject()) {
        return false;
    }

    const QMetaObject *metaObject = item->metaObject();

    for (int i = 0; i < metaObject->methodCount(); ++i) {
        const QMetaMethod method = metaObject->method(i);

        if (method.name() == methodName && method.parameterCount() == 1) {
            return true;
        }
    }

    return false;
}

QQuickItem *launcherApiItemForApplet(Plasma::Applet *applet, const QByteArray &methodName)
{
    if (!applet) {
        return nullptr;
    }

    PlasmaQuick::AppletQuickItem *appletInterface = PlasmaQuick::AppletQuickItem::itemForApplet(applet);

    if (!appletInterface) {
        appletInterface = applet->property("_plasma_graphicObject").value<PlasmaQuick::AppletQuickItem *>();
    }

    if (!appletInterface) {
        return nullptr;
    }

    QList<QQuickItem *> queue{appletInterface};

    if (QQuickItem *compactItem = appletInterface->compactRepresentationItem()) {
        queue << compactItem;
    }

    if (QQuickItem *fullItem = appletInterface->fullRepresentationItem()) {
        queue << fullItem;
    }

    while (!queue.isEmpty()) {
        QQuickItem *item = queue.takeFirst();

        if (quickItemHasLauncherMethod(item, methodName)) {
            return item;
        }

        queue << item->childItems();
    }

    return nullptr;
}

Plasma::Applet *latteTasksAppletForView(Latte::View *view)
{
    if (!view || !view->containment()) {
        return nullptr;
    }

    const auto applets = view->containment()->applets();

    for (auto *applet : applets) {
        if (applet && applet->pluginMetaData().pluginId() == QLatin1String(Latte::PluginId::kPlasmoid)) {
            return applet;
        }
    }

    return nullptr;
}

bool viewMatchesTargetScreen(Latte::View *view, QScreen *targetScreen, const QString &screenName)
{
    if (!view || !view->screen()) {
        return false;
    }

    if (!screenName.isEmpty()) {
        return view->screen()->name() == screenName;
    }

    return targetScreen && (view->screen() == targetScreen || view->screen()->name() == targetScreen->name());
}

QScreen *launcherTargetScreen(const QString &screenName)
{
    if (!screenName.isEmpty()) {
        const auto screens = qGuiApp->screens();

        for (auto *screen : screens) {
            if (screen && screen->name() == screenName) {
                return screen;
            }
        }
    }

    if (QScreen *screen = qGuiApp->screenAt(QCursor::pos())) {
        return screen;
    }

    return qGuiApp->primaryScreen();
}

bool invokeLauncherMethod(QObject *item, const QByteArray &methodName, const QUrl &url, bool *returnValue)
{
    if (!item || !item->metaObject()) {
        return false;
    }

    const QMetaObject *metaObject = item->metaObject();
    const QVariant variantUrl = QVariant::fromValue(url);

    for (int i = 0; i < metaObject->methodCount(); ++i) {
        const QMetaMethod method = metaObject->method(i);

        if (method.name() != methodName || method.parameterCount() != 1) {
            continue;
        }

        const bool qurlParameter = method.parameterMetaType(0).id() == QMetaType::QUrl;

        if (returnValue) {
            bool boolResult{false};

            if (method.returnMetaType().id() == QMetaType::Bool) {
                const bool invoked = qurlParameter
                                     ? method.invoke(item, Q_RETURN_ARG(bool, boolResult), Q_ARG(QUrl, url))
                                     : method.invoke(item, Q_RETURN_ARG(bool, boolResult), Q_ARG(QVariant, variantUrl));

                if (invoked) {
                    *returnValue = boolResult;
                    return true;
                }
            }

            QVariant variantResult;
            const bool invoked = qurlParameter
                                 ? method.invoke(item, Q_RETURN_ARG(QVariant, variantResult), Q_ARG(QUrl, url))
                                 : method.invoke(item, Q_RETURN_ARG(QVariant, variantResult), Q_ARG(QVariant, variantUrl));

            if (invoked) {
                *returnValue = variantResult.toBool();
                return true;
            }
        } else {
            const bool invoked = qurlParameter
                                 ? method.invoke(item, Q_ARG(QUrl, url))
                                 : method.invoke(item, Q_ARG(QVariant, variantUrl));

            if (invoked) {
                return true;
            }
        }
    }

    return false;
}

bool invokeLauncherOperation(Latte::Corona *corona, const QByteArray &methodName, const QString &launcherUrl, const QString &screenName, bool *returnValue)
{
    if (!corona || !corona->layoutsManager() || !corona->layoutsManager()->synchronizer()) {
        return false;
    }

    const QUrl url = launcherUrlFromString(launcherUrl);

    if (!url.isValid()) {
        return false;
    }

    const QList<Latte::View *> views = corona->layoutsManager()->synchronizer()->sortedCurrentViews();
    QScreen *targetScreen = launcherTargetScreen(screenName);
    QList<Latte::View *> targetViews;
    QList<Latte::View *> fallbackViews;

    for (auto *view : views) {
        if (!latteTasksAppletForView(view)) {
            continue;
        }

        if (viewMatchesTargetScreen(view, targetScreen, screenName)) {
            targetViews << view;
        } else {
            fallbackViews << view;
        }
    }

    auto tryViews = [&](const QList<Latte::View *> &candidates) {
        for (auto *view : candidates) {
            Plasma::Applet *applet = latteTasksAppletForView(view);
            QQuickItem *apiItem = launcherApiItemForApplet(applet, methodName);

            if (!apiItem) {
                continue;
            }

            if (returnValue) {
                bool result{false};

                if (invokeLauncherMethod(apiItem, methodName, url, &result)) {
                    *returnValue = result;
                    return true;
                }
            } else if (invokeLauncherMethod(apiItem, methodName, url, nullptr)) {
                return true;
            }
        }

        return false;
    };

    if (tryViews(targetViews)) {
        return true;
    }

    return tryViews(fallbackViews);
}

} // namespace

namespace Latte {

Corona::Corona(bool defaultLayoutOnStartup, QString layoutNameOnStartUp, QString addViewTemplateName, int userSetMemoryUsage, QObject *parent)
    : Plasma::Corona(parent),
      m_defaultLayoutOnStartup(defaultLayoutOnStartup),
      m_userSetMemoryUsage(userSetMemoryUsage),
      m_layoutNameOnStartUp(layoutNameOnStartUp),
      m_startupAddViewTemplateName(addViewTemplateName),
      m_activitiesConsumer(new KActivities::Consumer(this)),
      m_screenPool(new ScreenPool(KSharedConfig::openConfig(), this)),
      m_universalSettings(new UniversalSettings(KSharedConfig::openConfig(), this)),
      m_viewSettingsFactory(new ViewSettingsFactory(this)),
      m_globalShortcuts(new GlobalShortcuts(this)),
      m_indicatorFactory(new Indicator::Factory(this)),
      m_layoutsManager(new Layouts::Manager(this)),
      m_templatesManager(new Templates::Manager(this)),
      m_plasmaGeometries(new PlasmaExtended::ScreenGeometries(this)),
      m_plasmaScreenPool(new PlasmaExtended::ScreenPool(this)),
      m_themeExtended(new PlasmaExtended::Theme(KSharedConfig::openConfig(), this)),
      m_dialogShadows(new PanelShadows(this, QStringLiteral("dialogs/background")))
{
    connect(qApp, &QApplication::aboutToQuit, this, &Corona::onAboutToQuit);

    //! Wayland-only runtime
    m_wm = new WindowSystem::WaylandInterface(this);

    m_windowColorSchemeProviderTimer.setInterval(5000);
    connect(&m_windowColorSchemeProviderTimer, &QTimer::timeout, this, &Corona::checkWindowColorSchemeProvider);
    m_windowColorSchemeProviderTimer.start();
    QTimer::singleShot(0, this, &Corona::checkWindowColorSchemeProvider);
    QTimer::singleShot(0, this, &Corona::loadBorderlessMaximizedProvider);

    setupWaylandIntegration();

    KPackage::Package package(new Latte::Package(this));

    m_screenPool->load();

    if (!package.isValid()) {
        qWarning() << staticMetaObject.className()
                   << "the package" << package.metadata().rawData() << "is invalid!";
        return;
    } else {
        qCDebug(latteApp) << staticMetaObject.className()
                          << "the package" << package.metadata().rawData() << "is valid!";
    }

    setKPackage(package);
    //! universal settings / extendedtheme must be loaded after the package has been set
    m_universalSettings->load();
    m_themeExtended->load();

    qmlRegisterTypes();

    connect(m_activitiesConsumer, &KActivities::Consumer::serviceStatusChanged, this, &Corona::load);
    load();

    m_viewsScreenSyncTimer.setSingleShot(true);
    m_viewsScreenSyncTimer.setInterval(m_universalSettings->screenTrackerInterval());
    connect(&m_viewsScreenSyncTimer, &QTimer::timeout, this, &Corona::syncLatteViewsToScreens);
    connect(m_universalSettings, &UniversalSettings::screenTrackerIntervalChanged, this, [this]() {
        m_viewsScreenSyncTimer.setInterval(m_universalSettings->screenTrackerInterval());
    });

    //! Dbus adaptor initialization
    new LatteDockAdaptor(this);
    QDBusConnection dbus = QDBusConnection::sessionBus();
    dbus.registerObject(QStringLiteral("/Latte"), this);
}

Corona::~Corona()
{
    // Tear down containments first — same pattern as Plasma's
    // CoronaPrivate::~CoronaPrivate (takeAt before delete).
    if (m_layoutsManager) {
        m_layoutsManager->unload();
    }

    // Detach all children from Corona so Qt's deleteChildren() (which
    // runs in ~QObject) finds an empty list.  Qt deletes children in
    // registration order, but LayoutsManager needs dependencies that
    // were registered BEFORE it — they'd be deleted first and crash.
    const QObjectList kids = children();

    for (QObject *kid : kids) {
        kid->setParent(nullptr);
    }

    // Delete in dependency order using deleteLater() + immediate flush.
    // This ensures correct ordering (LayoutsManager before its deps)
    // while avoiding the double-free that occurs when manual delete is
    // mixed with DeferredDelete processing in main()'s post-exec loop.
    // Session::deleteNow() skips a service that a normal quit already
    // deleted (the view settings factory, see onAboutToQuit()).
    Session::deleteNow(m_layoutsManager);
    Session::deleteNow(m_templatesManager);
    Session::deleteNow(m_viewSettingsFactory);
    Session::deleteNow(m_indicatorFactory);
    Session::deleteNow(m_globalShortcuts);
    Session::deleteNow(m_dialogShadows);
    Session::deleteNow(m_wm);
    Session::deleteNow(m_plasmaGeometries);
    Session::deleteNow(m_themeExtended);
    Session::deleteNow(m_plasmaScreenPool);
    Session::deleteNow(m_screenPool);
    Session::deleteNow(m_universalSettings);

    disconnect(m_activitiesConsumer, &KActivities::Consumer::serviceStatusChanged, this, &Corona::load);
    delete m_activitiesConsumer;
    // Flush any deferred deletes posted by m_activitiesConsumer destructor.
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    qCDebug(latteApp) << "Latte Corona - deleted...";

    if (!m_importFullConfigurationFile.isEmpty()) {
        const QString program = QString::fromLatin1(App::BINARYNAME);
        const QStringList arguments{QStringLiteral("--import-full"), m_importFullConfigurationFile};
        QProcess::startDetached(program, arguments);
    }
}

void Corona::onAboutToQuit()
{
    m_inQuit = true;
    m_windowColorSchemeProviderTimer.stop();
    for (const auto &scriptName : {QStringLiteral("lattewindowcolors"), QStringLiteral("latteborderless")}) {
        auto unloadProviderMessage = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"), QStringLiteral("org.kde.kwin.Scripting"), QStringLiteral("unloadScript"));
        unloadProviderMessage << scriptName;
        QDBusConnection::sessionBus().call(unloadProviderMessage, QDBus::NoBlock);
    }

    bool sessionEnding = (qEnvironmentVariableIntValue("LATTE_SESSION_ENDING") == 1)
                         || qApp->property("latte_session_ending").toBool();

    if (!sessionEnding) {
        //! Bounded query: during a session teardown ksmserver can stop
        //! answering, and the 25 s default D-Bus timeout kept the dock mapped
        //! long enough to block KWin's closeWaylandWindows step.
        sessionEnding = Session::isKsmServerShuttingDown(QDBusConnection::sessionBus());
    }

    if (sessionEnding) {
        m_viewsScreenSyncTimer.stop();

        // During system shutdown the Wayland compositor may disconnect at any
        // moment, and open application windows may generate a flood of close
        // events that the window tracker processes.  Proactively hide all
        // views to decouple window tracking before the compositor goes away.
        // This prevents the "unexpectedly stopped" notification from Plasma.
        if (m_layoutsManager && m_layoutsManager->synchronizer()) {
            m_layoutsManager->synchronizer()->hideAllViews();
        }

        qCDebug(latteApp) << "Latte Corona - fast shutdown path for session logout.";
        return;
    }

    //! BEGIN: Give the time to slide-out views when closing
    m_layoutsManager->synchronizer()->hideAllViews();
    //! This handler runs inside QCoreApplication::exit(), so exec() processes
    //! the deferred delete during its cleanup, before main() destroys the
    //! Corona. m_viewSettingsFactory is a QPointer for that reason; ~Corona()
    //! must not touch the freed factory again (the quit used to hang there).
    m_viewSettingsFactory->deleteLater();

    m_viewsScreenSyncTimer.stop();

    if (m_layoutsManager->memoryUsage() == MemoryUsage::SingleLayout) {
        cleanConfig();
    }

    if (m_layoutsManager->memoryUsage() == Latte::MemoryUsage::MultipleLayouts) {
        m_layoutsManager->importer()->setMultipleLayoutsStatus(Latte::MultipleLayouts::Paused);
    }

    qCDebug(latteApp) << "Latte Corona - unload: containments ...";
    m_layoutsManager->unload();
}

void Corona::load()
{
    if (m_activitiesStarting) {
        if (m_activitiesConsumer && (m_activitiesConsumer->serviceStatus() != KActivities::Consumer::Running)) {
            qInfo() << "KActivities service is not running, continuing startup with current Activities data.";
        }

        m_activitiesStarting = false;

        if (m_activitiesConsumer) {
            disconnect(m_activitiesConsumer, &KActivities::Consumer::serviceStatusChanged, this, &Corona::load);
        }

        m_templatesManager->init();
        m_layoutsManager->init();

        connect(this, &Corona::availableScreenRectChangedFrom, this, [this](Latte::View *) { m_availableCacheValid = false; Q_EMIT availableScreenRectChanged(-1); });

        connect(this, &Corona::availableScreenRegionChangedFrom, this, [this](Latte::View *) { m_availableCacheValid = false; Q_EMIT availableScreenRegionChanged(-1); });

        connect(m_screenPool, &ScreenPool::primaryScreenChanged, this, &Corona::onScreenCountChanged, Qt::UniqueConnection);

        QString loadLayoutName;

        if (m_userSetMemoryUsage != -1) {
            MemoryUsage::LayoutsMemory usage = static_cast<MemoryUsage::LayoutsMemory>(m_userSetMemoryUsage);
            m_universalSettings->setLayoutsMemoryUsage(usage);
        }

        if (!m_defaultLayoutOnStartup && m_layoutNameOnStartUp.isEmpty()) {
            if (m_universalSettings->layoutsMemoryUsage() == MemoryUsage::MultipleLayouts) {
                loadLayoutName = QString();
            } else {
                loadLayoutName = m_universalSettings->singleModeLayoutName();

                if (!m_layoutsManager->synchronizer()->layoutExists(loadLayoutName)) {
                    //! If chosen layout does not exist, force Default layout loading
                    QString defaultLayoutTemplateName = i18n(Templates::DEFAULTLAYOUTTEMPLATENAME);
                    loadLayoutName = defaultLayoutTemplateName;

                    if (!m_layoutsManager->synchronizer()->layoutExists(defaultLayoutTemplateName)) {
                        //! If Default layout does not exist at all, create it
                        QString path = m_templatesManager->newLayout(QString(), defaultLayoutTemplateName);
                        m_layoutsManager->setOnAllActivities(Layout::AbstractLayout::layoutName(path));
                    }
                }
            }
        } else if (m_defaultLayoutOnStartup) {
            //! force loading a NEW default layout even though a default layout may already exists
            QString newDefaultLayoutPath = m_templatesManager->newLayout(QString(), i18n(Templates::DEFAULTLAYOUTTEMPLATENAME));
            loadLayoutName = Layout::AbstractLayout::layoutName(newDefaultLayoutPath);
            m_universalSettings->setLayoutsMemoryUsage(MemoryUsage::SingleLayout);
        } else {
            loadLayoutName = m_layoutNameOnStartUp;
            m_universalSettings->setLayoutsMemoryUsage(MemoryUsage::SingleLayout);
        }

        m_layoutsManager->loadLayoutOnStartup(loadLayoutName);

        //! load screens signals such screenGeometryChanged in order to support
        //! plasmoid.screenGeometry properly
        for (const auto screens = qGuiApp->screens(); QScreen *screen : screens) {
            onScreenAdded(screen);
        }

        connect(m_layoutsManager->synchronizer(), &Layouts::Synchronizer::initializationFinished, this, [this]() {
            if (!m_startupAddViewTemplateName.isEmpty()) {
                //! user requested through cmd startup to add view from specific view template and we can add it after the startup
                //! sequence has loaded all required layouts properly
                addView(0, m_startupAddViewTemplateName);
                m_startupAddViewTemplateName = QString();
            }
        });

        m_inStartup = false;

        connect(qGuiApp, &QGuiApplication::screenAdded, this, &Corona::onScreenAdded, Qt::UniqueConnection);
        connect(qGuiApp, &QGuiApplication::screenRemoved, this, &Corona::onScreenRemoved, Qt::UniqueConnection);
    }
}

void Corona::unload()
{
    qCDebug(latteApp) << "unload: removing containments...";

    // Delete from the live list: Plasma removes destroyed containments
    // from its internal list through the QObject::destroyed connection,
    // so a cascade (a parent containment destroying its applet-owned
    // subcontainment) never leaves a stale pointer behind.  This form
    // doesn't crash, while qDeleteAll(containments()) does.  The
    // iteration cap is a backstop against pathological re-entrant
    // additions that keep the list non-empty.
    int guard = 0;

    while (!containments().isEmpty() && guard++ < 10000) {
        // constFirst() does not copy the list that Plasma shares. The
        // temporary keeps its buffer alive until the delete expression ends,
        // while Plasma's own list detaches when the containment unregisters.
        delete containments().constFirst();
    }
}

void Corona::setupWaylandIntegration()
{
    using namespace KWayland::Client;

    auto connection = ConnectionThread::fromApplication(this);

    if (!connection) {
        return;
    }

    Registry *registry{new Registry(this)};
    registry->create(connection);

    connect(registry, &Registry::plasmaShellAnnounced, this
    , [this, registry](quint32 name, quint32 version) {
        m_waylandCorona = registry->createPlasmaShell(name, version, this);
    });

    QObject::connect(registry, &KWayland::Client::Registry::plasmaWindowManagementAnnounced, this,
    [this, registry](quint32 name, quint32 version) {
        KWayland::Client::PlasmaWindowManagement *pwm = registry->createPlasmaWindowManagement(name, version, this);

        WindowSystem::WaylandInterface *wI = qobject_cast<WindowSystem::WaylandInterface *>(m_wm);

        if (wI) {
            wI->initWindowManagement(pwm);
        }
    });


    QObject::connect(registry, &KWayland::Client::Registry::plasmaVirtualDesktopManagementAnnounced, this,
    [this, registry](quint32 name, quint32 version) {
        KWayland::Client::PlasmaVirtualDesktopManagement *vdm = registry->createPlasmaVirtualDesktopManagement(name, version, this);

        WindowSystem::WaylandInterface *wI = qobject_cast<WindowSystem::WaylandInterface *>(m_wm);

        if (wI) {
            wI->initVirtualDesktopManagement(vdm);
        }
    });


    registry->setup();
    connection->roundtrip();
}

KWayland::Client::PlasmaShell *Corona::waylandCoronaInterface() const
{
    return m_waylandCorona;
}

void Corona::cleanConfig()
{
    auto containmentsEntries = config()->group(QStringLiteral("Containments"));
    bool changed = false;

    for (const auto containmentIds = containmentsEntries.groupList(); const auto &cId : containmentIds) {
        if (!containmentExists(cId.toUInt())) {
            //cleanup obsolete containments
            containmentsEntries.group(cId).deleteGroup();
            changed = true;
            qCDebug(latteApp) << "obsolete containment configuration deleted:" << cId;
        } else {
            //cleanup obsolete applets of running containments
            auto appletsEntries = containmentsEntries.group(cId).group(QStringLiteral("Applets"));

            for (const auto appletIds = appletsEntries.groupList(); const auto &appletId : appletIds) {
                if (!appletExists(cId.toUInt(), appletId.toUInt())) {
                    appletsEntries.group(appletId).deleteGroup();
                    changed = true;
                    qCDebug(latteApp) << "obsolete applet configuration deleted:" << appletId;
                }
            }
        }
    }

    if (changed) {
        Latte::syncConfig(*config());
        qCDebug(latteApp) << "configuration file cleaned...";
    }
}

bool Corona::containmentExists(uint id) const
{
    for (const auto containmentList = containments(); const auto containment : containmentList) {
        if (id == containment->id()) {
            return true;
        }
    }

    return false;
}

bool Corona::appletExists(uint containmentId, uint appletId) const
{
    Plasma::Containment *containment = nullptr;

    for (const auto containmentList = containments(); const auto cont : containmentList) {
        if (containmentId == cont->id()) {
            containment = cont;
            break;
        }
    }

    if (!containment) {
        return false;
    }

    for (const auto applets = containment->applets(); const auto applet : applets) {
        if (applet->id() == appletId) {
            return true;
        }
    }

    return false;
}

bool Corona::inQuit() const
{
    return m_inQuit;
}

KActivities::Consumer *Corona::activitiesConsumer() const
{
    return m_activitiesConsumer;
}

PanelShadows *Corona::dialogShadows() const
{
    return m_dialogShadows;
}

GlobalShortcuts *Corona::globalShortcuts() const
{
    return m_globalShortcuts;
}

ScreenPool *Corona::screenPool() const
{
    return m_screenPool;
}

UniversalSettings *Corona::universalSettings() const
{
    return m_universalSettings;
}

ViewSettingsFactory *Corona::viewSettingsFactory() const
{
    return m_viewSettingsFactory;
}

WindowSystem::AbstractWindowInterface *Corona::wm() const
{
    return m_wm;
}

Indicator::Factory *Corona::indicatorFactory() const
{
    return m_indicatorFactory;
}

Layouts::Manager *Corona::layoutsManager() const
{
    return m_layoutsManager;
}

Templates::Manager *Corona::templatesManager() const
{
    return m_templatesManager;
}

PlasmaExtended::ScreenPool *Corona::plasmaScreenPool() const
{
    return m_plasmaScreenPool;
}

PlasmaExtended::Theme *Corona::themeExtended() const
{
    return m_themeExtended;
}

#ifdef LATTE_PLASMA_STORED_CONTAINMENT_SCREEN
uint Corona::numScreens() const
#else
int Corona::numScreens() const
#endif
{
    return qGuiApp->screens().count();
}

QRect Corona::screenGeometry(PlasmaScreenId id) const
{
    const auto screens = qGuiApp->screens();
    const QScreen *screen{m_screenPool->primaryScreen()};

    QString screenName;

    if (m_screenPool->hasScreenId(id)) {
        screenName = m_screenPool->connector(id);
    }

    for (const auto scr : screens) {
        if (scr->name() == screenName) {
            screen = scr;
            break;
        }
    }

    return screen->geometry();
}

CentralLayout *Corona::centralLayout(QString name) const
{
    CentralLayout *result{nullptr};

    if (!name.isEmpty()) {
        result = m_layoutsManager->synchronizer()->centralLayout(name);
    }

    return result;
}

Layout::GenericLayout *Corona::layout(QString name) const
{
    Layout::GenericLayout *result{nullptr};

    if (!name.isEmpty()) {
        result = m_layoutsManager->synchronizer()->layout(name);
    }

    return result;
}

QRegion Corona::availableScreenRegion(PlasmaScreenId id) const
{
    //! ignore modes are added in order for notifications to be placed
    //! in better positioning and not overlap with sidebars or usually hidden views
    QList<Types::Visibility> ignoremodes({Latte::Types::AutoHide,
                                          Latte::Types::SidebarOnDemand,
                                          Latte::Types::SidebarAutoHide});


    return availableScreenRegionWithCriteria(id,
            QString(),
            ignoremodes);
}

QRegion Corona::availableScreenRegionWithCriteria(int id,
        QString activityid,
        QList<Types::Visibility> ignoreModes,
        QList<Plasma::Types::Location> ignoreEdges,
        bool ignoreExternalPanels,
        bool desktopUse) const
{
    //! Use cached value when available for simple/common queries.
    if (m_availableCacheValid && activityid.isEmpty() && !desktopUse
        && ignoreModes.isEmpty() && ignoreEdges.isEmpty()) {
        auto it = m_availableRegionCache.constFind(id);

        if (it != m_availableRegionCache.constEnd()) {
            return *it;
        }
    }

    const QScreen *screen = m_screenPool->screenForId(id);
    bool inCurrentActivity{activityid.isEmpty()};

    if (!screen) {
        return {};
    }

    QRegion available = ignoreExternalPanels ? screen->geometry() : screen->availableGeometry();

    QList<Latte::View *> views;

    if (inCurrentActivity) {
        views = m_layoutsManager->synchronizer()->viewsBasedOnActivityId(m_activitiesConsumer->currentActivity());
    } else {
        views = m_layoutsManager->synchronizer()->viewsBasedOnActivityId(activityid);
    }

    if (views.isEmpty()) {
        return available;
    }

    //! blacklist irrelevant visibility modes
    if (!ignoreModes.contains(Latte::Types::None)) {
        ignoreModes << Latte::Types::None;
    }

    if (!ignoreModes.contains(Latte::Types::NormalWindow)) {
        ignoreModes << Latte::Types::NormalWindow;
    }

    bool allEdges = ignoreEdges.isEmpty();

    for (const auto *view : std::as_const(views)) {
        bool inDesktopOffScreenStartup = desktopUse && view && view->positioner() && view->positioner()->isOffScreen();

        if (viewGeometryBelongsToScreen(view, screen) && view->containment() && !inDesktopOffScreenStartup
            && ((allEdges || !ignoreEdges.contains(view->location()))
                && (view->visibility() && !ignoreModes.contains(view->visibility()->mode())))) {
            int realThickness = view->normalThickness();

            int x = 0; int y = 0; int w = 0; int h = 0;

            switch (view->formFactor()) {
                case Plasma::Types::Horizontal: {
                    w = view->maxLength() * view->width();
                    int offsetW = view->offset() * view->width();

                    switch (view->alignment()) {
                        case Latte::Types::Left:
                            x = view->x() + offsetW;
                            break;

                        case Latte::Types::Center:
                        case Latte::Types::Justify:
                            x = (view->geometry().center().x() - w / 2) + 1 + offsetW;
                            break;

                        case Latte::Types::Right:
                            x = view->geometry().right() + 1 - w - offsetW;
                            break;

                        // Persisted alignment is an int; unknown or opposite-axis values keep the initialized zero
                        // coordinate.
                        default:
                            break;
                    }

                    break;
                }

                case Plasma::Types::Vertical: {
                    h = view->maxLength() * view->height();
                    int offsetH = view->offset() * view->height();

                    switch (view->alignment()) {
                        case Latte::Types::Top:
                            y = view->y() + offsetH;
                            break;

                        case Latte::Types::Center:
                        case Latte::Types::Justify:
                            y = (view->geometry().center().y() - h / 2) + 1 + offsetH;
                            break;

                        case Latte::Types::Bottom:
                            y = view->geometry().bottom() - h - offsetH;
                            break;

                        // Persisted alignment is an int; unknown or opposite-axis values keep the initialized zero
                        // coordinate.
                        default:
                            break;
                    }

                    break;
                }

                default:
                    continue;
            }

            // Usually availableScreenRect is used by the desktop,
            // but Latte don't have desktop, then here just
            // need calculate available space for top and bottom location,
            // because the left and right are those who dodge others views
            switch (view->location()) {
                case Plasma::Types::TopEdge:
                    y = view->y();
                    available -= QRect(x, y, w, realThickness);

                    break;

                case Plasma::Types::BottomEdge:
                    y = view->geometry().bottom() - realThickness + 1;
                    available -= QRect(x, y, w, realThickness);

                    break;

                case Plasma::Types::LeftEdge:
                    x = view->x();
                    available -= QRect(x, y, realThickness, h);

                    break;

                case Plasma::Types::RightEdge:
                    x = view->geometry().right() - realThickness + 1;
                    available -= QRect(x, y, realThickness, h);

                    break;

                default:
                    //! bypass clang warnings
                    break;
            }
        }
    }

    /*qCDebug(latteApp) << "::::: FREE AREAS :::::";

    for (int i = 0; i < available.rectCount(); ++i) {
        qCDebug(latteApp) << available.rects().at(i);
    }

    qCDebug(latteApp) << "::::: END OF FREE AREAS :::::";*/

    if (m_availableCacheValid && activityid.isEmpty() && !desktopUse && ignoreModes.isEmpty() && ignoreEdges.isEmpty()) {
        m_availableRegionCache[id] = available;
    }

    return available;
}

QRect Corona::availableScreenRect(PlasmaScreenId id) const
{
    //! ignore modes are added in order for notifications to be placed
    //! in better positioning and not overlap with sidebars or usually hidden views
    QList<Types::Visibility> ignoremodes({Latte::Types::AutoHide,
                                          Latte::Types::SidebarOnDemand,
                                          Latte::Types::SidebarAutoHide});

    return availableScreenRectWithCriteria(id,
                                           QString(),
                                           ignoremodes);
}

QRect Corona::availableScreenRectWithCriteria(int id,
        QString activityid,
        QList<Types::Visibility> ignoreModes,
        QList<Plasma::Types::Location> ignoreEdges,
        bool ignoreExternalPanels,
        bool desktopUse) const
{
    //! Use cached value when available and inputs are "simple"
    //! (current activity, default ignore modes). Most callers use this path.
    if (m_availableCacheValid && activityid.isEmpty() && !desktopUse) {
        auto it = m_availableRectCache.constFind(id);

        if (it != m_availableRectCache.constEnd()) {
            return *it;
        }
    }

    const QScreen *screen = m_screenPool->screenForId(id);
    bool inCurrentActivity{activityid.isEmpty()};

    if (!screen) {
        return {};
    }

    QRect available = ignoreExternalPanels ? screen->geometry() : screen->availableGeometry();

    QList<Latte::View *> views;

    if (inCurrentActivity) {
        views = m_layoutsManager->synchronizer()->viewsBasedOnActivityId(m_activitiesConsumer->currentActivity());
    } else {
        views = m_layoutsManager->synchronizer()->viewsBasedOnActivityId(activityid);
    }

    if (views.isEmpty()) {
        return available;
    }

    //! blacklist irrelevant visibility modes
    if (!ignoreModes.contains(Latte::Types::None)) {
        ignoreModes << Latte::Types::None;
    }

    if (!ignoreModes.contains(Latte::Types::NormalWindow)) {
        ignoreModes << Latte::Types::NormalWindow;
    }

    bool allEdges = ignoreEdges.isEmpty();

    for (const auto *view : std::as_const(views)) {
        bool inDesktopOffScreenStartup = desktopUse && view && view->positioner() && view->positioner()->isOffScreen();

        if (viewGeometryBelongsToScreen(view, screen) && view->containment() && !inDesktopOffScreenStartup
            && ((allEdges || !ignoreEdges.contains(view->location()))
                && (view->visibility() && !ignoreModes.contains(view->visibility()->mode())))) {

            int appliedThickness = view->normalThickness();

            // Usually availableScreenRect is used by the desktop,
            // but Latte don't have desktop, then here just
            // need calculate available space for top and bottom location,
            // because the left and right are those who dodge others docks
            switch (view->location()) {
                case Plasma::Types::TopEdge:
                    available.setTop(qMax(available.top(), view->y() + appliedThickness));
                    break;

                case Plasma::Types::BottomEdge:
                    available.setBottom(qMin(available.bottom(), view->y() + view->height() - appliedThickness));
                    break;

                case Plasma::Types::LeftEdge:
                    available.setLeft(qMax(available.left(), view->x() + appliedThickness));
                    break;

                case Plasma::Types::RightEdge:
                    available.setRight(qMin(available.right(), view->x() + view->width() - appliedThickness));
                    break;

                default:
                    //! bypass clang warnings
                    break;
            }
        }
    }

    if (m_availableCacheValid && activityid.isEmpty() && !desktopUse && ignoreModes.isEmpty() && ignoreEdges.isEmpty()) {
        m_availableRectCache[id] = available;
    }

    return available;
}

void Corona::onScreenAdded(QScreen *screen)
{
    Q_ASSERT(screen);

    int id = m_screenPool->id(screen->name());

    if (id == -1) {
        m_screenPool->insertScreenMapping(screen->name());
    }

    connect(screen, &QScreen::geometryChanged, this, &Corona::onScreenGeometryChanged);

    Q_EMIT availableScreenRectChanged(-1);
    Q_EMIT screenAdded(m_screenPool->id(screen->name()));

    onScreenCountChanged();
}

void Corona::onScreenRemoved(QScreen *screen)
{
    disconnect(screen, &QScreen::geometryChanged, this, &Corona::onScreenGeometryChanged);
    onScreenCountChanged();
}

void Corona::onScreenCountChanged()
{
    m_viewsScreenSyncTimer.start();
}

void Corona::onScreenGeometryChanged(const QRect &geometry)
{
    Q_UNUSED(geometry);

    QScreen *screen = qobject_cast<QScreen *>(sender());

    if (!screen) {
        return;
    }

    const int id = m_screenPool->id(screen->name());

    if (id >= 0) {
        m_availableCacheValid = false;
        Q_EMIT screenGeometryChanged(id);
        Q_EMIT availableScreenRegionChanged(-1);
        Q_EMIT availableScreenRectChanged(-1);
    }
}

//! the central functions that updates loading/unloading latteviews
//! concerning screen changed (for multi-screen setups mainly)
void Corona::syncLatteViewsToScreens()
{
    m_layoutsManager->synchronizer()->syncLatteViewsToScreens();
}

int Corona::primaryScreenId() const
{
    return m_screenPool->primaryScreenId();
}

void Corona::quitApplication()
{
    m_inQuit = true;

    //! this code must be called asynchronously because it is called
    //! also from qml (Settings window).
    QTimer::singleShot(300, this, [this]() {
        m_layoutsManager->hideLatteSettingsDialog();
        m_layoutsManager->synchronizer()->hideAllViews();
    });

    //! give the time for the views to hide themselves
    //! The application is the context: the quit is process-wide and must not be
    //! cancelled when the Corona is destroyed before the timer fires.
    QTimer::singleShot(800, qGuiApp, []() {
        qGuiApp->quit();
    });
}

void Corona::aboutApplication()
{
    if (aboutDialog) {
        aboutDialog->hide();
        aboutDialog->deleteLater();
    }

    aboutDialog = new KAboutApplicationDialog(KAboutData::applicationData());
    connect(aboutDialog.data(), &QDialog::finished, aboutDialog.data(), &QObject::deleteLater);
    m_wm->skipTaskBar(*aboutDialog);

    aboutDialog->show();
}

void Corona::loadDefaultLayout()
{
    //disabled
}

int Corona::screenForContainment(const Plasma::Containment *containment) const
{
    // The layout's pending/live view mapping is authoritative while available;
    // Plasma's persisted last screen is the fallback during startup or teardown.

    //case in which this containment is child of an applet, hello systray :)
    // The walk itself is a pure policy step in NestingContainmentResolver so it
    // can be tested without building a Corona; see the A4 records.
    if (Plasma::Applet *parentApplet = qobject_cast<Plasma::Applet *>(containment->parent())) {
        if (Plasma::Containment *cont = parentApplet->containment()) {
            auto parentContainment = [](Plasma::Containment *walker) -> Plasma::Containment * {
                if (Plasma::Applet *a = qobject_cast<Plasma::Applet *>(walker->parent())) {
                    return a->containment();
                }

                return nullptr;
            };

            //! A chain deeper than the guard is unresolvable rather than
            //! partially resolved; the previous inline walk answered -1 there.
            if (Layout::NestingContainmentResolver::exceedsDepth(cont, parentContainment)) {
                return -1;
            }

            Plasma::Containment *outermost = Layout::NestingContainmentResolver::outermost(cont, parentContainment);
            return outermost ? screenForContainment(outermost) : -1;
        } else {
            return -1;
        }
    }

    Plasma::Containment *c = const_cast<Plasma::Containment *>(containment);
    int scrId = m_layoutsManager->synchronizer()->screenForContainment(c);

    if (scrId >= 0) {
        return scrId;
    }

    return containmentLastScreen(containment);
}

#ifdef LATTE_PLASMA_STORED_CONTAINMENT_SCREEN
Plasma::Containment *Corona::createContainmentForImport(const QString &plugin)
{
    return createContainmentDelayed(plugin);
}
#endif

void Corona::syncContainmentScreen(Plasma::Containment *containment)
{
    if (!containment) {
        return;
    }

#ifdef LATTE_PLASMA_STORED_CONTAINMENT_SCREEN
    //! Containment::screen() is a stored value since libplasma 6.8; without
    //! this push it keeps the screen restored from config, so applets and
    //! availableScreenRect consumers use the wrong output after a move.
    const int screenId = screenForContainment(containment);

    if (screenId >= 0) {
        containment->setScreen(static_cast<uint>(screenId));
    }
#else
    containment->reactToScreenChange();
#endif
}

void Corona::showAlternativesForApplet(Plasma::Applet *applet)
{
    const QString alternativesQML = kPackage().filePath("appletalternativesui");

    if (alternativesQML.isEmpty()) {
        return;
    }

    Latte::View *latteView =  m_layoutsManager->synchronizer()->viewForContainment(applet->containment());

    KDeclarative::QmlObjectSharedEngine *qmlObj{nullptr};

    if (latteView) {
        latteView->setAlternativesIsShown(true);
        qmlObj = new KDeclarative::QmlObjectSharedEngine(latteView);
    } else {
        qmlObj = new KDeclarative::QmlObjectSharedEngine(this);
    }

    qmlObj->setInitializationDelayed(true);
    qmlObj->setSource(QUrl::fromLocalFile(alternativesQML));

    auto *helper = new Latte::AlternativesHelper(applet, qmlObj);
    qmlObj->rootContext()->setContextProperty(QStringLiteral("alternativesHelper"), helper);

    m_alternativesObjects << qmlObj;
    //! The list does not own the dialogs; the view or Corona does. A dialog
    //! deleted with its view must leave the list at once, or the applet removal
    //! and visibility handlers below dereference it later.
    connect(qmlObj, &QObject::destroyed, this, [this, qmlObj]() {
        m_alternativesObjects.removeAll(qmlObj);
    });
    qmlObj->completeInitialization();

    //! Alternative dialog signals
    //! The flag belongs to the view, which also owns qmlObj and with it the
    //! helper. With the view as context, Qt drops this connection before a
    //! removed view deletes its children, so the lambda never reaches a
    //! destroyed view; without a view there is no flag to reset. Bound to
    //! Corona, it ran on a destroyed view or dereferenced a null one.
    if (latteView) {
        connect(helper, &QObject::destroyed, latteView, [latteView]() {
            latteView->setAlternativesIsShown(false);
        });
    }

    QWindow *rootWindow = qobject_cast<QWindow *>(qmlObj->rootObject());

    if (rootWindow) {
        connect(rootWindow, &QWindow::visibleChanged,
                this, &Corona::alternativesVisibilityChanged);
    }

    connect(applet, &Plasma::Applet::destroyedChanged, this, [this, qmlObj](bool destroyed) {
        if (!destroyed) {
            return;
        }

        QMutableListIterator<KDeclarative::QmlObjectSharedEngine *> it(m_alternativesObjects);

        while (it.hasNext()) {
            KDeclarative::QmlObjectSharedEngine *obj = it.next();

            if (obj == qmlObj) {
                it.remove();
                obj->deleteLater();
            }
        }
    });
}

void Corona::alternativesVisibilityChanged(bool visible)
{
    if (visible) {
        return;
    }

    QObject *root = sender();

    QMutableListIterator<KDeclarative::QmlObjectSharedEngine *> it(m_alternativesObjects);

    while (it.hasNext()) {
        KDeclarative::QmlObjectSharedEngine *obj = it.next();

        if (obj->rootObject() == root) {
            it.remove();
            obj->deleteLater();
        }
    }
}

QStringList Corona::containmentsIds()
{
    QStringList ids;

    for (const auto containmentList = containments(); const auto containment : containmentList) {
        ids << QString::number(containment->id());
    }

    return ids;
}

QStringList Corona::appletsIds()
{
    QStringList ids;

    for (const auto containmentList = containments(); const auto containment : containmentList) {
        //! The config also lists applets that are not loaded, while a freshly
        //! added applet is only written there on the next config sync; an id
        //! is taken if either source has it.
        ids << Layouts::AppletIds::collect(containment->config().group(QStringLiteral("Applets")));
        appendLoadedAppletIds(containment, ids);
    }

    ids.removeDuplicates();
    return ids;
}

//! Activate launcher menu through dbus interface
void Corona::activateLauncherMenu()
{
    m_globalShortcuts->activateLauncherMenu();
}

bool Corona::hasLauncher(QString launcherUrl, QString screenName)
{
    bool result{false};
    invokeLauncherOperation(this, QByteArrayLiteral("hasLauncher"), launcherUrl, screenName, &result);
    return result;
}

bool Corona::addLauncher(QString launcherUrl, QString screenName)
{
    return invokeLauncherOperation(this, QByteArrayLiteral("addLauncher"), launcherUrl, screenName, nullptr);
}

bool Corona::removeLauncher(QString launcherUrl, QString screenName)
{
    return invokeLauncherOperation(this, QByteArrayLiteral("removeLauncher"), launcherUrl, screenName, nullptr);
}

void
Corona::windowColorScheme(QString windowIdAndScheme)
{
    const auto update = WindowSystem::parseWindowColorSchemeUpdate(windowIdAndScheme);
    if (!update) {
        qWarning() << "Invalid windowColorScheme payload:" << windowIdAndScheme;
        return;
    }

    qCDebug(latteWm) << "Window color scheme:" << update->windowId << update->scheme;
    m_wm->schemesTracker()->setColorSchemeForWindow(update->windowId, update->scheme);
}

void
Corona::checkWindowColorSchemeProvider()
{
    if (m_windowColorSchemeProviderCheckInFlight || m_inQuit) {
        return;
    }

    m_windowColorSchemeProviderCheckInFlight = true;
    auto message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"), QStringLiteral("org.kde.kwin.Scripting"), QStringLiteral("isScriptLoaded"));
    message << QStringLiteral("lattewindowcolors");
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 1000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        const QDBusPendingReply<bool> reply = *call;
        const bool loaded = !reply.isError() && reply.value();

        if (!m_windowColorSchemeProviderSynchronize) {
            finishWindowColorSchemeProvider(loaded);
            return;
        }

        if (!loaded) {
            loadWindowColorSchemeProvider();
            return;
        }

        auto unloadMessage = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"), QStringLiteral("org.kde.kwin.Scripting"), QStringLiteral("unloadScript"));
        unloadMessage << QStringLiteral("lattewindowcolors");
        auto *unloadWatcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(unloadMessage, 1000), this);
        connect(unloadWatcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *unloadCall) {
            unloadCall->deleteLater();
            loadWindowColorSchemeProvider();
        });
    });
}

void
Corona::loadWindowColorSchemeProvider()
{
    if (m_inQuit) {
        m_windowColorSchemeProviderCheckInFlight = false;
        return;
    }

    m_wm->schemesTracker()->clearColorSchemes();
    // Directory packages need separate KWin enablement. Loading the script file
    // keeps provider startup and the full-window resynchronization with Latte.
    const QString scriptPath = Layouts::Importer::standardPath(QString::fromLatin1(PluginId::kKWinLatteWindowColors) + QStringLiteral("/contents/code/main.js"));
    if (scriptPath.isEmpty()) {
        finishWindowColorSchemeProvider(false);
        return;
    }

    auto loadMessage = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"), QStringLiteral("org.kde.kwin.Scripting"), QStringLiteral("loadScript"));
    loadMessage << scriptPath << QStringLiteral("lattewindowcolors");
    auto *loadWatcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(loadMessage, 1000), this);
    connect(loadWatcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *loadCall) {
        loadCall->deleteLater();
        const QDBusPendingReply<int> loadReply = *loadCall;
        if (m_inQuit || loadReply.isError() || loadReply.value() < 0) {
            finishWindowColorSchemeProvider(false);
            return;
        }

        auto startMessage = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"), QStringLiteral("org.kde.kwin.Scripting"), QStringLiteral("start"));
        auto *startWatcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(startMessage, 1000), this);
        connect(startWatcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *startCall) {
            startCall->deleteLater();
            const QDBusPendingReply<> startReply = *startCall;
            if (startReply.isError()) {
                finishWindowColorSchemeProvider(false);
                return;
            }

            m_windowColorSchemeProviderSynchronize = false;
            m_windowColorSchemeProviderCheckInFlight = false;
            checkWindowColorSchemeProvider();
        });
    });
}

void
Corona::finishWindowColorSchemeProvider(bool present)
{
    m_windowColorSchemeProviderCheckInFlight = false;
    if (m_inQuit) {
        return;
    }

    if (!present) {
        m_wm->schemesTracker()->clearColorSchemes();
    }

    m_universalSettings->setColorsScriptIsPresent(present);
}

bool Corona::borderlessMaximizedEnabled()
{
    if (m_inQuit || !m_layoutsManager || !m_layoutsManager->synchronizer()) {
        return false;
    }

    return m_layoutsManager->synchronizer()->borderlessMaximizedEnabled();
}

void Corona::loadBorderlessMaximizedProvider()
{
    if (m_inQuit) {
        return;
    }

    auto message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"), QStringLiteral("org.kde.kwin.Scripting"), QStringLiteral("isScriptLoaded"));
    message << QStringLiteral("latteborderless");
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 1000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        const QDBusPendingReply<bool> reply = *call;
        if (!reply.isError() && reply.value()) {
            auto unloadMessage = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"), QStringLiteral("org.kde.kwin.Scripting"), QStringLiteral("unloadScript"));
            unloadMessage << QStringLiteral("latteborderless");
            QDBusConnection::sessionBus().call(unloadMessage, QDBus::NoBlock);
        }

        const QString scriptPath = Layouts::Importer::standardPath(QString::fromLatin1(PluginId::kKWinLatteBorderless) + QStringLiteral("/contents/code/main.qml"));
        if (scriptPath.isEmpty()) {
            qCWarning(latteWm) << "Borderless maximized provider is not installed";
            return;
        }

        auto loadMessage = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"), QStringLiteral("org.kde.kwin.Scripting"), QStringLiteral("loadDeclarativeScript"));
        loadMessage << scriptPath << QStringLiteral("latteborderless");
        auto *loadWatcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(loadMessage, 1000), this);
        connect(loadWatcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *loadCall) {
            loadCall->deleteLater();
            const QDBusPendingReply<int> loadReply = *loadCall;
            if (loadReply.isError()) {
                qCWarning(latteWm) << "Could not load borderless maximized provider:" << loadReply.error();
                return;
            }

            auto startMessage = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"), QStringLiteral("org.kde.kwin.Scripting"), QStringLiteral("start"));
            auto *startWatcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(startMessage, 1000), this);
            connect(startWatcher, &QDBusPendingCallWatcher::finished, this, [](QDBusPendingCallWatcher *startCall) {
                startCall->deleteLater();
                const QDBusPendingReply<> startReply = *startCall;
                if (startReply.isError()) {
                    qCWarning(latteWm) << "Could not start borderless maximized provider:" << startReply.error();
                }
            });
        });
    });
}

//! update badge for specific view item
void Corona::updateDockItemBadge(QString identifier, QString value)
{
    m_globalShortcuts->updateViewItemBadge(identifier, value);
}

void Corona::setAutostart(const bool &enabled)
{
    m_universalSettings->setAutostart(enabled);
}

void Corona::switchToLayout(QString layout)
{
    if ((layout.startsWith(QStringLiteral("file:/")) || layout.startsWith(QStringLiteral("/"))) && layout.endsWith(QStringLiteral(".layout.latte"))) {
        importLayoutFile(layout);
    } else {
        m_layoutsManager->switchToLayout(layout);
    }
}

void Corona::importLayoutFile(const QString &filepath, const QString &suggestedLayoutName)
{
    bool isFilepathValid = (filepath.startsWith(QStringLiteral("file:/")) || filepath.startsWith(QStringLiteral("/"))) && filepath.endsWith(QStringLiteral(".layout.latte"));

    if (!isFilepathValid) {
        qCDebug(latteApp) << i18n("The layout cannot be imported from file :: ") << filepath;
        return;
    }

    //! Import and load runtime a layout through dbus interface
    //! It can be used from external programs that want to update runtime
    //! the Latte shown layout
    QString layoutPath = filepath;

    //! cleanup layout path
    if (layoutPath.startsWith(QStringLiteral("file:///"))) {
        layoutPath = layoutPath.remove(QStringLiteral("file://"));
    } else if (layoutPath.startsWith(QStringLiteral("file://"))) {
        layoutPath = layoutPath.remove(QStringLiteral("file:/"));
    }

    //! check out layoutpath existence
    if (QFileInfo::exists(layoutPath)) {
        qCDebug(latteApp) << " Layout is going to be imported and loaded from file :: " << layoutPath << " with suggested name :: " << suggestedLayoutName;

        QString importedLayout = m_layoutsManager->importer()->importLayout(layoutPath, suggestedLayoutName);

        if (importedLayout.isEmpty()) {
            qCDebug(latteApp) << i18n("The layout cannot be imported from file :: ") << layoutPath;
        } else {
            m_layoutsManager->switchToLayout(importedLayout, MemoryUsage::SingleLayout);
        }
    } else {
        qCDebug(latteApp) << " Layout from missing file can not be imported and loaded :: " << layoutPath;
    }
}

void Corona::showSettingsWindow(int page)
{
    if (m_inStartup) {
        return;
    }

    Settings::Dialog::ConfigurationPage p = Settings::Dialog::LayoutPage;

    if (page >= Settings::Dialog::LayoutPage && page <= Settings::Dialog::PreferencesPage) {
        p = static_cast<Settings::Dialog::ConfigurationPage>(page);
    }

    m_layoutsManager->showLatteSettingsDialog(p);
}

QStringList Corona::contextMenuData(const uint &containmentId)
{
    QStringList data;
    Types::ViewType viewType{Types::DockView};
    auto view = m_layoutsManager->synchronizer()->viewForContainment(containmentId);

    if (view) {
        viewType = view->type();
    }

    data << QString::number(static_cast<int>(m_layoutsManager->memoryUsage())); // Memory Usage
    data << m_layoutsManager->centralLayoutsNames().join(QStringLiteral(";;")); // All Active layouts
    data << m_layoutsManager->synchronizer()->currentLayoutsNames().join(QStringLiteral(";;")); // All Current layouts
    data << m_universalSettings->contextMenuActionsAlwaysShown().join(QStringLiteral(";;"));

    QStringList layoutsmenu;

    for (const auto layoutNames = m_layoutsManager->synchronizer()->menuLayouts(); const auto &layoutName : layoutNames) {
        if (m_layoutsManager->synchronizer()->centralLayout(layoutName)
            || m_layoutsManager->memoryUsage() == Latte::MemoryUsage::SingleLayout) {
            QStringList layoutdata;
            Data::LayoutIcon layouticon = m_layoutsManager->iconForLayout(layoutName);
            layoutdata << layoutName;
            layoutdata << QString::number(layouticon.isBackgroundFile);
            layoutdata << layouticon.name;
            layoutsmenu << layoutdata.join(QStringLiteral("**"));
        }
    }

    data << layoutsmenu.join(QStringLiteral(";;"));
    data << (view ? view->layout()->name() : QString());   //Selected View layout*/

    QStringList viewtype;
    viewtype << QString::number(static_cast<int>(viewType)); //Selected View type

    if (view && view->isOriginal()) { /*View*/
        auto originalview = qobject_cast<Latte::OriginalView *>(view);
        viewtype << QStringLiteral("0");              //original view
        viewtype <<  QString::number(originalview->clonesCount());
    } else if (view && view->isCloned()) {
        viewtype << QStringLiteral("1");              //cloned view
        viewtype << QStringLiteral("0");              //has no clones
    } else {
        viewtype << QStringLiteral("0");              //original view
        viewtype << QStringLiteral("0");              //has no clones
    }

    data << viewtype.join(QStringLiteral(";;"));

    return data;
}

QStringList Corona::viewTemplatesData()
{
    QStringList data;

    Latte::Data::GenericTable<Data::Generic> viewtemplates = m_templatesManager->viewTemplates();

    for (int i = 0; i < viewtemplates.rowCount(); ++i) {
        data << viewtemplates[i].name;
        data << viewtemplates[i].id;
    }

    return data;
}

void Corona::addView(const uint &containmentId, const QString &templateId)
{
    if (containmentId <= 0) {
        auto currentlayouts = m_layoutsManager->currentLayouts();

        if (currentlayouts.count() > 0) {
            currentlayouts[0]->newView(templateId);
        }
    } else {
        auto view = m_layoutsManager->synchronizer()->viewForContainment(static_cast<int>(containmentId));

        if (view) {
            //! View::newView() takes a template file, but the D-Bus argument is a template name, as in
            //! GenericLayout::newView(). An absolute path to an existing file is still accepted; any other
            //! unknown value is logged, not read as a file name relative to the working directory.
            const QString templateFile = templatesManager()->viewTemplateFilePath(templateId);

            if (!templateFile.isEmpty()) {
                view->newView(templateFile);
            } else if (QFileInfo(templateId).isAbsolute() && QFileInfo::exists(templateId)) {
                view->newView(templateId);
            } else {
                qCWarning(latteApp) << "No dock is added: the dock template" << templateId << "is unknown. Known dock templates:" << templatesManager()->knownViewTemplateNames();
            }
        }
    }
}

void Corona::duplicateView(const uint &containmentId)
{
    auto view = m_layoutsManager->synchronizer()->viewForContainment(static_cast<int>(containmentId));

    if (view) {
        view->duplicateView();
    }
}

void Corona::exportViewTemplate(const uint &containmentId)
{
    auto view = m_layoutsManager->synchronizer()->viewForContainment(static_cast<int>(containmentId));

    if (view) {
        view->exportTemplate();
    }
}

void Corona::moveViewToLayout(const uint &containmentId, const QString &layoutName)
{
    auto view = m_layoutsManager->synchronizer()->viewForContainment(static_cast<int>(containmentId));

    if (view && !layoutName.isEmpty() && view->layout()->name() != layoutName) {
        Latte::Types::ScreensGroup screensgroup{Latte::Types::SingleScreenGroup};

        if (view->isOriginal()) {
            auto originalview = qobject_cast<Latte::OriginalView *>(view);
            screensgroup = originalview->screensGroup();
        }

        view->positioner()->setNextLocation(layoutName, screensgroup, QString(), Plasma::Types::Floating, Latte::Types::NoneAlignment);
    }
}

void Corona::removeView(const uint &containmentId)
{
    auto view = m_layoutsManager->synchronizer()->viewForContainment(static_cast<int>(containmentId));

    if (view) {
        view->removeView();
    }
}

void Corona::setBackgroundFromBroadcast(QString activity, QString screenName, QString filename)
{
    if (filename.startsWith(QStringLiteral("file://"))) {
        filename = filename.remove(0, 7);
    }

    PlasmaExtended::BackgroundCache::self()->setBackgroundFromBroadcast(activity, screenName, filename);
}

void Corona::setBroadcastedBackgroundsEnabled(QString activity, QString screenName, bool enabled)
{
    PlasmaExtended::BackgroundCache::self()->setBroadcastedBackgroundsEnabled(activity, screenName, enabled);
}

void Corona::toggleHiddenState(QString layoutName, QString viewName, QString screenName, int screenEdge)
{
    if (layoutName.isEmpty()) {
        for (const auto layouts = m_layoutsManager->currentLayouts(); auto layout : layouts) {
            layout->toggleHiddenState(viewName, screenName, (Plasma::Types::Location)screenEdge);
        }
    } else {
        Layout::GenericLayout *gLayout = layout(layoutName);

        if (gLayout) {
            gLayout->toggleHiddenState(viewName, screenName, (Plasma::Types::Location)screenEdge);
        }
    }
}

void Corona::importFullConfiguration(const QString &file)
{
    m_importFullConfigurationFile = file;
    quitApplication();
}

inline void Corona::qmlRegisterTypes() const
{
    qmlRegisterUncreatableMetaObject(Latte::Settings::staticMetaObject,
                                     App::PRIVATEQMLURI,                   // import statement
                                     0, 1,                                 // major and minor version of the import
                                     "Settings",                           // name in QML
                                     QStringLiteral("Error: only enums of latte app settings"));

    qmlRegisterAnonymousType<QScreen>(App::QMLURI, 1);
    qmlRegisterAnonymousType<Latte::View>(App::QMLURI, 1);
    qmlRegisterAnonymousType<Latte::ViewPart::WindowsTracker>(App::QMLURI, 1);
    qmlRegisterAnonymousType<Latte::ViewPart::TrackerPart::CurrentScreenTracker>(App::QMLURI, 1);
    qmlRegisterAnonymousType<Latte::ViewPart::TrackerPart::AllScreensTracker>(App::QMLURI, 1);
    qmlRegisterAnonymousType<Latte::WindowSystem::SchemeColors>(App::QMLURI, 1);
    qmlRegisterAnonymousType<Latte::WindowSystem::Tracker::LastActiveWindow>(App::QMLURI, 1);
    qmlRegisterAnonymousType<Latte::Types>(App::QMLURI, 1);

}

}
