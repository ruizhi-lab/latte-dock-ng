/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong <ruizhi.zhong88@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <QCoreApplication>
#include <QDBusConnection>
#include <QFile>

class BorderlessPolicyReceiver : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.LatteDock")

public Q_SLOTS:
    bool borderlessMaximizedEnabled()
    {
        return QFile::exists(QCoreApplication::arguments().at(1));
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
