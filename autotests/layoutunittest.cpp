/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong <ruizhi.zhong88@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "abstractlayout.h"

#include <KConfigGroup>
#include <KSharedConfig>
#include <kconfigsync.h>

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class LayoutUnitTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void layoutNameStripsPathAndLatteSuffix();
    void combinedFreeEdgesPreservesFirstListOrder();
    void abstractLayoutUsesAssignedNameWhenProvided();
    void abstractLayoutLoadsSettingsFromFile();
    void abstractLayoutSettersPersistSettings();
    void abstractLayoutPersistsCustomSchemeFile();
};

void LayoutUnitTest::layoutNameStripsPathAndLatteSuffix()
{
    QCOMPARE(Latte::Layout::AbstractLayout::layoutName(QStringLiteral("/tmp/My Layout.layout.latte")),
             QStringLiteral("My Layout"));
    QCOMPARE(Latte::Layout::AbstractLayout::layoutName(QStringLiteral("Relative.layout.latte")),
             QStringLiteral("Relative"));
}

void LayoutUnitTest::combinedFreeEdgesPreservesFirstListOrder()
{
    const QList<Plasma::Types::Location> primary{
        Plasma::Types::BottomEdge,
        Plasma::Types::LeftEdge,
        Plasma::Types::TopEdge
    };

    const QList<Plasma::Types::Location> secondary{
        Plasma::Types::TopEdge,
        Plasma::Types::BottomEdge
    };

    const QList<Plasma::Types::Location> combined = Latte::Layout::AbstractLayout::combinedFreeEdges(primary, secondary);
    QCOMPARE(combined.count(), 2);
    QCOMPARE(combined[0], Plasma::Types::BottomEdge);
    QCOMPARE(combined[1], Plasma::Types::TopEdge);
}

void LayoutUnitTest::abstractLayoutUsesAssignedNameWhenProvided()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString layoutFile = dir.path() + QStringLiteral("/Imported File Name.layout.latte");
    QVERIFY(QFile(layoutFile).open(QIODevice::WriteOnly));

    Latte::Layout::AbstractLayout layout(nullptr, layoutFile, QStringLiteral("Stable Imported Layout"));
    QCOMPARE(layout.name(), QStringLiteral("Stable Imported Layout"));
    QCOMPARE(layout.file(), layoutFile);
}

void LayoutUnitTest::abstractLayoutLoadsSettingsFromFile()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString layoutFile = dir.path() + QStringLiteral("/Loaded.layout.latte");
    KSharedConfigPtr config = KSharedConfig::openConfig(layoutFile);
    KConfigGroup group(config, QStringLiteral("LayoutSettings"));
    group.writeEntry(QStringLiteral("version"), 7);
    group.writeEntry(QStringLiteral("launchers"), QStringList{QStringLiteral("applications:org.kde.konsole.desktop")});
    group.writeEntry(QStringLiteral("lastUsedActivity"), QStringLiteral("activity-1"));
    group.writeEntry(QStringLiteral("preferredForShortcutsTouched"), true);
    group.writeEntry(QStringLiteral("popUpMargin"), 12);
    group.writeEntry(QStringLiteral("schemeFile"), QStringLiteral("/missing/color-scheme.colors"));
    group.writeEntry(QStringLiteral("icon"), QStringLiteral("latte-dock"));
    Latte::syncConfig(group);

    Latte::Layout::AbstractLayout layout(nullptr, layoutFile);
    QCOMPARE(layout.name(), QStringLiteral("Loaded"));
    QCOMPARE(layout.file(), layoutFile);
    QCOMPARE(layout.version(), 7);
    QCOMPARE(layout.launchers(), QStringList{QStringLiteral("applications:org.kde.konsole.desktop")});
    QCOMPARE(layout.lastUsedActivity(), QStringLiteral("activity-1"));
    QCOMPARE(layout.preferredForShortcutsTouched(), true);
    QCOMPARE(layout.popUpMargin(), 12);
    QCOMPARE(layout.icon(), QStringLiteral("latte-dock"));
    QCOMPARE(layout.schemeFile(), QStringLiteral("kdeglobals"));
}

void LayoutUnitTest::abstractLayoutSettersPersistSettings()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString layoutFile = dir.path() + QStringLiteral("/Persisted.layout.latte");
    QVERIFY(QFile(layoutFile).open(QIODevice::WriteOnly));

    Latte::Layout::AbstractLayout layout(nullptr, layoutFile);
    QSignalSpy iconSpy(&layout, &Latte::Layout::AbstractLayout::iconChanged);
    QSignalSpy launchersSpy(&layout, &Latte::Layout::AbstractLayout::launchersChanged);

    layout.setIcon(QStringLiteral("new-icon"));
    layout.setLaunchers(QStringList{QStringLiteral("applications:org.kde.dolphin.desktop")});
    layout.setVersion(9);
    layout.setPopUpMargin(22);
    layout.setPreferredForShortcutsTouched(true);
    layout.clearLastUsedActivity();

    QCOMPARE(iconSpy.count(), 1);
    QCOMPARE(launchersSpy.count(), 1);

    KSharedConfigPtr config = KSharedConfig::openConfig(layoutFile);
    KConfigGroup group(config, QStringLiteral("LayoutSettings"));
    QCOMPARE(group.readEntry(QStringLiteral("icon"), QString()), QStringLiteral("new-icon"));
    QCOMPARE(group.readEntry(QStringLiteral("launchers"), QStringList()), QStringList{QStringLiteral("applications:org.kde.dolphin.desktop")});
    QCOMPARE(group.readEntry(QStringLiteral("version"), 0), 9);
    QCOMPARE(group.readEntry(QStringLiteral("popUpMargin"), -1), 22);
    QCOMPARE(group.readEntry(QStringLiteral("preferredForShortcutsTouched"), false), true);
    QCOMPARE(group.readEntry(QStringLiteral("lastUsedActivity"), QStringLiteral("not-cleared")), QString());
}

void LayoutUnitTest::abstractLayoutPersistsCustomSchemeFile()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString layoutFile = dir.path() + QStringLiteral("/Scheme.layout.latte");
    const QString schemeFile = dir.path() + QStringLiteral("/Custom.colors");
    QVERIFY(QFile(layoutFile).open(QIODevice::WriteOnly));
    QVERIFY(QFile(schemeFile).open(QIODevice::WriteOnly));

    Latte::Layout::AbstractLayout layout(nullptr, layoutFile);
    QSignalSpy schemeSpy(&layout, &Latte::Layout::AbstractLayout::schemeFileChanged);

    layout.setSchemeFile(schemeFile);

    QCOMPARE(schemeSpy.count(), 1);
    QCOMPARE(layout.schemeFile(), schemeFile);

    KSharedConfigPtr config = KSharedConfig::openConfig(layoutFile);
    KConfigGroup group(config, QStringLiteral("LayoutSettings"));
    QCOMPARE(group.readEntry(QStringLiteral("schemeFile"), QString()), schemeFile);

    Latte::Layout::AbstractLayout reloaded(nullptr, layoutFile);
    QCOMPARE(reloaded.schemeFile(), schemeFile);
}

QTEST_GUILESS_MAIN(LayoutUnitTest)

#include "layoutunittest.moc"
