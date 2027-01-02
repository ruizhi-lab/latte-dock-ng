/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong <ruizhi.zhong88@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "layoutmanager.h"
#include "../app/view/layoutmanagerapidispatcher.h"

#include <QQuickItem>
#include <QQmlPropertyMap>
#include <QRegularExpression>
#include <QPointer>
#include <QSignalSpy>
#include <QTest>

class TestConfig : public QQmlPropertyMap
{
  public:
    TestConfig()
      : QQmlPropertyMap(this, nullptr)
    {
    }
};

// Exercise the real restore/save path without a Plasma shell or user config.
class RestoreRoot : public QQuickItem
{
    Q_OBJECT
  public:
    Q_INVOKABLE QVariant createAppletItem(QVariant applet)
    {
        auto *backend = applet.value<QObject *>();
        if (backend && backend->property("id").toInt() == m_failOnceForApplet) {
            m_failOnceForApplet = -1;
            return {};
        }

        ++m_appletItemCreationCount;
        auto *item = new QQuickItem(this);
        item->setProperty("backendAppletRef", applet);
        return QVariant::fromValue(item);
    }

    //! Mirrors Containment.onAppletAdded in main.qml: consume the one-shot
    //! insertion request and add the applet at that index when one is set.
    int addAppletAtRequestedIndex(Latte::Containment::LayoutManager &manager, QObject *applet)
    {
        const int indexPath = manager.takeAppletInsertionIndex();

        if (indexPath >= 0) {
            manager.addAppletItem(applet, indexPath);
        } else {
            manager.addAppletItem(applet, manager.defaultInsertionIndex());
        }

        return indexPath;
    }

    void failOnceForApplet(int id)
    {
        m_failOnceForApplet = id;
    }

    int appletItemCreationCount() const
    {
        return m_appletItemCreationCount;
    }

    Q_INVOKABLE void initAppletContainer(QVariant container, QVariant applet)
    {
        if (auto *item = container.value<QQuickItem *>()) {
            item->setProperty("applet", applet);
        }
    }

private:
    int m_appletItemCreationCount{0};
    int m_failOnceForApplet{-1};
};

class MissingInitRoot : public QQuickItem
{
    Q_OBJECT
public:
    Q_INVOKABLE QVariant createAppletItem(QVariant applet)
    {
        auto *item = new QQuickItem(this);
        item->setProperty("backendAppletRef", applet);
        return QVariant::fromValue(item);
    }
};

class MissingCreateRoot : public QQuickItem
{
    Q_OBJECT
public:
    Q_INVOKABLE void initAppletContainer(QVariant, QVariant)
    {
    }
};

// Simulates a containment plugin loaded from an installation root that predates
// LayoutManagerApi but still implements the established QObject contract.
class LegacyLayoutManagerObject : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QQuickItem *rootItem READ rootItem WRITE setRootItem)
    Q_PROPERTY(QQuickItem *dndSpacerItem READ dndSpacerItem WRITE setDndSpacerItem)
    Q_PROPERTY(QList<int> order READ order WRITE setOrder)
    Q_PROPERTY(QList<int> lockedZoomApplets READ lockedZoomApplets WRITE setLockedZoomApplets)
    Q_PROPERTY(QList<int> userBlocksColorizingApplets READ userBlocksColorizingApplets WRITE setUserBlocksColorizingApplets)

public:
    QQuickItem *rootItem() const { return m_rootItem; }
    void setRootItem(QQuickItem *item) { m_rootItem = item; }
    QQuickItem *dndSpacerItem() const { return m_dndSpacerItem; }
    void setDndSpacerItem(QQuickItem *item) { m_dndSpacerItem = item; }
    QList<int> order() const { return m_order; }
    void setOrder(const QList<int> &value) { m_order = value; }
    QList<int> lockedZoomApplets() const { return m_lockedZoomApplets; }
    void setLockedZoomApplets(const QList<int> &value) { m_lockedZoomApplets = value; }
    QList<int> userBlocksColorizingApplets() const { return m_userBlocksColorizingApplets; }
    void setUserBlocksColorizingApplets(const QList<int> &value) { m_userBlocksColorizingApplets = value; }

    Q_INVOKABLE void setOption(int appletId, const QString &property, const QVariant &value)
    {
        lastAppletId = appletId;
        lastOption = property;
        lastOptionValue = value;
        if (property == QStringLiteral("userBlocksColorizing")) {
            m_userBlocksColorizingApplets = value.toBool() ? QList<int>{appletId} : QList<int>{};
        }
    }
    Q_INVOKABLE void addAppletItem(QObject *applet, int index) { lastApplet = applet; lastIndex = index; ++addCount; }
    Q_INVOKABLE void removeAppletItem(QObject *) { ++removeCount; }
    Q_INVOKABLE void hideAppletItem(QObject *) { ++hideCount; }
    Q_INVOKABLE void showAppletItem(QObject *) { ++showCount; }
    Q_INVOKABLE void insertAtCoordinates(QQuickItem *item, int x, int y) { lastItem = item; lastX = x; lastY = y; }
    Q_INVOKABLE int dndSpacerIndex() { return 4; }
    Q_INVOKABLE void requestAppletsOrder(const QList<int> &value) { m_order = value; }
    Q_INVOKABLE void requestAppletsInLockedZoom(const QList<int> &value) { m_lockedZoomApplets = value; }
    Q_INVOKABLE void requestAppletsDisabledColoring(const QList<int> &value) { m_userBlocksColorizingApplets = value; }
    Q_INVOKABLE void setAppletInScheduledDestruction(int id, bool enabled) { lastScheduledId = id; lastScheduled = enabled; }

    //! The pre-S4 contract kept the one-shot insertion protocol in dynamic
    //! properties, so the legacy dispatcher path must still reach it.
    int pendingInsertionIndex() const
    {
        const QVariant pendingIndex = property("_latte_pendingInsertionIndex");
        return pendingIndex.isValid() ? pendingIndex.toInt() : -1;
    }
    bool skipSpacerReorderRequested() const
    {
        return property("_latte_skipSpacerReorder").toBool();
    }

    int addCount{0};
    int removeCount{0};
    int hideCount{0};
    int showCount{0};
    int lastIndex{-1};
    int lastX{-1};
    int lastY{-1};
    int lastAppletId{-1};
    int lastScheduledId{-1};
    bool lastScheduled{false};
    QString lastOption;
    QVariant lastOptionValue;
    QObject *lastApplet{nullptr};
    QQuickItem *lastItem{nullptr};

private:
    QQuickItem *m_rootItem{nullptr};
    QQuickItem *m_dndSpacerItem{nullptr};
    QList<int> m_order;
    QList<int> m_lockedZoomApplets;
    QList<int> m_userBlocksColorizingApplets;
};

class ContainmentLayoutUnitTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void sortingKeepsBothBoundarySeparatorsAdjacent();
    void tracksRequestedAppletOptionLists();
    void independentCopyWaitsForLateApplet_data();
    void independentCopyWaitsForLateApplet();
    void tracksScheduledDestructionIds();
    void restoresScheduledDestructionAppletAtOriginalIndex();
    void roundTripsMasqueradedIndexes();
    void scheduledDestructionHidesAndShowsAppletItem();
    void scheduledDestructionToleratesMissingLayouts();
    void repairSkipsAppletScheduledForDestruction();
    void resolveAppletQuickItemStopsAtCyclicPropertyGraph();
    void resolveAppletQuickItemFindsQuickItemThroughPropertyChain();
    void restoresAndSavesLegacyJustifyFromPersistedMap_data();
    void restoresAndSavesLegacyJustifyFromPersistedMap();
    void retriesOnlyMissingRestoreContainers_data();
    void retriesOnlyMissingRestoreContainers();
    void joinsLegacyJustifyLayoutsThroughProductionEntryPoint();
    void dndSpacerIndexUsesMainLayoutAndSkipsParabolicSpacers();
    void insertAtCoordinatesUsesMainLayoutForJustify();
    void requestAppletsOrderMaintainsSideAppletOrderInJustify();
    void justifyOrderRequestDoesNotReenterSynchronously();
    void addAppletItemByIndexUsesMainLayoutInJustify();
    void requestedWidgetInsertionKeepsBoundarySeparatorsAdjacent();
    void warnsWhenContainmentRootMethodsAreMissing();
    void warnsOncePerMissingLayoutChildRole();
    void edgeSpacerNeedsNoBackendAppletRole();
    void restoreWarnsWhenCreateAppletItemIsMissing();
    void warnsOnceForMissingInitMethodDuringRepair();
    void rootDestructionClearsMethodsAndReplacementRebinds();
    void managerDestructionDisconnectsChildRootCallback();
    void dispatcherUsesLegacyQObjectContractAndTracksLifetime();
    void dispatcherPrefersTypedInterface();
    void insertionRequestIsConsumedOnce();
    void droppedInsertionRequestDoesNotDisplaceNextApplet();
    void skipSpacerReorderRequestIsConsumedByOneSave();
    void hideAppletItemReclaimsWithoutDestroyingAndShowRestoresForUndo();
    void hideShowAppletItemSkipsSplittersAndInvalidTargets();
    void defaultInsertionIndexWithoutBoundariesAppendsToOrder();
};

void ContainmentLayoutUnitTest::sortingKeepsBothBoundarySeparatorsAdjacent()
{
    Latte::Containment::LayoutManager manager;
    QQuickItem layout;
    QQuickItem widget(&layout);
    QQuickItem leftSeparator(&layout);
    QQuickItem tasks(&layout);
    QQuickItem rightSeparator(&layout);
    QQuickItem rightWidget(&layout);

    leftSeparator.setProperty("pluginName", QStringLiteral("org.kde.latte.separator"));
    tasks.setProperty("pluginName", QStringLiteral("org.kde.latte.plasmoid"));
    rightSeparator.setProperty("pluginName", QStringLiteral("audoban.applet.separator"));

    const QList<QQuickItem *> expected{&widget, &leftSeparator, &tasks, &rightSeparator, &rightWidget};
    manager.insertAppletAtSlot(&leftSeparator, &widget, false);
    QCOMPARE(layout.childItems(), expected);
    manager.insertAppletAtSlot(&tasks, &widget, true);
    QCOMPARE(layout.childItems(), expected);
    manager.insertAppletAtSlot(&rightSeparator, &rightWidget, true);
    QCOMPARE(layout.childItems(), expected);
    manager.insertAppletAtSlot(&tasks, &rightWidget, false);
    QCOMPARE(layout.childItems(), expected);

    manager.insertAppletAtSlot(&rightWidget, &widget, false);
    QCOMPARE(layout.childItems(), (QList<QQuickItem *>{&leftSeparator, &tasks, &rightSeparator, &rightWidget, &widget}));
}

void
ContainmentLayoutUnitTest::dispatcherUsesLegacyQObjectContractAndTracksLifetime()
{
    Latte::ViewPart::LayoutManagerApiDispatcher dispatcher;
    auto *legacy = new LegacyLayoutManagerObject;
    QQuickItem root;
    QQuickItem spacer;
    legacy->setRootItem(&root);
    legacy->setDndSpacerItem(&spacer);
    legacy->setOrder({31, 37});
    legacy->setLockedZoomApplets({31});
    legacy->setUserBlocksColorizingApplets({37});

    QVERIFY(!qobject_cast<Latte::Containment::LayoutManagerApi *>(legacy));
    dispatcher.setObject(legacy);
    QCOMPARE(dispatcher.rootItem(), &root);
    QCOMPARE(dispatcher.dndSpacer(), &spacer);
    QCOMPARE(dispatcher.order(), QList<int>({31, 37}));
    QCOMPARE(dispatcher.lockedZoomApplets(), QList<int>({31}));
    QCOMPARE(dispatcher.userBlocksColorizingApplets(), QList<int>({37}));

    QObject applet;
    dispatcher.addAppletItem(&applet, 2);
    QCOMPARE(legacy->addCount, 1);
    QCOMPARE(legacy->lastApplet, &applet);
    QCOMPARE(legacy->lastIndex, 2);
    dispatcher.setOption(37, QStringLiteral("userBlocksColorizing"), false);
    QCOMPARE(legacy->lastAppletId, 37);
    QCOMPARE(legacy->userBlocksColorizingApplets(), QList<int>{});
    dispatcher.requestAppletsOrder({41, 43});
    QCOMPARE(dispatcher.order(), QList<int>({41, 43}));
    dispatcher.requestAppletsInLockedZoom({41});
    QCOMPARE(dispatcher.lockedZoomApplets(), QList<int>({41}));
    dispatcher.requestAppletsDisabledColoring({43});
    QCOMPARE(dispatcher.userBlocksColorizingApplets(), QList<int>({43}));
    dispatcher.insertAtCoordinates(&spacer, 8, 13);
    QCOMPARE(legacy->lastItem, &spacer);
    QCOMPARE(legacy->lastX, 8);
    QCOMPARE(legacy->lastY, 13);
    QCOMPARE(dispatcher.dndSpacerIndex(), 4);
    dispatcher.hideAppletItem(&applet);
    dispatcher.showAppletItem(&applet);
    dispatcher.removeAppletItem(&applet);
    dispatcher.setAppletInScheduledDestruction(43, true);
    QCOMPARE(legacy->hideCount, 1);
    QCOMPARE(legacy->showCount, 1);
    QCOMPARE(legacy->removeCount, 1);
    QCOMPARE(legacy->lastScheduledId, 43);
    QVERIFY(legacy->lastScheduled);

    // The one-shot protocol still reaches a plugin that only publishes the
    // older dynamic properties, and a dropped request leaves nothing behind.
    dispatcher.expectAppletInsertionAt(6);
    QCOMPARE(legacy->pendingInsertionIndex(), 6);
    QCOMPARE(dispatcher.takeAppletInsertionIndex(), 6);
    QCOMPARE(dispatcher.takeAppletInsertionIndex(), -1);
    dispatcher.expectAppletInsertionAt(2);
    dispatcher.expectAppletInsertionAt(-1);
    QCOMPARE(dispatcher.takeAppletInsertionIndex(), -1);
    QVERIFY(!legacy->skipSpacerReorderRequested());
    dispatcher.expectSkipSpacerReorderOnce();
    QVERIFY(legacy->skipSpacerReorderRequested());

    delete legacy;
    QVERIFY(!dispatcher.object());
    QVERIFY(!dispatcher.rootItem());
    QVERIFY(dispatcher.order().isEmpty());
    LegacyLayoutManagerObject replacementObject;
    dispatcher.setObject(&replacementObject);
    QCOMPARE(dispatcher.order(), QList<int>{});
    replacementObject.setOrder({53});
    QCOMPARE(dispatcher.order(), QList<int>{53});
}

void
ContainmentLayoutUnitTest::dispatcherPrefersTypedInterface()
{
    Latte::Containment::LayoutManager manager;
    Latte::ViewPart::LayoutManagerApiDispatcher dispatcher;
    dispatcher.setObject(&manager);

    QVERIFY(qobject_cast<Latte::Containment::LayoutManagerApi *>(&manager));
    dispatcher.requestAppletsOrder({59, 61});
    QCOMPARE(dispatcher.order(), QList<int>({59, 61}));
}

