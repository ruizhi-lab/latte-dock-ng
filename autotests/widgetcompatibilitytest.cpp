/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong <ruizhi.zhong88@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "layouts/widgetcompatibility.h"

#include <QTest>

#include <algorithm>

class WidgetCompatibilityTest : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void unityReportsOnlyUnavailableUserPlacedWidgets();
    void replacementsRequireAnAvailableTarget();
};

void
WidgetCompatibilityTest::unityReportsOnlyUnavailableUserPlacedWidgets()
{
    const QSet<QString> available{
        QStringLiteral("org.kde.latte.plasmoid"),           QStringLiteral("org.kde.plasma.analogclock"),  QStringLiteral("org.kde.plasma.systemtray"), QStringLiteral("org.kde.plasma.digitalclock"),
        QStringLiteral("org.kde.plasma.kickoff"),           QStringLiteral("org.kde.kdeconnect"),          QStringLiteral("org.kde.plasma.volume"),     QStringLiteral("org.kde.plasma.devicenotifier"),
        QStringLiteral("org.kde.plasma.notifications"),     QStringLiteral("org.kde.plasma.printmanager"), QStringLiteral("org.kde.plasma.clipboard"),  QStringLiteral("org.kde.plasma.battery"),
        QStringLiteral("org.kde.plasma.networkmanagement"), QStringLiteral("org.kde.plasma.bluetooth"),    QStringLiteral("org.kde.discovernotifier"),
    };
    const auto issues = Latte::Layouts::widgetCompatibilityIssues(QStringLiteral(LATTE_SOURCE_DIR "/autotests/fixtures/legacy-templates/Unity.layout.latte"), available);

    QCOMPARE(issues.size(), 3);
    QCOMPARE(issues[0].viewName, QStringLiteral("Containment 4"));
    QCOMPARE(issues[0].pluginId, QStringLiteral("org.kde.ktp-contactlist"));
    QVERIFY(issues[0].replacementId.isEmpty());
    QCOMPARE(issues[1].viewName, QStringLiteral("Containment 4"));
    QCOMPARE(issues[1].pluginId, QStringLiteral("org.kde.plasma.pkupdates"));
    QCOMPARE(issues[1].replacementId, QStringLiteral("org.kde.discovernotifier"));
    QCOMPARE(issues[2].viewName, QStringLiteral("Containment 4"));
    QCOMPARE(issues[2].pluginId, QStringLiteral("org.kde.plasma.userswitcher"));
}

void
WidgetCompatibilityTest::replacementsRequireAnAvailableTarget()
{
    const auto issues = Latte::Layouts::widgetCompatibilityIssues(QStringLiteral(LATTE_SOURCE_DIR "/autotests/fixtures/legacy-templates/Unity.layout.latte"), {});

    for (const auto &issue : issues) {
        QVERIFY(issue.replacementId.isEmpty());
    }

    QVERIFY(std::none_of(issues.cbegin(), issues.cend(), [](const auto &issue) { return issue.pluginId == QLatin1String("org.kde.plasma.mediacontroller"); }));
}

QTEST_GUILESS_MAIN(WidgetCompatibilityTest)
#include "widgetcompatibilitytest.moc"
