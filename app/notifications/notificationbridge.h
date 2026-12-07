// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDBusContext>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QVariantMap>

namespace Plasma {
class Applet;
class Containment;
class Corona;
}

namespace NotificationManager {
class Settings;
}

namespace Latte {
namespace WindowSystem {
class PlasmaPanelTracker;
}

// Keeps the stock Notifications applet in the dock and in its system tray
// usable when plasmashell retains the session service after losing its panels.
class NotificationBridge
  : public QObject
  , protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.NotificationWatcher")
  public:
    NotificationBridge(Plasma::Corona &corona, WindowSystem::PlasmaPanelTracker &panels);
    ~NotificationBridge() override;

  public Q_SLOTS:
    Q_SCRIPTABLE void
    Notify(uint id, const QString &appName, uint replacesId, const QString &icon, const QString &summary, const QString &body, const QStringList &actions, const QVariantMap &hints, int timeout);
    Q_SCRIPTABLE void CloseNotification(uint id);

  private Q_SLOTS:
    void remoteClosed(uint id, uint reason);
    void localAction(uint id, const QString &action);
    void localClosed(uint id, uint reason);

  private:
    void watchContainment(Plasma::Containment *containment);
    void watchApplet(Plasma::Applet *applet);
    void refresh();
    void observe(const QString &owner);
    void expirePopups();
    bool acceptsNotification() const;
    bool hasNotificationApplet() const;

    struct Entry
    {
        uint localId;
        bool popup;
    };

    WindowSystem::PlasmaPanelTracker &m_panels;
    NotificationManager::Settings *m_settings{ nullptr };
    QTimer m_refreshTimer;
    QSet<Plasma::Containment *> m_containments;
    QHash<uint, Entry> m_entries;
    QString m_observedOwner;
    bool m_exported{ false };
};
}
