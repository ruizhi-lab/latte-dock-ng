/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong <ruizhi.zhong88@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "appletinsertion.h"
#include "separatororderhelpers.h"
#include "indicatorinfo.h"
#include "indicatorresources.h"
#include "tasksmodel.h"

#include <QSet>
#include <QSignalSpy>
#include <QTest>

class ViewPartUnitTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
  void widgetInsertionKeepsBoundarySeparatorsAdjacent();
  void widgetInsertionExplicitIndexAlsoProtectsBoundarySeparators();
  void defaultInsertionIndexForOrderFindsFirstBoundary();
  void bestOrderForAppletFollowsContainingOrderPreference();
  void sanitizeSeparatorOrderDropsEdgesDuplicatesAndStaleIds();
  void sanitizeSeparatorOrderKeepsUnresolvedExistingApplets();
  void insertedSeparatorOrderDeduplicatesAndMovesOnce();
  void adjacentSeparatorForRemovalStopsAtContentBoundaries();
  void separatorCleanupTargetsOnlySeparatorsAndUsesPluginFallback();
  void tasksModelIgnoresNullTasks();
  void tasksModelExposesTaskRoleOnlyForValidRows();
  void indicatorInfoEmitsOnlyWhenValuesChange();
  void indicatorResourcesIgnoreRepeatedSvgPaths();
};

void ViewPartUnitTest::widgetInsertionKeepsBoundarySeparatorsAdjacent()
{
    const QHash<int, QString> plugins{
        {2, QString::fromLatin1(Latte::PluginId::kSeparator)},
        {3, QString::fromLatin1(Latte::PluginId::kPlasmoid)},
        {4, QString::fromLatin1(Latte::PluginId::kLegacySeparator)},
        {6, QString::fromLatin1(Latte::PluginId::kSystemTray)},
        {7, QString::fromLatin1(Latte::PluginId::kNomadSystemTray)},
    };
    const QList<int> order{1, 2, 3, 4, 5};

    QCOMPARE(Latte::ViewPart::widgetInsertionIndex(order, plugins, -1), 1);
    QCOMPARE(Latte::ViewPart::widgetInsertionIndex(order, plugins, 2), 1);
    QCOMPARE(Latte::ViewPart::widgetInsertionIndex(order, plugins, 3), 4);
    QCOMPARE(Latte::ViewPart::widgetInsertionIndex(order, plugins, 0), 0);
    QCOMPARE(Latte::ViewPart::widgetInsertionIndex({1, 3, 5}, plugins, -1), 1);
    QCOMPARE(Latte::ViewPart::widgetInsertionIndex({1, 5}, plugins, -1), 2);
    QCOMPARE(Latte::ViewPart::widgetInsertionIndex({1, 2, 6}, plugins, -1), 1);
    QCOMPARE(Latte::ViewPart::widgetInsertionIndex({1, 2, 7}, plugins, -1), 1);
}

namespace {
struct SeparatorTestData
{ QString plugin; };
}

void
ViewPartUnitTest::bestOrderForAppletFollowsContainingOrderPreference()
{
    using Latte::ViewPart::bestOrderForApplet;
    const QList<int> appletOrder{ 3, 4 };
    const QList<int> layoutOrder{ 1, 2 };
    QCOMPARE(bestOrderForApplet(appletOrder, layoutOrder, 1), layoutOrder);
    QCOMPARE(bestOrderForApplet(appletOrder, layoutOrder, 3), appletOrder);
    QCOMPARE(bestOrderForApplet(appletOrder, layoutOrder, 99), layoutOrder);
    QCOMPARE(bestOrderForApplet(appletOrder, {}, 99), appletOrder);
    QCOMPARE(bestOrderForApplet({}, layoutOrder, 99), layoutOrder);
    QVERIFY(bestOrderForApplet({}, {}, 99).isEmpty());
}