//! A layout child that stops declaring a role the manager reads by name used to
//! make every read return false without a word. The manager now reports it once
//! per role, which is the cheap alternative to a typed layout-item base class.
void ContainmentLayoutUnitTest::warnsOncePerMissingLayoutChildRole()
{
    TestConfig configuration;
    configuration.insert(QStringLiteral("alignment"), QStringLiteral("Justify"));
    QObject plasmoid;
    plasmoid.setProperty("configuration", QVariant::fromValue(static_cast<QObject *>(&configuration)));

    RestoreRoot root;
    QQuickItem start;
    QQuickItem main;
    QQuickItem end;

    // A plain QQuickItem declares none of the three roles.
    QQuickItem rolelessChild;
    rolelessChild.setParentItem(&main);

    Latte::Containment::LayoutManager manager;
    manager.setRootItem(&root);
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);
    manager.setPlasmoid(&plasmoid);

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral(".*missing the role isInternalViewSplitter.*")));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral(".*missing the role isParabolicEdgeSpacer.*")));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral(".*missing the role backendAppletRef.*")));
    manager.save();

    // Declaring the roles keeps the log clean: no further warning is expected.
    QQuickItem declaredChild;
    declaredChild.setProperty("isInternalViewSplitter", false);
    declaredChild.setProperty("isParabolicEdgeSpacer", false);
    declaredChild.setParentItem(&main);
    manager.save();
}

//! A parabolic edge spacer is a gap, not an applet container: it never declares
//! backendAppletRef, and demanding one would report a fault on every healthy
//! layout. Only the two markers are required of it.
void ContainmentLayoutUnitTest::edgeSpacerNeedsNoBackendAppletRole()
{
    TestConfig configuration;
    configuration.insert(QStringLiteral("alignment"), QStringLiteral("Justify"));
    QObject plasmoid;
    plasmoid.setProperty("configuration", QVariant::fromValue(static_cast<QObject *>(&configuration)));

    RestoreRoot root;
    QQuickItem start;
    QQuickItem main;
    QQuickItem end;

    QQuickItem edgeSpacer;
    edgeSpacer.setProperty("isInternalViewSplitter", false);
    edgeSpacer.setProperty("isParabolicEdgeSpacer", true);
    edgeSpacer.setParentItem(&main);

    Latte::Containment::LayoutManager manager;
    manager.setRootItem(&root);
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);
    manager.setPlasmoid(&plasmoid);

    // backendAppletRef must not be demanded of a spacer. A missing isInternalViewSplitter
    // or isParabolicEdgeSpacer warning would still be legitimate on this fixture
    // (plain QQuickItem items elsewhere), so assert on the role name instead: QtTest
    // fails the test when an unexpected warning mentioning backendAppletRef arrives.
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral(".*missing the role isInternalViewSplitter.*")));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral(".*missing the role isParabolicEdgeSpacer.*")));
    manager.save();
}

void
ContainmentLayoutUnitTest::warnsWhenContainmentRootMethodsAreMissing()
{
    QQuickItem root;
    Latte::Containment::LayoutManager manager;

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral(".*missing required function createAppletItem\\(QVariant\\).*")));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral(".*missing required function initAppletContainer\\(QVariant,QVariant\\).*")));
    manager.setRootItem(&root);
}

void
ContainmentLayoutUnitTest::warnsOnceForMissingInitMethodDuringRepair()
{
    TestConfig config;
    QObject plasmoid;
    plasmoid.setProperty("configuration", QVariant::fromValue(static_cast<QObject *>(&config)));

    QQuickItem applet;
    applet.setProperty("id", 47);
    applet.setProperty("_plasma_graphicObject", QVariant::fromValue(static_cast<QObject *>(&applet)));
    plasmoid.setProperty("applets", QVariant::fromValue(QList<QObject *>{ &applet }));

    MissingInitRoot root;
    QQuickItem start;
    QQuickItem main;
    QQuickItem end;
    Latte::Containment::LayoutManager manager;
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral(".*missing required function initAppletContainer\\(QVariant,QVariant\\).*")));
    manager.setRootItem(&root);
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);
    manager.setPlasmoid(&plasmoid);
    QVERIFY(manager.repairAppletContainers());
    QVERIFY(manager.repairAppletContainers());
}

void
ContainmentLayoutUnitTest::restoreWarnsWhenCreateAppletItemIsMissing()
{
    TestConfig config;
    config.insert(QStringLiteral("appletOrder"), QStringLiteral("44"));
    QObject plasmoid;
    plasmoid.setProperty("configuration", QVariant::fromValue(static_cast<QObject *>(&config)));

    QQuickItem applet;
    applet.setProperty("id", 44);
    applet.setProperty("_plasma_graphicObject", QVariant::fromValue(static_cast<QObject *>(&applet)));
    plasmoid.setProperty("applets", QVariant::fromValue(QList<QObject *>{ &applet }));

    MissingCreateRoot root;
    QQuickItem start;
    QQuickItem main;
    QQuickItem end;
    Latte::Containment::LayoutManager manager;
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral(".*missing required function createAppletItem\\(QVariant\\).*")));
    manager.setRootItem(&root);
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);
    manager.setPlasmoid(&plasmoid);

    manager.restore();

    QVERIFY(!manager.hasRestoredApplets());
    QCOMPARE(config.value(QStringLiteral("appletOrder")).toString(), QStringLiteral("44"));
    QVERIFY(main.childItems().isEmpty());
}

void
ContainmentLayoutUnitTest::rootDestructionClearsMethodsAndReplacementRebinds()
{
    TestConfig config;
    config.insert(QStringLiteral("appletOrder"), QStringLiteral("44"));
    QObject plasmoid;
    plasmoid.setProperty("configuration", QVariant::fromValue(static_cast<QObject *>(&config)));

    QQuickItem applet;
    applet.setProperty("id", 44);
    applet.setProperty("_plasma_graphicObject", QVariant::fromValue(static_cast<QObject *>(&applet)));
    plasmoid.setProperty("applets", QVariant::fromValue(QList<QObject *>{ &applet }));

    auto *root = new RestoreRoot;
    QQuickItem start;
    QQuickItem main;
    QQuickItem end;
    Latte::Containment::LayoutManager manager;
    manager.setRootItem(root);
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);
    manager.setPlasmoid(&plasmoid);
    QSignalSpy rootChangedSpy(&manager, &Latte::Containment::LayoutManager::rootItemChanged);
    delete root;
    QVERIFY(manager.rootItem() == nullptr);
    QCOMPARE(rootChangedSpy.count(), 1);

    RestoreRoot replacement;
    manager.setRootItem(&replacement);
    manager.restore();
    QCOMPARE(replacement.appletItemCreationCount(), 1);
}

void
ContainmentLayoutUnitTest::managerDestructionDisconnectsChildRootCallback()
{
    auto *manager = new Latte::Containment::LayoutManager;
    auto *root = new RestoreRoot;
    root->setParent(manager);
    manager->setRootItem(root);
    QSignalSpy destroyedSpy(root, &QObject::destroyed);

    delete manager;

    QCOMPARE(destroyedSpy.count(), 1);
}

void
ContainmentLayoutUnitTest::independentCopyWaitsForLateApplet_data()
{
    QTest::addColumn<bool>("originalColors");
    QTest::newRow("copied-trash-original-colors") << true;
    QTest::newRow("copied-trash-explicit-colorization") << false;
}

