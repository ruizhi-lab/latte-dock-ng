// SPDX-License-Identifier: GPL-2.0-or-later
#include "notificationbridge.h"
#include "../wm/plasmapaneltracker.h"
#include <latte_debug.h>

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDateTime>
#include <Plasma/Containment>
#include <Plasma/Corona>
#include <PlasmaQuick/AppletQuickItem>
#include <notificationmanager/notification.h>
#include <notificationmanager/server.h>
#include <notificationmanager/settings.h>

#include <algorithm>

namespace Latte {
namespace {
using NotificationManager::Notification;
using NotificationManager::Server;
using CloseReason = Server::CloseReason;

const QString &
service()
{
    static const QString name = QStringLiteral("org.freedesktop.Notifications");
    return name;
}

const QString &
shellService()
{
    static const QString name = QStringLiteral("org.kde.plasmashell");
    return name;
}

const QString &
notificationPath()
{
    static const QString path = QStringLiteral("/org/freedesktop/Notifications");
    return path;
}

const QString &
watcherPath()
{
    static const QString path = QStringLiteral("/NotificationWatcher");
    return path;
}

QDBusMessage
managerCall(const QString &owner, const QString &method)
{ return QDBusMessage::createMethodCall(owner, notificationPath(), QStringLiteral("org.kde.NotificationManager"), method); }
}

NotificationBridge::NotificationBridge(Plasma::Corona &corona, WindowSystem::PlasmaPanelTracker &panels)
  : QObject(&panels)
  , m_panels(panels)
{
    auto bus = QDBusConnection::sessionBus();
    m_exported = bus.registerObject(watcherPath(), this, QDBusConnection::ExportScriptableSlots);
    if (!m_exported) {
        qCWarning(latteApp) << "Could not export the Plasma notification watcher";
    }

    m_refreshTimer.setSingleShot(true);
    connect(&m_refreshTimer, &QTimer::timeout, this, &NotificationBridge::refresh);
    const auto refreshSoon = [this] { m_refreshTimer.start(); };
    auto *watcher = new QDBusServiceWatcher(service(), bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    watcher->addWatchedService(shellService());
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, refreshSoon);
    connect(&m_panels, &WindowSystem::PlasmaPanelTracker::panelPresenceChanged, this, [this] {
        if (m_panels.hasPanels().value_or(true)) {
            expirePopups();
        }
        m_refreshTimer.start();
    });
    connect(&corona, &Plasma::Corona::containmentAdded, this, &NotificationBridge::watchContainment);
    connect(&corona, &Plasma::Corona::startupCompleted, this, refreshSoon);
    connect(&Server::self(), &Server::validChanged, this, refreshSoon);
    const auto containments = corona.containments();
    for (auto *containment : containments) {
        watchContainment(containment);
    }
    bus.connect(bus.baseService(), notificationPath(), service(), QStringLiteral("ActionInvoked"), this, SLOT(localAction(uint,QString)));
    bus.connect(bus.baseService(), notificationPath(), service(), QStringLiteral("NotificationClosed"), this, SLOT(localClosed(uint,uint)));
    refreshSoon();
}

NotificationBridge::~NotificationBridge()
{
    if (m_exported) {
        if (!m_observedOwner.isEmpty()) {
            QDBusConnection::sessionBus().asyncCall(managerCall(m_observedOwner, QStringLiteral("UnRegisterWatcher")), 1000);
        }
        QDBusConnection::sessionBus().unregisterObject(watcherPath());
    }
}

void
NotificationBridge::watchContainment(Plasma::Containment *containment)
{
    if (m_containments.contains(containment)) {
        return;
    }
    m_containments.insert(containment);

    const auto refreshSoon = [this] { m_refreshTimer.start(); };
    connect(containment, &Plasma::Containment::appletAdded, this, &NotificationBridge::watchApplet);
    connect(containment, &Plasma::Containment::appletRemoved, this, refreshSoon);
    connect(containment, &Plasma::Containment::uiReadyChanged, this, refreshSoon);
    connect(containment, &QObject::destroyed, this, [this, containment] {
        m_containments.remove(containment);
        m_refreshTimer.start();
    });
    const auto applets = containment->applets();
    for (auto *applet : applets) {
        watchApplet(applet);
    }
    refreshSoon();
}

void
NotificationBridge::watchApplet(Plasma::Applet *applet)
{
    // Since Plasma 6.8 the system tray is itself a containment.
    if (auto *containment = qobject_cast<Plasma::Containment *>(applet)) {
        watchContainment(containment);
    }
    m_refreshTimer.start();
}

bool
NotificationBridge::hasNotificationApplet() const
{
    for (const auto *containment : m_containments) {
        const auto applets = containment->applets();
        for (auto *applet : applets) {
            if (!applet->destroyed() && applet->pluginMetaData().pluginId() == QLatin1String("org.kde.plasma.notifications") && PlasmaQuick::AppletQuickItem::hasItemForApplet(applet)) {
                return true;
            }
        }
    }
    return false;
}

void
NotificationBridge::refresh()
{
    const auto bus = QDBusConnection::sessionBus();
    auto *interface = bus.interface();
    if (!interface) {
        return;
    }

    const auto ownerReply = interface->serviceOwner(service());
    const QString owner = ownerReply.value();
    const bool hasApplet = hasNotificationApplet();
    const bool canPresent = hasApplet && !m_panels.hasPanels().value_or(true);
    if (!owner.isEmpty() && owner == bus.baseService() && !canPresent) {
        interface->unregisterService(service());
    } else if (canPresent && ownerReply.error().name() == QLatin1String("org.freedesktop.DBus.Error.NameHasNoOwner")) {
        Server::self().init();
    }

    // Only KDE's actual shell service may supply notification contents.
    const bool observePlasma = hasApplet && m_exported && !owner.isEmpty() && owner == interface->serviceOwner(shellService()).value();
    observe(observePlasma ? owner : QString());
}

void
NotificationBridge::observe(const QString &owner)
{
    if (owner == m_observedOwner) {
        return;
    }

    auto bus = QDBusConnection::sessionBus();
    if (!m_observedOwner.isEmpty()) {
        bus.asyncCall(managerCall(m_observedOwner, QStringLiteral("UnRegisterWatcher")), 1000);
        bus.disconnect(m_observedOwner, notificationPath(), service(), QStringLiteral("NotificationClosed"), this, SLOT(remoteClosed(uint,uint)));
    }
    expirePopups();
    m_entries.clear();
    m_panels.setMirroringNotifications(false);
    m_observedOwner = owner;
    if (owner.isEmpty()) {
        return;
    }

    bus.connect(owner, notificationPath(), service(), QStringLiteral("NotificationClosed"), this, SLOT(remoteClosed(uint,uint)));
    auto *request = new QDBusPendingCallWatcher(bus.asyncCall(managerCall(owner, QStringLiteral("RegisterWatcher")), 2000), this);
    connect(request, &QDBusPendingCallWatcher::finished, this, [this, owner](QDBusPendingCallWatcher *pending) {
        const QDBusPendingReply<> reply = *pending;
        pending->deleteLater();
        if (m_observedOwner != owner) {
            return;
        }
        if (reply.isError()) {
            qCWarning(latteApp) << "Could not subscribe to Plasma notifications:" << reply.error().message();
            return;
        }
        m_panels.setMirroringNotifications(true);
        qCDebug(latteApp) << "Watching Plasma notifications from" << owner;
    });
}

void
NotificationBridge::expirePopups()
{
    for (auto &entry : m_entries) {
        if (entry.popup) {
            entry.popup = false;
            Q_EMIT Server::self().notificationRemoved(entry.localId, CloseReason::Expired);
        }
    }
}

bool
NotificationBridge::acceptsNotification() const
{ return !m_observedOwner.isEmpty() && calledFromDBus() && message().service() == m_observedOwner; }

void
NotificationBridge::Notify(uint id,
                           const QString &appName,
                           uint replacesId,
                           const QString &icon,
                           const QString &summary,
                           const QString &body,
                           const QStringList &actions,
                           const QVariantMap &hints,
                           int timeout)
{
    const auto hasPanels = m_panels.hasPanels();
    if (!acceptsNotification() || !id || !hasPanels.has_value()) {
        return;
    }

    // The KDE observer has no reply-text method. Other native actions can be
    // sent to the shell, which still knows the original application and ID.
    QStringList availableActions;
    for (qsizetype index = 0; index + 1 < actions.size(); index += 2) {
        if (actions.at(index) != QLatin1String("inline-reply")) {
            availableActions << actions.at(index) << actions.at(index + 1);
        }
    }

    const Entry previous = m_entries.take(replacesId ? replacesId : id);
    Notification notification(previous.localId);
    notification.setApplicationName(appName);
    notification.setIcon(icon);
    notification.setSummary(summary);
    notification.setBody(body);
    notification.setActions(availableActions);
    notification.setHints(hints);
    notification.processHints(hints);
    if (!m_settings) {
        m_settings = new NotificationManager::Settings(this);
    }
    const bool inhibited = m_settings->notificationsInhibitedUntil() > QDateTime::currentDateTime();
    const bool criticalAllowed = notification.urgency() == NotificationManager::Notifications::CriticalUrgency && m_settings->criticalPopupsInDoNotDisturbMode();
    const bool popup = !*hasPanels && (!inhibited || criticalAllowed);
    // Expired entries are visible in the stock history and excluded from the
    // stock popup model, including critical and transient notifications.
    notification.setExpired(!popup);
    notification.setTimeout(popup ? timeout : 0);
    if (previous.popup && !popup) {
        Q_EMIT Server::self().notificationRemoved(previous.localId, CloseReason::Expired);
    }
    const uint localId = Server::self().add(notification);
    if (m_entries.size() >= 1000) {
        const auto oldest = std::min_element(m_entries.keyBegin(), m_entries.keyEnd());
        m_entries.remove(*oldest);
    }
    m_entries.insert(id, Entry{ localId, popup && (!previous.localId || previous.popup) });
    qCDebug(latteApp) << "Mirrored Plasma notification" << id << (popup ? "for popup" : "in history");
}

void
NotificationBridge::CloseNotification(uint id)
{
    if (acceptsNotification()) {
        remoteClosed(id, static_cast<uint>(CloseReason::Revoked));
    }
}

void
NotificationBridge::remoteClosed(uint id, uint reason)
{
    const Entry entry = m_entries.take(id);
    if (entry.popup) {
        Q_EMIT Server::self().notificationRemoved(entry.localId, static_cast<CloseReason>(reason));
    }
}

void
NotificationBridge::localAction(uint id, const QString &action)
{
    const auto entry = std::find_if(m_entries.cbegin(), m_entries.cend(), [id](const Entry &value) { return value.localId == id && value.popup; });
    if (entry != m_entries.cend()) {
        auto call = managerCall(m_observedOwner, QStringLiteral("InvokeAction"));
        call << entry.key() << action;
        QDBusConnection::sessionBus().asyncCall(call, 1000);
    }
}

void
NotificationBridge::localClosed(uint id, uint reason)
{
    const auto entry = std::find_if(m_entries.cbegin(), m_entries.cend(), [id](const Entry &value) { return value.localId == id && value.popup; });
    if (entry == m_entries.cend()) {
        return;
    }
    const uint remoteId = entry.key();
    m_entries.remove(remoteId);
    if (reason == static_cast<uint>(CloseReason::DismissedByUser)) {
        auto call = QDBusMessage::createMethodCall(m_observedOwner, notificationPath(), service(), QStringLiteral("CloseNotification"));
        call << remoteId;
        QDBusConnection::sessionBus().asyncCall(call, 1000);
    }
}
}