void
ViewPartUnitTest::sanitizeSeparatorOrderDropsEdgesDuplicatesAndStaleIds()
{
    using Latte::ViewPart::sanitizeSeparatorOrder;
    const QString sep = QString::fromLatin1(Latte::PluginId::kSeparator);
    const QString legacySep = QString::fromLatin1(Latte::PluginId::kLegacySeparator);
    const QString content = QStringLiteral("org.kde.plasma.kickerdash");
    const QString splitter = QString::fromLatin1(Latte::PluginId::kSplitter);

    const QHash<int, SeparatorTestData> data2{
        { 2, { sep } }, { 3, { content } }, { 4, { legacySep } }, { 5, { content } }, { 6, { splitter } },
    };
    const QHash<int, QString> containment{ { 10, content } };

    // Leading separators dropped (both native and legacy ids), consecutive duplicates
    // collapsed, trailing separators removed; splitter kept as content-like item.
    const QList<int> input{ 2, 4, 3, 4, 2, 6, 5, 4 };
    QCOMPARE(sanitizeSeparatorOrder(input, data2, containment), (QList<int>{ 3, 4, 6, 5 }));
    // Trailing-only input collapses to empty order.
    QCOMPARE(sanitizeSeparatorOrder({ 2, 4 }, data2, containment), QList<int>());
    // Stale unknown id skipped between two separators keeps previousWasSeparator so second is not adjacent-added.
    const QHash<int, SeparatorTestData> data3{ { 1, { content } }, { 2, { sep } }, { 4, { sep } } };
    QCOMPARE(sanitizeSeparatorOrder({ 1, 2, 99, 4 }, data3, {}), (QList<int>{ 1 }));
}

void
ViewPartUnitTest::sanitizeSeparatorOrderKeepsUnresolvedExistingApplets()
{
    using Latte::ViewPart::sanitizeSeparatorOrder;
    const QString content = QStringLiteral("org.kde.plasma.kickerdash");
    const QString sep = QString::fromLatin1(Latte::PluginId::kSeparator);
    // Id 3 exists in appletData but plugin is temporarily unresolved (empty): kept as Unknown.
    const QHash<int, SeparatorTestData> data{ { 1, { content } }, { 3, { QString() } }, { 5, { content } }, { 4, { sep } } };
    const QList<int> result = sanitizeSeparatorOrder({ 1, 3, 4, 5 }, data, {});
    QCOMPARE(result, (QList<int>{ 1, 3, 4, 5 }));
}

void
ViewPartUnitTest::insertedSeparatorOrderDeduplicatesAndMovesOnce()
{
    using Latte::ViewPart::insertedSeparatorOrder;
    const QList<int> base{ 10, 20, 30 };
    QCOMPARE(insertedSeparatorOrder(base, 1, 99), (QList<int>{ 10, 99, 20, 30 }));
    QCOMPARE(insertedSeparatorOrder(base, 0, 99), (QList<int>{ 99, 10, 20, 30 }));
    QCOMPARE(insertedSeparatorOrder(base, 3, 99), (QList<int>{ 10, 20, 30, 99 }));
    // Existing separator (even duplicated) removed first, then inserted once at post-removal index.
    QCOMPARE(insertedSeparatorOrder({ 10, 20, 20, 30 }, 1, 20), (QList<int>{ 10, 20, 30 }));
    QCOMPARE(insertedSeparatorOrder({ 10, 20, 20, 30 }, 2, 20), (QList<int>{ 10, 30, 20 }));
    QCOMPARE(base, (QList<int>{ 10, 20, 30 }));
}