void
ContainmentLayoutUnitTest::independentCopyWaitsForLateApplet()
{
    QFETCH(bool, originalColors);
    const QString savedColors = originalColors ? QStringLiteral("45") : QString();
    TestConfig config;
    config.insert(QStringLiteral("appletOrder"), QStringLiteral("44;46;45"));
    config.insert(QStringLiteral("lockedZoomApplets"), QStringLiteral("45"));
    config.insert(QStringLiteral("userBlocksColorizingApplets"), savedColors);
    config.insert(QStringLiteral("trashKeepOriginalColorsDefaulted"), true);
    QObject plasmoid;
    plasmoid.setProperty("configuration", QVariant::fromValue(static_cast<QObject *>(&config)));
    QQuickItem launcher;
    launcher.setProperty("id", 44);
    launcher.setProperty("_plasma_graphicObject", QVariant::fromValue(static_cast<QObject *>(&launcher)));
    QQuickItem tasks;
    tasks.setProperty("id", 46);
    tasks.setProperty("_plasma_graphicObject", QVariant::fromValue(static_cast<QObject *>(&tasks)));
    QQuickItem trash;
    trash.setProperty("id", 45);
    trash.setProperty("_plasma_graphicObject", QVariant::fromValue(static_cast<QObject *>(&trash)));
    plasmoid.setProperty("applets", QVariant::fromValue(QList<QObject *>{ &launcher, &tasks }));
    RestoreRoot root;
    QQuickItem start;
    QQuickItem main;
    QQuickItem end;
    Latte::Containment::LayoutManager manager;
    manager.setRootItem(&root);
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);
    manager.setPlasmoid(&plasmoid);
    manager.restore();
    QCOMPARE(config.value(QStringLiteral("appletOrder")).toString(), QStringLiteral("44;46;45"));
    QCOMPARE(config.value(QStringLiteral("userBlocksColorizingApplets")).toString(), savedColors);
    QVERIFY(!manager.hasRestoredApplets());

    plasmoid.setProperty("applets", QVariant::fromValue(QList<QObject *>{ &launcher, &tasks, &trash }));
    manager.restore();
    QCOMPARE(manager.appletOrder(), (QList<int>{ 44, 46, 45 }));
    QCOMPARE(manager.lockedZoomApplets(), (QList<int>{ 45 }));
    QCOMPARE(manager.userBlocksColorizingApplets(), originalColors ? QList<int>{ 45 } : QList<int>());
    manager.saveOptions();
    QCOMPARE(config.value(QStringLiteral("lockedZoomApplets")).toString(), QStringLiteral("45"));
    QCOMPARE(config.value(QStringLiteral("userBlocksColorizingApplets")).toString(), savedColors);
}

void ContainmentLayoutUnitTest::tracksRequestedAppletOptionLists()
{
    Latte::Containment::LayoutManager manager;
    QSignalSpy lockedSpy(&manager, &Latte::Containment::LayoutManager::lockedZoomAppletsChanged);
    QSignalSpy coloringSpy(&manager, &Latte::Containment::LayoutManager::userBlocksColorizingAppletsChanged);

    manager.requestAppletsInLockedZoom(QList<int> {3, 5});
    manager.requestAppletsInLockedZoom(QList<int> {3, 5});
    QCOMPARE(manager.lockedZoomApplets(), (QList<int> {3, 5}));
    QCOMPARE(lockedSpy.count(), 1);

    manager.requestAppletsDisabledColoring(QList<int> {7});
    manager.requestAppletsDisabledColoring(QList<int> {7});
    QCOMPARE(manager.userBlocksColorizingApplets(), (QList<int> {7}));
    QCOMPARE(coloringSpy.count(), 1);
}

void ContainmentLayoutUnitTest::tracksScheduledDestructionIds()
{
    Latte::Containment::LayoutManager manager;
    QSignalSpy scheduledSpy(&manager, &Latte::Containment::LayoutManager::appletsInScheduledDestructionChanged);

    manager.setAppletInScheduledDestruction(9, true);
    manager.setAppletInScheduledDestruction(9, true);
    QVERIFY(manager.appletsInScheduledDestruction().contains(9));
    QCOMPARE(scheduledSpy.count(), 1);

    manager.setAppletInScheduledDestruction(9, false);
    manager.setAppletInScheduledDestruction(9, false);
    QVERIFY(!manager.appletsInScheduledDestruction().contains(9));
    QCOMPARE(scheduledSpy.count(), 2);
}

void ContainmentLayoutUnitTest::restoresScheduledDestructionAppletAtOriginalIndex()
{
    Latte::Containment::LayoutManager manager;

    manager.requestAppletsOrder(QList<int> {1, 2, 3, 4});

    QVERIFY(QMetaObject::invokeMethod(&manager,
                                      "rememberAppletRemovalIndex",
                                      Qt::DirectConnection,
                                      Q_ARG(int, 2)));

    manager.requestAppletsOrder(QList<int> {1, 3, 4});

    QVERIFY(QMetaObject::invokeMethod(&manager,
                                      "restoreAppletOrderForApplet",
                                      Qt::DirectConnection,
                                      Q_ARG(int, 2)));

    QCOMPARE(manager.appletOrder(), (QList<int> {1, 2, 3, 4}));
}

void ContainmentLayoutUnitTest::roundTripsMasqueradedIndexes()
{
    Latte::Containment::LayoutManager manager;

    const QPoint encoded = manager.indexToMasquearadedPoint(12);
    QVERIFY(manager.isMasqueradedIndex(encoded.x(), encoded.y()));
    QCOMPARE(manager.masquearadedIndex(encoded.x(), encoded.y()), 12);
    QVERIFY(!manager.isMasqueradedIndex(encoded.x(), encoded.y() + 1));
}

void ContainmentLayoutUnitTest::scheduledDestructionHidesAndShowsAppletItem()
{
    Latte::Containment::LayoutManager manager;

    // Stack-allocated layout and applet item — QQuickItem can be
    // stack-allocated when no QObject parent is needed.
    QQuickItem mainLayout;
    manager.setMainLayout(&mainLayout);

    // Mock backend object: a plain QObject whose "id" property is the
    // target applet id (appletId() reads candidate->property("id")).
    constexpr int testId{42};
    QObject backend;
    backend.setProperty("id", testId);

    // Applet item — the item whose visibility we want to verify.
    // The visual parent (mainLayout) is also the QObject parent, so
    // appletItem appears in mainLayout.childItems().
    QQuickItem appletItem(&mainLayout);
    appletItem.setProperty("applet", QVariant::fromValue(static_cast<QObject *>(&backend)));
    appletItem.setVisible(true);
    QVERIFY(appletItem.isVisible());

    QSignalSpy scheduledSpy(&manager, &Latte::Containment::LayoutManager::appletsInScheduledDestructionChanged);

    // Schedule destruction — the item should be hidden immediately.
    manager.setAppletInScheduledDestruction(testId, true);
    QVERIFY(manager.appletsInScheduledDestruction().contains(testId));
    QVERIFY(!appletItem.isVisible());
    QCOMPARE(scheduledSpy.count(), 1);

    // Redundant enable — no change, no extra signal.
    manager.setAppletInScheduledDestruction(testId, true);
    QVERIFY(manager.appletsInScheduledDestruction().contains(testId));
    QCOMPARE(scheduledSpy.count(), 1);

    // Undo — the item should become visible again.
    manager.setAppletInScheduledDestruction(testId, false);
    QVERIFY(!manager.appletsInScheduledDestruction().contains(testId));
    QVERIFY(appletItem.isVisible());
    QCOMPARE(scheduledSpy.count(), 2);

    // Redundant disable — no change, no extra signal.
    manager.setAppletInScheduledDestruction(testId, false);
    QVERIFY(!manager.appletsInScheduledDestruction().contains(testId));
    QCOMPARE(scheduledSpy.count(), 2);
}

void ContainmentLayoutUnitTest::scheduledDestructionToleratesMissingLayouts()
{
    Latte::Containment::LayoutManager manager;
    QSignalSpy scheduledSpy(&manager, &Latte::Containment::LayoutManager::appletsInScheduledDestructionChanged);

    // No layouts set — appletItem() returns nullptr.
    // The function must not crash and must still track IDs correctly.
    manager.setAppletInScheduledDestruction(7, true);
    QVERIFY(manager.appletsInScheduledDestruction().contains(7));
    QCOMPARE(scheduledSpy.count(), 1);

    manager.setAppletInScheduledDestruction(7, false);
    QVERIFY(!manager.appletsInScheduledDestruction().contains(7));
    QCOMPARE(scheduledSpy.count(), 2);
}

