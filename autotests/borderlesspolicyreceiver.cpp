/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong <ruizhi.zhong88@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QFile>
#include <QTimer>

class BorderlessPolicyReceiver
  : public QObject
  , protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.LatteDock")

public Q_SLOTS:
    bool borderlessMaximizedEnabled()
    {
        const QString policy = QCoreApplication::arguments().at(1);
        const bool enabled = QFile::exists(policy);
        if (calledFromDBus() && QFile::exists(policy + QStringLiteral(".delay"))) {
            setDelayedReply(true);
            const auto reply = message().createReply(enabled);
            const auto bus = connection();
            QTimer::singleShot(2200, this, [bus, reply]() { bus.send(reply); });
            QFile marker(policy + QStringLiteral(".pending"));
            if (!marker.open(QIODevice::WriteOnly)) {
                qFatal("Could not write delayed-reply marker");
            }
        }
        return enabled;
    }
};

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    if (argc != 2) {
        return 1;
    }

    BorderlessPolicyReceiver receiver;
    auto connection = QDBusConnection::sessionBus();
    if (!connection.registerService(QStringLiteral("org.kde.lattedock"))
        || !connection.registerObject(QStringLiteral("/Latte"), &receiver, QDBusConnection::ExportAllSlots)) {
        return 2;
    }

    return QCoreApplication::exec();
}

#include "borderlesspolicyreceiver.moc"