void
ViewPartUnitTest::adjacentSeparatorForRemovalStopsAtContentBoundaries()
{
    using Latte::ViewPart::adjacentSeparatorForRemoval;
    const QString sep = QString::fromLatin1(Latte::PluginId::kSeparator);
    const QString legacy = QString::fromLatin1(Latte::PluginId::kLegacySeparator);
    const QString splitter = QString::fromLatin1(Latte::PluginId::kSplitter);
    const QString content = QStringLiteral("org.kde.plasma.trash");
    const QHash<int, QString> plugins{
        { 10, content }, { 20, sep }, { 25, splitter }, { 30, legacy }, { 40, content },
    };

    QCOMPARE(adjacentSeparatorForRemoval({ 10, 20, 40 }, 40, true, plugins), 20);
    QCOMPARE(adjacentSeparatorForRemoval({ 40, 20, 10 }, 40, false, plugins), 20);
    // Splitters are skipped while searching for the adjacent separator.
    QCOMPARE(adjacentSeparatorForRemoval({ 10, 20, 25, 40 }, 40, true, plugins), 20);
    // Another content item blocks the scan: never jump over content to remove a distant separator.
    QCOMPARE(adjacentSeparatorForRemoval({ 10, 20, 40, 30 }, 30, true, plugins), -1);
    QCOMPARE(adjacentSeparatorForRemoval({ 10, 20, 30 }, 30, true, plugins), 20);
    QCOMPARE(adjacentSeparatorForRemoval({ 40, 20, 10, 30 }, 40, false, plugins), 20);
    QCOMPARE(adjacentSeparatorForRemoval({ 10, 20, 40 }, 40, false, plugins), -1);
    // Boundary positions and missing applet return -1.
    QCOMPARE(adjacentSeparatorForRemoval({ 20, 40 }, 20, true, plugins), -1);
    QCOMPARE(adjacentSeparatorForRemoval({ 20, 40 }, 40, false, plugins), -1);
    QCOMPARE(adjacentSeparatorForRemoval({ 10, 20 }, 999, true, plugins), -1);
}

void
ViewPartUnitTest::separatorCleanupTargetsOnlySeparatorsAndUsesPluginFallback()
{
    using Latte::ViewPart::separatorIdsToDestroyForCleanup;
    const QString sep = QString::fromLatin1(Latte::PluginId::kSeparator);
    const QString content = QStringLiteral("org.kde.plasma.kickerdash");
    const QString trash = QStringLiteral("org.kde.plasma.trash");
    // id 7 has empty plugin in appletData -> fallback to containmentPlugins marks it separator;
    // id 8 has non-empty content plugin in appletData overriding containment separator entry.
    const QHash<int, SeparatorTestData> data{ { 1, { content } }, { 7, { QString() } }, { 8, { content } }, { 9, { sep } } };
    const QHash<int, QString> containment{ { 1, content }, { 7, sep }, { 8, sep }, { 9, sep }, { 10, trash }, { 11, sep } };
    const QList<int> current{ 1, 7, 8, 9 };
    const QList<int> sanitized{ 1, 8 }; // 7 dropped as separator, 9 dropped from order; non-separator 8 kept.

    const QSet<int> toDestroy = separatorIdsToDestroyForCleanup(current, sanitized, data, containment);
    QCOMPARE(toDestroy, (QSet<int>{ 7, 9, 11 }));
    QVERIFY(!toDestroy.contains(8));
    QVERIFY(!toDestroy.contains(10));
}

void
ViewPartUnitTest::widgetInsertionExplicitIndexAlsoProtectsBoundarySeparators()
{
    using Latte::ViewPart::widgetInsertionIndex;
    const QHash<int, QString> plugins{
        { 2, QString::fromLatin1(Latte::PluginId::kSeparator) },
        { 3, QString::fromLatin1(Latte::PluginId::kPlasmoid) },
        { 4, QString::fromLatin1(Latte::PluginId::kLegacySeparator) },
        { 6, QString::fromLatin1(Latte::PluginId::kSystemTray) },
    };
    const QList<int> order{ 1, 2, 3, 5 };
    // Explicit positive index adjacent to a separator next to boundary is also protected.
    QCOMPARE(widgetInsertionIndex(order, plugins, 2), 1);
    const QHash<int, QString> boundSepPlugins{ { 3, QString::fromLatin1(Latte::PluginId::kPlasmoid) }, { 4, QString::fromLatin1(Latte::PluginId::kLegacySeparator) } };
    // Order {1, 3(boundary), 4(sep), 5}: inserting between boundary and its right separator shifts after separator (3).
    QCOMPARE(widgetInsertionIndex({ 1, 3, 4, 5 }, boundSepPlugins, 2), 3);
    // Order {1, 4(sep), 3(boundary), 5}: inserting between left separator and boundary shifts before separator (1).
    QCOMPARE(widgetInsertionIndex({ 1, 4, 3, 5 }, boundSepPlugins, 2), 1);
    // Negative index with boundary at position 0 inserts at 0.
    QCOMPARE(widgetInsertionIndex({ 3, 1 }, plugins, -1), 0);
    // No boundary and requested at end appends at order.size().
    const QList<int> noBoundary{ 1, 5 };
    QCOMPARE(widgetInsertionIndex(noBoundary, plugins, -1), noBoundary.size());
    QCOMPARE(widgetInsertionIndex(noBoundary, plugins, noBoundary.size()), noBoundary.size());
    // Empty order with negative index returns 0.
    QCOMPARE(widgetInsertionIndex({}, plugins, -1), 0);
}