void ContainmentLayoutUnitTest::repairSkipsAppletScheduledForDestruction()
{
    TestConfig config;
    QObject plasmoid;
    plasmoid.setProperty("configuration", QVariant::fromValue(static_cast<QObject *>(&config)));

    QQuickItem applet;
    applet.setProperty("id", 47);
    applet.setProperty("_plasma_graphicObject", QVariant::fromValue(static_cast<QObject *>(&applet)));
    plasmoid.setProperty("applets", QVariant::fromValue(QList<QObject *>{ &applet }));

    RestoreRoot root;
    QQuickItem start;
    QQuickItem main;
    QQuickItem end;
    Latte::Containment::LayoutManager manager;
    manager.setRootItem(&root);
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);
    manager.setPlasmoid(&plasmoid);

    manager.setAppletInScheduledDestruction(47, true);
    QCOMPARE(root.appletItemCreationCount(), 0);

    const bool didRepair = manager.repairAppletContainers();
    QCOMPARE(root.appletItemCreationCount(), 0);
    QVERIFY(!didRepair);
    QVERIFY(main.childItems().isEmpty());
}

void ContainmentLayoutUnitTest::resolveAppletQuickItemStopsAtCyclicPropertyGraph()
{
    QObject first;
    QObject second;
    first.setProperty("applet", QVariant::fromValue(static_cast<QObject *>(&second)));
    second.setProperty("applet", QVariant::fromValue(static_cast<QObject *>(&first)));

    Latte::Containment::LayoutManager manager;
    QVERIFY(!manager.resolveAppletQuickItem(&first));
}

void ContainmentLayoutUnitTest::resolveAppletQuickItemFindsQuickItemThroughPropertyChain()
{
    QObject appletWrapper;
    QObject backendApplet;
    QQuickItem quickItem;
    appletWrapper.setProperty("applet", QVariant::fromValue(static_cast<QObject *>(&backendApplet)));
    backendApplet.setProperty("item", QVariant::fromValue(static_cast<QObject *>(&quickItem)));

    Latte::Containment::LayoutManager manager;
    QCOMPARE(manager.resolveAppletQuickItem(&appletWrapper), static_cast<QObject *>(&quickItem));
}

void ContainmentLayoutUnitTest::restoresAndSavesLegacyJustifyFromPersistedMap_data()
{
    QTest::addColumn<bool>("grouped");
    QTest::newRow("dock") << false;
    QTest::newRow("panel") << true;
}

void ContainmentLayoutUnitTest::restoresAndSavesLegacyJustifyFromPersistedMap()
{
    QFETCH(bool, grouped);
    // This persisted-map fixture exercises production restore/save logic, but
    // deliberately does not claim to cover the Plasma-to-KConfig disk reader.
    TestConfig configuration;
    configuration.insert(QStringLiteral("alignment"), QStringLiteral("Justify"));
    configuration.insert(QStringLiteral("appletOrder"), QStringLiteral("44;-1;46;-1;45"));
    configuration.insert(QStringLiteral("splitterPosition"), 2);
    configuration.insert(QStringLiteral("splitterPosition2"), 4);

    QObject plasmoid;
    plasmoid.setProperty("configuration", QVariant::fromValue(static_cast<QObject *>(&configuration)));

    QQuickItem launcher;
    launcher.setProperty("id", 44);
    launcher.setProperty("_plasma_graphicObject", QVariant::fromValue(static_cast<QObject *>(&launcher)));
    QQuickItem tasks;
    tasks.setProperty("id", 46);
    tasks.setProperty("_plasma_graphicObject", QVariant::fromValue(static_cast<QObject *>(&tasks)));
    QQuickItem trash;
    trash.setProperty("id", 45);
    trash.setProperty("_plasma_graphicObject", QVariant::fromValue(static_cast<QObject *>(&trash)));
    QQuickItem unlistedApplet;
    unlistedApplet.setProperty("id", 47);
    unlistedApplet.setProperty("_plasma_graphicObject", QVariant::fromValue(static_cast<QObject *>(&unlistedApplet)));
    plasmoid.setProperty("applets", QVariant::fromValue(QList<QObject *>{ &unlistedApplet, &trash, &launcher }));

    RestoreRoot root;
    root.setProperty("panelJustifyGroupsEnabled", grouped);
    QQuickItem start;
    QQuickItem main;
    QQuickItem end;
    Latte::Containment::LayoutManager manager;
    manager.setRootItem(&root);
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);
    manager.setPlasmoid(&plasmoid);

    manager.restore();
    QVERIFY(main.childItems().isEmpty());
    QCOMPARE(configuration.value(QStringLiteral("appletOrder")).toString(), QStringLiteral("44;-1;46;-1;45"));

    // Restore as soon as the last applet is ready, leaving the earlier retry
    // queued. It must not rebuild the same containers during the startup delay.
    plasmoid.setProperty("applets", QVariant::fromValue(QList<QObject *>{ &unlistedApplet, &trash, &launcher, &tasks }));
    manager.restore();
    QCOMPARE(root.appletItemCreationCount(), 4);
    QVERIFY(!manager.hasRestoredApplets());

    QTRY_VERIFY(manager.hasRestoredApplets());
    QCOMPARE(root.appletItemCreationCount(), 4);
    QCOMPARE(main.childItems().count(), grouped ? 1 : 4);
    QCOMPARE(start.childItems().count(), grouped ? 1 : 0);
    QCOMPARE(end.childItems().count(), grouped ? 2 : 0);
    QCOMPARE(manager.appletOrder(), (QList<int>{ 44, 46, 45, 47 }));
    QCOMPARE(manager.order(), (QList<int>{ 44, 46, 45, 47 }));
    QCOMPARE(manager.splitterPosition(), 2);
    QCOMPARE(manager.splitterPosition2(), 4);
    QCOMPARE(configuration.value(QStringLiteral("appletOrder")).toString(), QStringLiteral("44;46;45;47"));

    QList<int> restoredAppletIds;
    for (const auto *layout : {&start, &main, &end}) {
        for (QQuickItem *item : layout->childItems()) {
            restoredAppletIds << item->property("backendAppletRef").value<QObject *>()->property("id").toInt();
        }
    }
    QCOMPARE(restoredAppletIds, (QList<int>{ 44, 46, 45, 47 }));

    manager.requestAppletsOrder(QList<int>{ 45, 44, 46 });
    manager.save();

    QCOMPARE(configuration.value(QStringLiteral("appletOrder")).toString(), QStringLiteral("45;44;46;47"));
    QCOMPARE(configuration.value(QStringLiteral("splitterPosition")).toInt(), 2);
    QCOMPARE(configuration.value(QStringLiteral("splitterPosition2")).toInt(), 4);

    if (grouped) {
        manager.movePanelBoundary(0, 4);
        QCOMPARE(start.childItems().count(), 2);
        QVERIFY(main.childItems().isEmpty());
        QCOMPARE(end.childItems().count(), 2);
        QCOMPARE(configuration.value(QStringLiteral("splitterPosition")).toInt(), 3);

        manager.movePanelBoundary(1, 4);
        QCOMPARE(start.childItems().count(), 2);
        QCOMPARE(main.childItems().count(), 2);
        QVERIFY(end.childItems().isEmpty());
        QCOMPARE(configuration.value(QStringLiteral("splitterPosition2")).toInt(), 6);
        QCOMPARE(configuration.value(QStringLiteral("appletOrder")).toString(), QStringLiteral("45;44;46;47"));

        auto *moved = start.childItems().constFirst();
        manager.insertAppletAtSlot(main.childItems().constFirst(), moved, false);
        manager.save();
        QCOMPARE(moved->parentItem(), &main);
        QCOMPARE(manager.order(), (QList<int>{ 44, 46, 45, 47 }));
        QCOMPARE(configuration.value(QStringLiteral("appletOrder")).toString(), QStringLiteral("44;46;45;47"));
        QCOMPARE(configuration.value(QStringLiteral("splitterPosition")).toInt(), 2);
        QCOMPARE(configuration.value(QStringLiteral("splitterPosition2")).toInt(), 6);

        // Closing edit mode rolls back the live preview to the saved order
        // and boundaries, even when the preview entered another group.
        manager.insertAppletAtSlot(start.childItems().constFirst(), moved, true);
        QCOMPARE(moved->parentItem(), &start);
        manager.requestAppletsOrder(manager.order());
        QCOMPARE(moved->parentItem(), &main);
        QCOMPARE(main.childItems().at(1), moved);
        QCOMPARE(manager.order(), (QList<int>{ 44, 46, 45, 47 }));
        QCOMPARE(configuration.value(QStringLiteral("appletOrder")).toString(), QStringLiteral("44;46;45;47"));
        QCOMPARE(configuration.value(QStringLiteral("splitterPosition")).toInt(), 2);
        QCOMPARE(configuration.value(QStringLiteral("splitterPosition2")).toInt(), 6);
    }
}

void ContainmentLayoutUnitTest::retriesOnlyMissingRestoreContainers_data()
{
    QTest::addColumn<int>("failedAppletId");
    QTest::newRow("first") << 10;
    QTest::newRow("middle") << 20;
    QTest::newRow("last") << 30;
}

void ContainmentLayoutUnitTest::retriesOnlyMissingRestoreContainers()
{
    QFETCH(int, failedAppletId);
    TestConfig configuration;
    configuration.insert(QStringLiteral("appletOrder"), QStringLiteral("10;20;30"));
    QObject plasmoid;
    plasmoid.setProperty("configuration", QVariant::fromValue(static_cast<QObject *>(&configuration)));

    QQuickItem firstApplet;
    QQuickItem middleApplet;
    QQuickItem lastApplet;
    firstApplet.setProperty("id", 10);
    middleApplet.setProperty("id", 20);
    lastApplet.setProperty("id", 30);
    const QList<QObject *> applets{&firstApplet, &middleApplet, &lastApplet};
    for (auto *applet : applets) {
        applet->setProperty("_plasma_graphicObject", QVariant::fromValue(applet));
    }
    plasmoid.setProperty("applets", QVariant::fromValue(applets));

    RestoreRoot root;
    root.failOnceForApplet(failedAppletId);
    QQuickItem start;
    QQuickItem main;
    QQuickItem end;
    Latte::Containment::LayoutManager manager;
    manager.setRootItem(&root);
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);
    manager.setPlasmoid(&plasmoid);

    manager.restore();
    QCOMPARE(root.appletItemCreationCount(), 2);
    const auto partialItems = main.childItems();
    QCOMPARE(partialItems.size(), 2);
    QVERIFY(!manager.repairAppletContainers());
    QCOMPARE(root.appletItemCreationCount(), 2);
    QCOMPARE(configuration.value(QStringLiteral("appletOrder")).toString(), QStringLiteral("10;20;30"));

    QTRY_COMPARE(manager.order(), (QList<int>{10, 20, 30}));
    QCOMPARE(root.appletItemCreationCount(), 3);
    const auto completedItems = main.childItems();
    QCOMPARE(completedItems.size(), 3);
    QList<int> completedOrder;
    for (auto *item : completedItems) {
        completedOrder << item->property("backendAppletRef").value<QObject *>()->property("id").toInt();
    }
    QCOMPARE(completedOrder, (QList<int>{10, 20, 30}));
    for (auto *item : partialItems) {
        QVERIFY(completedItems.contains(item));
    }
    QCOMPARE(configuration.value(QStringLiteral("appletOrder")).toString(), QStringLiteral("10;20;30"));
}

void ContainmentLayoutUnitTest::joinsLegacyJustifyLayoutsThroughProductionEntryPoint()
{
    TestConfig config;
    config.insert(QStringLiteral("alignment"), QStringLiteral("Justify"));
    QObject plasmoid;
    plasmoid.setProperty("configuration", QVariant::fromValue(static_cast<QObject *>(&config)));

    RestoreRoot root;
    QQuickItem start;
    QQuickItem main;
    QQuickItem end;
    QQuickItem startApplet;
    QQuickItem mainApplet;
    QQuickItem endApplet;
    startApplet.setParentItem(&start);
    mainApplet.setParentItem(&main);
    endApplet.setParentItem(&end);

    Latte::Containment::LayoutManager manager;
    manager.setRootItem(&root);
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);
    manager.setPlasmoid(&plasmoid);
    manager.addJustifySplittersInMainLayout();

    QVERIFY(start.childItems().isEmpty());
    QVERIFY(end.childItems().isEmpty());
    QCOMPARE(main.childItems(), (QList<QQuickItem *>{ &startApplet, &mainApplet, &endApplet }));
}

void ContainmentLayoutUnitTest::dndSpacerIndexUsesMainLayoutAndSkipsParabolicSpacers()
{
    QQuickItem start;
    QQuickItem main;
    QQuickItem end;
    QQuickItem startApplet;
    QQuickItem firstApplet;
    QQuickItem parabolicSpacer;
    QQuickItem spacer;
    QQuickItem secondApplet;
    startApplet.setParentItem(&start);
    firstApplet.setParentItem(&main);
    parabolicSpacer.setParentItem(&main);
    spacer.setParentItem(&main);
    secondApplet.setParentItem(&main);
    parabolicSpacer.setProperty("isParabolicEdgeSpacer", true);

    Latte::Containment::LayoutManager manager;
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);
    manager.setDndSpacer(&spacer);

    QCOMPARE(manager.dndSpacerIndex(), 1);

    spacer.setParentItem(&start);
    QCOMPARE(manager.dndSpacerIndex(), -1);
}

void ContainmentLayoutUnitTest::insertAtCoordinatesUsesMainLayoutForJustify()
{
    TestConfig configuration;
    configuration.insert(QStringLiteral("alignment"), QStringLiteral("Justify"));
    QObject plasmoid;
    plasmoid.setProperty("formFactor", 0);
    plasmoid.setProperty("configuration", QVariant::fromValue(static_cast<QObject *>(&configuration)));

    QQuickItem root;
    QQuickItem start;
    QQuickItem main;
    QQuickItem end;
    root.setWidth(300);
    root.setHeight(50);
    start.setParentItem(&root);
    start.setWidth(100);
    start.setHeight(50);
    main.setParentItem(&root);
    main.setX(100);
    main.setWidth(100);
    main.setHeight(50);
    end.setParentItem(&root);
    end.setX(200);
    end.setWidth(100);
    end.setHeight(50);

    QQuickItem existingApplet;
    existingApplet.setWidth(30);
    existingApplet.setHeight(50);
    existingApplet.setParentItem(&main);
    QQuickItem draggedItem;

    Latte::Containment::LayoutManager manager;
    manager.setRootItem(&root);
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);
    manager.setPlasmoid(&plasmoid);

    manager.insertAtCoordinates(&draggedItem, 105, 25);

    QCOMPARE(main.childItems(), (QList<QQuickItem *>{ &draggedItem, &existingApplet }));
    QVERIFY(start.childItems().isEmpty());
    QVERIFY(end.childItems().isEmpty());

    QQuickItem fallbackHeadItem;
    manager.insertAtCoordinates(&fallbackHeadItem, 205, 25);

    QCOMPARE(main.childItems().last(), &fallbackHeadItem);
    QVERIFY(end.childItems().isEmpty());
}

void ContainmentLayoutUnitTest::requestAppletsOrderMaintainsSideAppletOrderInJustify()
{
    TestConfig configuration;
    configuration.insert(QStringLiteral("alignment"), QStringLiteral("Justify"));
    QObject plasmoid;
    plasmoid.setProperty("configuration", QVariant::fromValue(static_cast<QObject *>(&configuration)));

    QObject firstBackend;
    firstBackend.setProperty("id", 1);
    QObject mainBackend;
    mainBackend.setProperty("id", 2);
    QObject lastBackend;
    lastBackend.setProperty("id", 3);

    QQuickItem root;
    QQuickItem start;
    QQuickItem main;
    QQuickItem end;
    QQuickItem first;
    first.setProperty("backendAppletRef", QVariant::fromValue(static_cast<QObject *>(&firstBackend)));
    first.setParentItem(&start);
    QQuickItem middle;
    middle.setProperty("backendAppletRef", QVariant::fromValue(static_cast<QObject *>(&mainBackend)));
    middle.setParentItem(&main);
    QQuickItem last;
    last.setProperty("backendAppletRef", QVariant::fromValue(static_cast<QObject *>(&lastBackend)));
    last.setParentItem(&end);

    Latte::Containment::LayoutManager manager;
    manager.setRootItem(&root);
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);
    manager.setPlasmoid(&plasmoid);

    manager.requestAppletsOrder(QList<int>{ 3, 1, 2 });

    QVERIFY(start.childItems().isEmpty());
    QVERIFY(end.childItems().isEmpty());
    QCOMPARE(main.childItems(), (QList<QQuickItem *>{ &last, &first, &middle }));
    QCOMPARE(configuration.value(QStringLiteral("appletOrder")).toString(), QStringLiteral("3;1;2"));
}