void
ViewPartUnitTest::defaultInsertionIndexForOrderFindsFirstBoundary()
{
    using Latte::ViewPart::defaultInsertionIndexForOrder;
    const QSet<int> boundaries{ 4, 9 };
    QCOMPARE(defaultInsertionIndexForOrder({ 1, 2, 4, 9 }, boundaries), 2);
    // Leftmost boundary wins even when multiple ids are in the set.
    QCOMPARE(defaultInsertionIndexForOrder({ 9, 1, 4 }, boundaries), 0);
    QCOMPARE(defaultInsertionIndexForOrder({ 1, 2 }, boundaries), 2);
    QCOMPARE(defaultInsertionIndexForOrder({}, boundaries), 0);
}

void
ViewPartUnitTest::tasksModelIgnoresNullTasks()
{
    Latte::ViewPart::TasksModel model;
    QSignalSpy countSpy(&model, &Latte::ViewPart::TasksModel::countChanged);

    model.addTask(nullptr);
    model.removeTask(nullptr);

    QCOMPARE(model.count(), 0);
    QCOMPARE(model.rowCount(), 0);
    QCOMPARE(countSpy.count(), 0);
}

void ViewPartUnitTest::tasksModelExposesTaskRoleOnlyForValidRows()
{
    Latte::ViewPart::TasksModel model;

    QCOMPARE(model.roleNames().value(Qt::UserRole), QByteArray("tasks"));
    QVERIFY(!model.data(model.index(-1, 0), Qt::UserRole).isValid());
    QVERIFY(!model.data(model.index(0, 0), Qt::UserRole).isValid());
    QVERIFY(!model.data(model.index(0, 0), Qt::DisplayRole).isValid());
}