void ContainmentLayoutUnitTest::justifyOrderRequestDoesNotReenterSynchronously()
{
    TestConfig configuration;
    configuration.insert(QStringLiteral("alignment"), QStringLiteral("Justify"));
    QObject plasmoid;
    plasmoid.setProperty("configuration", QVariant::fromValue(static_cast<QObject *>(&configuration)));

    QObject firstBackend;
    firstBackend.setProperty("id", 1);
    QObject secondBackend;
    secondBackend.setProperty("id", 2);
    QObject removedBackend;
    removedBackend.setProperty("id", 78);

    QQuickItem root;
    QQuickItem start;
    QQuickItem main;
    QQuickItem end;
    QQuickItem first(&main);
    first.setProperty("backendAppletRef", QVariant::fromValue(static_cast<QObject *>(&firstBackend)));
    QQuickItem second(&main);
    second.setProperty("backendAppletRef", QVariant::fromValue(static_cast<QObject *>(&secondBackend)));
    QQuickItem removed(&main);
    removed.setProperty("backendAppletRef", QVariant::fromValue(static_cast<QObject *>(&removedBackend)));

    Latte::Containment::LayoutManager manager;
    manager.setRootItem(&root);
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);
    manager.setPlasmoid(&plasmoid);

    const QList<int> requestedOrder{1, 2};
    int orderPublications = 0;
    connect(&manager, &Latte::Containment::LayoutManager::orderChanged, &manager, [&]() {
        ++orderPublications;
        if (orderPublications < 10) {
            manager.requestAppletsOrder(requestedOrder);
        }
    });

    manager.requestAppletsOrder(requestedOrder);

    QCOMPARE(orderPublications, 2);
}

void ContainmentLayoutUnitTest::addAppletItemByIndexUsesMainLayoutInJustify()
{
    TestConfig configuration;
    configuration.insert(QStringLiteral("alignment"), QStringLiteral("Justify"));
    QObject plasmoid;
    plasmoid.setProperty("configuration", QVariant::fromValue(static_cast<QObject *>(&configuration)));

    QObject firstBackend;
    firstBackend.setProperty("id", 10);
    QObject lastBackend;
    lastBackend.setProperty("id", 20);
    QObject newBackend;
    newBackend.setProperty("id", 15);

    RestoreRoot root;
    QQuickItem start;
    QQuickItem main;
    QQuickItem end;
    QQuickItem first;
    first.setProperty("backendAppletRef", QVariant::fromValue(static_cast<QObject *>(&firstBackend)));
    first.setParentItem(&main);
    QQuickItem last;
    last.setProperty("backendAppletRef", QVariant::fromValue(static_cast<QObject *>(&lastBackend)));
    last.setParentItem(&main);

    Latte::Containment::LayoutManager manager;
    manager.setRootItem(&root);
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);
    manager.setPlasmoid(&plasmoid);
    manager.requestAppletsOrder(QList<int>{ 10, 20 });

    manager.addAppletItem(&newBackend, 1);

    QCOMPARE(main.childItems().count(), 3);
    QCOMPARE(main.childItems().at(0), &first);
    QCOMPARE(main.childItems().at(2), &last);
    QCOMPARE(main.childItems().at(1)->property("backendAppletRef").value<QObject *>(), static_cast<QObject *>(&newBackend));
    QCOMPARE(configuration.value(QStringLiteral("appletOrder")).toString(), QStringLiteral("10;15;20"));
}



void ContainmentLayoutUnitTest::requestedWidgetInsertionKeepsBoundarySeparatorsAdjacent()
{
    TestConfig configuration;
    QObject plasmoid;
    plasmoid.setProperty("configuration", QVariant::fromValue(static_cast<QObject *>(&configuration)));

    RestoreRoot root;
    QQuickItem start;
    QQuickItem main;
    QQuickItem end;
    QObject leftBackend;
    QObject tasksBackend;
    QObject rightBackend;
    QObject newLeftWidget;
    QObject newRightWidget;
    leftBackend.setProperty("id", 10);
    tasksBackend.setProperty("id", 20);
    rightBackend.setProperty("id", 30);
    newLeftWidget.setProperty("id", 15);
    newRightWidget.setProperty("id", 25);

    QQuickItem leftSeparator(&main);
    QQuickItem tasks(&main);
    QQuickItem rightSeparator(&main);
    leftSeparator.setProperty("pluginName", QStringLiteral("org.kde.latte.separator"));
    tasks.setProperty("pluginName", QStringLiteral("org.kde.latte.plasmoid"));
    rightSeparator.setProperty("pluginName", QStringLiteral("audoban.applet.separator"));
    leftSeparator.setProperty("backendAppletRef", QVariant::fromValue(&leftBackend));
    tasks.setProperty("backendAppletRef", QVariant::fromValue(&tasksBackend));
    rightSeparator.setProperty("backendAppletRef", QVariant::fromValue(&rightBackend));

    Latte::Containment::LayoutManager manager;
    manager.setRootItem(&root);
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);
    manager.setPlasmoid(&plasmoid);
    manager.requestAppletsOrder({10, 20, 30});

    manager.expectAppletInsertionAt(1);
    QCOMPARE(root.addAppletAtRequestedIndex(manager, &newLeftWidget), 1);
    QCOMPARE(configuration.value(QStringLiteral("appletOrder")).toString(), QStringLiteral("15;10;20;30"));

    manager.expectAppletInsertionAt(3);
    QCOMPARE(root.addAppletAtRequestedIndex(manager, &newRightWidget), 3);
    QCOMPARE(configuration.value(QStringLiteral("appletOrder")).toString(), QStringLiteral("15;10;20;30;25"));
}

void ContainmentLayoutUnitTest::insertionRequestIsConsumedOnce()
{
    Latte::Containment::LayoutManager manager;
    Latte::ViewPart::LayoutManagerApiDispatcher dispatcher;
    dispatcher.setObject(&manager);

    QCOMPARE(dispatcher.takeAppletInsertionIndex(), -1);

    dispatcher.expectAppletInsertionAt(3);
    QCOMPARE(dispatcher.takeAppletInsertionIndex(), 3);
    QCOMPARE(dispatcher.takeAppletInsertionIndex(), -1);

    // A second request replaces the first one instead of queueing behind it:
    // the protocol describes the next creation only.
    dispatcher.expectAppletInsertionAt(1);
    dispatcher.expectAppletInsertionAt(5);
    QCOMPARE(dispatcher.takeAppletInsertionIndex(), 5);
    QCOMPARE(dispatcher.takeAppletInsertionIndex(), -1);
}

void ContainmentLayoutUnitTest::droppedInsertionRequestDoesNotDisplaceNextApplet()
{
    TestConfig configuration;
    configuration.insert(QStringLiteral("alignment"), QStringLiteral("Justify"));
    QObject plasmoid;
    plasmoid.setProperty("configuration", QVariant::fromValue(static_cast<QObject *>(&configuration)));

    QObject firstBackend;
    firstBackend.setProperty("id", 10);
    QObject secondBackend;
    secondBackend.setProperty("id", 20);
    QObject lateBackend;
    lateBackend.setProperty("id", 30);
    QObject failedDropBackend;
    failedDropBackend.setProperty("id", 40);

    RestoreRoot root;
    QQuickItem start;
    QQuickItem main;
    QQuickItem end;
    QQuickItem first;
    first.setProperty("backendAppletRef", QVariant::fromValue(static_cast<QObject *>(&firstBackend)));
    first.setParentItem(&main);
    QQuickItem second;
    second.setProperty("backendAppletRef", QVariant::fromValue(static_cast<QObject *>(&secondBackend)));
    second.setParentItem(&main);

    Latte::Containment::LayoutManager manager;
    manager.setRootItem(&root);
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);
    manager.setPlasmoid(&plasmoid);
    manager.requestAppletsOrder(QList<int>{ 10, 20 });

    // A drop registers index 1 but reports no created applet, so the requester
    // drops the request. The next applet must not inherit that stale slot.
    manager.expectAppletInsertionAt(1);
    manager.expectAppletInsertionAt(-1);
    QCOMPARE(manager.takeAppletInsertionIndex(), -1);

    QCOMPARE(root.addAppletAtRequestedIndex(manager, &failedDropBackend), -1);
    QCOMPARE(main.childItems().count(), 3);
    QCOMPARE(main.childItems().last()->property("backendAppletRef").value<QObject *>(), static_cast<QObject *>(&failedDropBackend));

    // A registered request still wins over the default insertion index.
    manager.expectAppletInsertionAt(1);
    QCOMPARE(root.addAppletAtRequestedIndex(manager, &lateBackend), 1);
    QCOMPARE(main.childItems().at(1)->property("backendAppletRef").value<QObject *>(), static_cast<QObject *>(&lateBackend));
    QCOMPARE(configuration.value(QStringLiteral("appletOrder")).toString(), QStringLiteral("10;30;20;40"));
}

void ContainmentLayoutUnitTest::skipSpacerReorderRequestIsConsumedByOneSave()
{
    TestConfig configuration;
    configuration.insert(QStringLiteral("alignment"), QStringLiteral("Justify"));
    QObject plasmoid;
    plasmoid.setProperty("configuration", QVariant::fromValue(static_cast<QObject *>(&configuration)));

    RestoreRoot root;
    QQuickItem start;
    QQuickItem main;
    QQuickItem end;
    // reorderParabolicSpacers() moves these to the layout tail and head, so
    // their positions show whether a save() ran it.
    QQuickItem frontSpacer;
    QQuickItem rearSpacer;
    frontSpacer.setProperty("isParabolicEdgeSpacer", true);
    rearSpacer.setProperty("isParabolicEdgeSpacer", true);
    frontSpacer.setParentItem(&main);
    rearSpacer.setParentItem(&main);
    QQuickItem applet;
    applet.setParentItem(&main);
    main.setProperty("startParabolicSpacer", QVariant::fromValue(static_cast<QQuickItem *>(&frontSpacer)));
    main.setProperty("endParabolicSpacer", QVariant::fromValue(static_cast<QQuickItem *>(&rearSpacer)));

    Latte::Containment::LayoutManager manager;
    manager.setRootItem(&root);
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);
    manager.setPlasmoid(&plasmoid);

    // Without a request the spacers are reordered by the first save().
    manager.save();
    QCOMPARE(main.childItems(), (QList<QQuickItem *>{ &frontSpacer, &applet, &rearSpacer }));
    QCOMPARE(main.childItems().last(), &rearSpacer);

    frontSpacer.setParentItem(&main);
    rearSpacer.setParentItem(&main);
    QQuickItem secondApplet;
    secondApplet.setParentItem(&main);

    // The request suppresses exactly one save(); the next save() reorders again.
    manager.expectSkipSpacerReorderOnce();
    manager.save();
    QCOMPARE(main.childItems().last(), &secondApplet);
    manager.save();
    QCOMPARE(main.childItems().first(), &frontSpacer);
    QCOMPARE(main.childItems().last(), &rearSpacer);
}

namespace {
void
makeLayoutChild(QQuickItem *item, QObject *backend, bool splitter = false)
{
    item->setProperty("isInternalViewSplitter", splitter);
    item->setProperty("isParabolicEdgeSpacer", false);
    if (backend) {
        item->setProperty("backendAppletRef", QVariant::fromValue<QObject *>(backend));
    }
}
}

void
ContainmentLayoutUnitTest::hideAppletItemReclaimsWithoutDestroyingAndShowRestoresForUndo()
{
    Latte::Containment::LayoutManager manager;
    QQuickItem start, main, end;
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);

    QObject backendA, backendB, backendC;
    backendA.setProperty("id", 11);
    backendB.setProperty("id", 22);
    backendC.setProperty("id", 33);

    QQuickItem itemA, itemB, itemC;
    itemA.setParentItem(&main);
    itemB.setParentItem(&main);
    itemC.setParentItem(&main);
    makeLayoutChild(&itemA, &backendA);
    makeLayoutChild(&itemB, &backendB);
    makeLayoutChild(&itemC, &backendC);

    manager.save();
    QCOMPARE(manager.appletOrder(), (QList<int>{ 11, 22, 33 }));

    QPointer<QQuickItem> itemBAlive(&itemB);
    manager.hideAppletItem(&backendB);

    // Early removal hides the container immediately (reclaims Grid slot) WITHOUT
    // destroying/removing it so Plasma Undo can still bring it back.
    QVERIFY(itemBAlive);
    QCOMPARE(itemB.parentItem(), &main);
    QVERIFY(!itemB.isVisible());
    QVERIFY(itemA.isVisible());
    QVERIFY(itemC.isVisible());
    QVERIFY(manager.appletOrder().contains(22));

    manager.showAppletItem(&backendB);
    QVERIFY(itemB.isVisible());
    QCOMPARE(manager.appletOrder(), (QList<int>{ 11, 22, 33 }));
}

void
ContainmentLayoutUnitTest::hideShowAppletItemSkipsSplittersAndInvalidTargets()
{
    Latte::Containment::LayoutManager manager;
    QQuickItem start, main, end;
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);

    QObject backend;
    backend.setProperty("id", 44);
    QQuickItem splitterItem, realItem;
    splitterItem.setParentItem(&main);
    realItem.setParentItem(&main);
    makeLayoutChild(&splitterItem, &backend, true);
    makeLayoutChild(&realItem, &backend, false);

    // Splitter sharing id reference is never hidden; real item is hidden.
    manager.hideAppletItem(&backend);
    QVERIFY(splitterItem.isVisible());
    QVERIFY(!realItem.isVisible());
    manager.showAppletItem(&backend);
    QVERIFY(realItem.isVisible());
    QVERIFY(splitterItem.isVisible());

    // Null backend and unknown id do nothing and do not crash.
    manager.hideAppletItem(nullptr);
    QObject unknownBackend;
    unknownBackend.setProperty("id", 999);
    manager.hideAppletItem(&unknownBackend);
    QVERIFY(realItem.isVisible());

    // Partially missing layouts leave items untouched.
    Latte::Containment::LayoutManager partialManager;
    QQuickItem onlyMain;
    partialManager.setMainLayout(&onlyMain);
    QQuickItem guardedItem(&onlyMain);
    makeLayoutChild(&guardedItem, &backend, false);
    partialManager.hideAppletItem(&backend);
    QVERIFY(guardedItem.isVisible());
}

void
ContainmentLayoutUnitTest::defaultInsertionIndexWithoutBoundariesAppendsToOrder()
{
    Latte::Containment::LayoutManager manager;
    QQuickItem start, main, end;
    manager.setStartLayout(&start);
    manager.setMainLayout(&main);
    manager.setEndLayout(&end);
    QObject a, b;
    a.setProperty("id", 5);
    b.setProperty("id", 6);
    QQuickItem ia, ib;
    ia.setParentItem(&main);
    ib.setParentItem(&main);
    makeLayoutChild(&ia, &a);
    makeLayoutChild(&ib, &b);
    manager.save();
    QCOMPARE(manager.order(), (QList<int>{ 5, 6 }));
    QCOMPARE(manager.defaultInsertionIndex(), 2);
}

QTEST_MAIN(ContainmentLayoutUnitTest)

#include "containmentlayoutunittest.moc"