void ViewPartUnitTest::indicatorInfoEmitsOnlyWhenValuesChange()
{
    Latte::ViewPart::IndicatorPart::Info info(nullptr);

    QSignalSpy iconColorsSpy(&info, &Latte::ViewPart::IndicatorPart::Info::needsIconColorsChanged);
    QSignalSpy mouseCoordinatesSpy(&info, &Latte::ViewPart::IndicatorPart::Info::needsMouseEventCoordinatesChanged);
    QSignalSpy clickedAnimationSpy(&info, &Latte::ViewPart::IndicatorPart::Info::providesClickedAnimationChanged);
    QSignalSpy hoveredAnimationSpy(&info, &Latte::ViewPart::IndicatorPart::Info::providesHoveredAnimationChanged);
    QSignalSpy attentionAnimationSpy(&info, &Latte::ViewPart::IndicatorPart::Info::providesInAttentionAnimationChanged);
    QSignalSpy launcherAnimationSpy(&info, &Latte::ViewPart::IndicatorPart::Info::providesTaskLauncherAnimationChanged);
    QSignalSpy groupedAddedSpy(&info, &Latte::ViewPart::IndicatorPart::Info::providesGroupedWindowAddedAnimationChanged);
    QSignalSpy groupedRemovedSpy(&info, &Latte::ViewPart::IndicatorPart::Info::providesGroupedWindowRemovedAnimationChanged);
    QSignalSpy frontLayerSpy(&info, &Latte::ViewPart::IndicatorPart::Info::providesFrontLayerChanged);
    QSignalSpy maskThicknessSpy(&info, &Latte::ViewPart::IndicatorPart::Info::extraMaskThicknessChanged);
    QSignalSpy lengthPaddingSpy(&info, &Latte::ViewPart::IndicatorPart::Info::minLengthPaddingChanged);
    QSignalSpy thicknessPaddingSpy(&info, &Latte::ViewPart::IndicatorPart::Info::minThicknessPaddingChanged);

    info.setNeedsIconColors(true);
    info.setNeedsIconColors(true);
    info.setNeedsMouseEventCoordinates(true);
    info.setNeedsMouseEventCoordinates(true);
    info.setProvidesClickedAnimation(true);
    info.setProvidesClickedAnimation(true);
    info.setProvidesHoveredAnimation(true);
    info.setProvidesHoveredAnimation(true);
    info.setProvidesInAttentionAnimation(true);
    info.setProvidesInAttentionAnimation(true);
    info.setProvidesTaskLauncherAnimation(true);
    info.setProvidesTaskLauncherAnimation(true);
    info.setProvidesGroupedWindowAddedAnimation(true);
    info.setProvidesGroupedWindowAddedAnimation(true);
    info.setProvidesGroupedWindowRemovedAnimation(true);
    info.setProvidesGroupedWindowRemovedAnimation(true);
    info.setProvidesFrontLayer(true);
    info.setProvidesFrontLayer(true);
    info.setExtraMaskThickness(3);
    info.setExtraMaskThickness(3);
    info.setMinLengthPadding(1.25f);
    info.setMinLengthPadding(1.25f);
    info.setMinThicknessPadding(2.5f);
    info.setMinThicknessPadding(2.5f);

    QVERIFY(info.needsIconColors());
    QVERIFY(info.needsMouseEventCoordinates());
    QVERIFY(info.providesClickedAnimation());
    QVERIFY(info.providesHoveredAnimation());
    QVERIFY(info.providesInAttentionAnimation());
    QVERIFY(info.providesTaskLauncherAnimation());
    QVERIFY(info.providesGroupedWindowAddedAnimation());
    QVERIFY(info.providesGroupedWindowRemovedAnimation());
    QVERIFY(info.providesFrontLayer());
    QCOMPARE(info.extraMaskThickness(), 3);
    QCOMPARE(info.minLengthPadding(), 1.25f);
    QCOMPARE(info.minThicknessPadding(), 2.5f);

    QCOMPARE(iconColorsSpy.count(), 1);
    QCOMPARE(mouseCoordinatesSpy.count(), 1);
    QCOMPARE(clickedAnimationSpy.count(), 1);
    QCOMPARE(hoveredAnimationSpy.count(), 1);
    QCOMPARE(attentionAnimationSpy.count(), 1);
    QCOMPARE(launcherAnimationSpy.count(), 1);
    QCOMPARE(groupedAddedSpy.count(), 1);
    QCOMPARE(groupedRemovedSpy.count(), 1);
    QCOMPARE(frontLayerSpy.count(), 1);
    QCOMPARE(maskThicknessSpy.count(), 1);
    QCOMPARE(lengthPaddingSpy.count(), 1);
    QCOMPARE(thicknessPaddingSpy.count(), 1);
}

void ViewPartUnitTest::indicatorResourcesIgnoreRepeatedSvgPaths()
{
    Latte::ViewPart::IndicatorPart::Resources resources(nullptr);
    QSignalSpy svgsSpy(&resources, &Latte::ViewPart::IndicatorPart::Resources::svgsChanged);

    const QStringList paths{QStringLiteral("widgets/panel-background")};
    resources.setSvgImagePaths(paths);

    QCOMPARE(resources.svgs().count(), 1);
    QCOMPARE(svgsSpy.count(), 1);
    QObject *firstSvg = resources.svgs().constFirst();

    resources.setSvgImagePaths(paths);

    QCOMPARE(resources.svgs().count(), 1);
    QCOMPARE(resources.svgs().constFirst(), firstSvg);
    QCOMPARE(svgsSpy.count(), 1);
}

QTEST_GUILESS_MAIN(ViewPartUnitTest)

#include "viewpartunittest.moc"
