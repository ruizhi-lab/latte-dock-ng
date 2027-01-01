/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong <ruizhi.zhong88@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "factory.h"
#include "importer.h"
#include "../app/view/settings/dockpresetdefaults.h"

#include <KArchive/KZip>
#include <KConfig>
#include <KConfigGroup>
#include <KConfigLoader>
#include <KDeclarative/ConfigPropertyMap>
#include <KDirWatch>
#include <KPluginMetaData>
#include <kconfigsync.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QTest>

namespace {
QStringList s_standardPaths;

QByteArray indicatorMetadata(const QString &pluginId,
                             const QString &category = QStringLiteral("Latte Indicator"),
                             const QString &mainScript = QStringLiteral("ui/main.qml"))
{
    return QStringLiteral(R"({
    "KPlugin": {
        "Category": "%1",
        "Id": "%2",
        "Name": "Test Indicator",
        "ServiceTypes": ["Latte/Indicator"]
    },
    "X-Latte-MainScript": "%3",
    "X-Plasma-API": "declarativeappletscript"
})").arg(category, pluginId, mainScript).toUtf8();
}

QString writeFile(const QString &path, const QByteArray &contents)
{
    QDir().mkpath(QFileInfo(path).absolutePath());

    QFile file(path);

    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return QString();
    }

    file.write(contents);
    return path;
}

QString createIndicatorArchive(const QString &archivePath, const QString &rootDirectory, const QString &pluginId)
{
    KZip archive(archivePath);

    if (!archive.open(QIODevice::WriteOnly)) {
        return QString();
    }

    archive.writeFile(rootDirectory + QStringLiteral("/metadata.json"), indicatorMetadata(pluginId));
    archive.writeFile(rootDirectory + QStringLiteral("/package/ui/main.qml"), QByteArray("import QtQml 2.15\nQtObject {}\n"));
    archive.close();
    return archivePath;
}

bool writeIndicatorPackage(const QString &directory, const QString &pluginId)
{
    return !writeFile(directory + QStringLiteral("/metadata.json"), indicatorMetadata(pluginId)).isEmpty()
        && !writeFile(directory + QStringLiteral("/package/ui/main.qml"), QByteArray("import QtQml\nQtObject {}\n")).isEmpty();
}

//! Factory treats packages under QDir::homePath() as user-local overrides.
class HomeGuard
{
public:
    explicit HomeGuard(const QString &home)
        : m_previous(qgetenv("HOME"))
    {
        qputenv("HOME", home.toLocal8Bit());
    }

    ~HomeGuard()
    {
        qputenv("HOME", m_previous);
    }

private:
    QByteArray m_previous;
};
}

namespace Latte {
namespace Layouts {
QStringList Importer::standardPaths(bool localfirst)
{
    Q_UNUSED(localfirst)

    return s_standardPaths;
}
}
}

class IndicatorUnitTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void dockPresetDefaultsRestoreEditorOptionsButPreserveContents();
    void metadataFileAbsolutePathPrefersJson();
    void metadataValidationRequiresIndicatorCategoryAndMainScript();
    void importIndicatorFileInstallsZipIntoIsolatedDataPath();
    void importIndicatorFileRejectsInvalidArchive();
    void importIndicatorFileRejectsInvalidMetadata();
    void importIndicatorFileReportsUpdatedStateForExistingIndicator();
    void indicatorConfigurationMapWritesConfigToGroupOnModification();
    void factoryFallsBackToRemainingCopyWhenOverrideIsRemoved();
    void factoryForgetsCustomIndicatorWithoutAnotherCopy();
    void factoryBuiltInIndicatorsAreNotCustom();
};

void
IndicatorUnitTest::dockPresetDefaultsRestoreEditorOptionsButPreserveContents()
{
    const QString dockXml = QFINDTESTDATA("../containment/package/contents/config/main.xml");
    const QString taskXml = QFINDTESTDATA("../plasmoid/package/contents/config/main.xml");
    const QString presetPath = QFINDTESTDATA("../shell/package/contents/templates/Default Dock.view.latte");
    QVERIFY(!dockXml.isEmpty());
    QVERIFY(!taskXml.isEmpty());
    QVERIFY(!presetPath.isEmpty());
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    KConfig config(temp.filePath(QStringLiteral("dockrc")), KConfig::SimpleConfig);
    KConfig preset(presetPath, KConfig::SimpleConfig);
    const auto presetDock = preset.group(QStringLiteral("Containments")).group(QStringLiteral("1"));
    const auto base = presetDock.group(QStringLiteral("General"));
    const auto styles = preset.group(QStringLiteral("DockPresets"));
    QFile dockFile(dockXml);
    KConfigLoader dockLoader(config.group(QStringLiteral("Dock")), &dockFile);
    KConfigPropertyMap dockMap(&dockLoader);
    const QStringList presetOptions = Latte::ViewPart::Config::DockPreset::switchKeys();
    for (int style : { 0, 1 }) {
        dockMap.insert(QStringLiteral("dockStyle"), style);
        for (const QString &key : presetOptions) {
            dockMap.insert(key, 1 - style);
        }
        dockMap.insert(QStringLiteral("iconSize"), 120);
        dockMap.insert(QStringLiteral("customBackgroundColorEnabled"), true);
        dockMap.insert(QStringLiteral("titleTooltips"), false);
        dockMap.insert(QStringLiteral("panelShadows"), style == 1);
        dockMap.insert(QStringLiteral("appletOrder"), QStringLiteral("42;2;8"));
        dockMap.insert(QStringLiteral("splitterPosition"), 2);
        QSignalSpy changes(&dockMap, &QQmlPropertyMap::valueChanged);
        QVERIFY(Latte::ViewPart::Config::DockPreset::restoreDockAppearanceAndBehavior(&dockLoader, &dockMap, base, styles));
        QVERIFY(!changes.isEmpty());
        QCOMPARE(dockMap.value(QStringLiteral("dockStyle")).toInt(), style);
        for (const QString &key : presetOptions) {
            QCOMPARE(dockMap.value(key).toInt(), style);
        }
        QCOMPARE(dockMap.value(QStringLiteral("panelSize")).toInt(), style == 0 ? 6 : 100);
        QCOMPARE(dockMap.value(QStringLiteral("appletOrder")).toString(), QStringLiteral("42;2;8"));
        QCOMPARE(dockMap.value(QStringLiteral("splitterPosition")).toInt(), 2);
        QCOMPARE(dockMap.value(QStringLiteral("iconSize")).toInt(), 64);
        QCOMPARE(dockMap.value(QStringLiteral("shadows")).toInt(), 2);
        QCOMPARE(dockMap.value(QStringLiteral("zoomLevel")).toInt(), style == 0 ? 10 : 17); // Style presets override shipped base zoomLevel=17.
        QCOMPARE(dockMap.value(QStringLiteral("customBackgroundColorEnabled")).toBool(), false);
        QCOMPARE(dockMap.value(QStringLiteral("titleTooltips")).toBool(), true);
        QCOMPARE(dockMap.value(QStringLiteral("panelShadows")).toBool(), style == 0);
        const auto notifications = changes.count();
        QVERIFY(Latte::ViewPart::Config::DockPreset::restoreDockAppearanceAndBehavior(&dockLoader, &dockMap, base, styles));
        QCOMPARE(changes.count(), notifications);
        for (const QString &key : Latte::ViewPart::Config::DockPreset::dockKeys()) {
            QVERIFY2(dockLoader.findItemByName(key), qPrintable(key));
        }
    }
    using namespace Latte::ViewPart::Config;
    QVERIFY(DockPreset::isModernStyleLabel(1));
    QVERIFY(DockPreset::isModernStyleLabel(QStringLiteral("Modern")));
    QVERIFY(!DockPreset::isModernStyleLabel(2));
    QVERIFY(!DockPreset::isModernStyleLabel(QStringLiteral("Custom")));
    QVERIFY(DockPreset::resolveStyleOption(-1, QStringLiteral("Modern")));
    QVERIFY(!DockPreset::resolveStyleOption(-1, 2));
    QVERIFY(DockPreset::resolveStyleOption(1, 0));
    QVERIFY(!DockPreset::resolveStyleOption(0, QStringLiteral("Modern")));

    const QVariantMap dockTable = DockPreset::stylePresetTable(&dockLoader, styles, false, 64);
    const QVariantMap classicPreset = dockTable.value(QStringLiteral("Classic")).toMap();
    const QVariantMap modernPreset = dockTable.value(QStringLiteral("Modern")).toMap();
    const QVariantMap classicVals = classicPreset.value(QStringLiteral("values")).toMap();
    const QVariantMap modernVals = modernPreset.value(QStringLiteral("values")).toMap();
    QCOMPARE(classicVals.value(QStringLiteral("panelSize")).toInt(), 6);
    QCOMPARE(classicVals.value(QStringLiteral("screenEdgeMargin")).toInt(), -1);
    QCOMPARE(classicVals.value(QStringLiteral("zoomLevel")).toInt(), 10);
    QCOMPARE(modernVals.value(QStringLiteral("panelSize")).toInt(), 100);
    QCOMPARE(modernVals.value(QStringLiteral("zoomLevel")).toInt(), 17);
    QCOMPARE(classicVals.value(QStringLiteral("panelShadows")).toBool(), true);
    QCOMPARE(modernVals.value(QStringLiteral("panelShadows")).toBool(), false);
    const QStringList classicCmp = classicPreset.value(QStringLiteral("compareKeys")).toStringList();
    const QStringList modernCmp = modernPreset.value(QStringLiteral("compareKeys")).toStringList();
    QVERIFY(classicCmp.contains(QStringLiteral("screenEdgeMargin")));
    QVERIFY(classicCmp.contains(QStringLiteral("panelSize")));
    QVERIFY(!modernCmp.contains(QStringLiteral("panelSize")));
    QVERIFY(dockTable.value(QStringLiteral("trackKeys")).toStringList().contains(QStringLiteral("screenEdgeMargin")));
    const QVariantMap panelTable = DockPreset::stylePresetTable(&dockLoader, styles, true, 200);
    const QVariantMap panelClassicVals = panelTable.value(QStringLiteral("Classic")).toMap().value(QStringLiteral("values")).toMap();
    QCOMPARE(panelClassicVals.value(QStringLiteral("panelSize")).toInt(), 100);
    QCOMPARE(panelClassicVals.value(QStringLiteral("iconSize")).toInt(), 64);

    QFile taskFile(taskXml);
    KConfigLoader taskLoader(config.group(QStringLiteral("Tasks")), &taskFile);
    KConfigPropertyMap taskMap(&taskLoader);
    const QStringList launchers{ QStringLiteral("applications:org.kde.konsole.desktop") };
    taskMap.insert(QStringLiteral("launchers59"), launchers);
    taskMap.insert(QStringLiteral("launchersGroup"), 2);
    taskMap.insert(QStringLiteral("hideAllTasks"), true);
    QVERIFY(
      Latte::ViewPart::Config::DockPreset::restore(&taskLoader,
                                                   &taskMap,
                                                   Latte::ViewPart::Config::DockPreset::taskKeys(),
                                                   presetDock.group(QStringLiteral("Applets")).group(QStringLiteral("2")).group(QStringLiteral("Configuration")).group(QStringLiteral("General"))));
    QCOMPARE(taskMap.value(QStringLiteral("launchers59")).toStringList(), launchers);
    QCOMPARE(taskMap.value(QStringLiteral("launchersGroup")).toInt(), 0);
    QCOMPARE(taskMap.value(QStringLiteral("hideAllTasks")).toBool(), false);
    for (const QString &key : Latte::ViewPart::Config::DockPreset::taskKeys()) {
        QVERIFY2(taskLoader.findItemByName(key), qPrintable(key));
    }
    dockMap.insert(QStringLiteral("titleTooltips"), false);
    QVERIFY(Latte::ViewPart::Config::DockPreset::restore(&dockLoader, &dockMap,
        {QStringLiteral("titleTooltips")}, KConfigGroup()));
    QCOMPARE(dockMap.value(QStringLiteral("titleTooltips")).toBool(), true);
    QVERIFY(!Latte::ViewPart::Config::DockPreset::restore(nullptr, &taskMap, {}, KConfigGroup()));
}

void IndicatorUnitTest::factoryBuiltInIndicatorsAreNotCustom()
{
    // Factory::isCustomType() decides which indicators the settings UI lists as
    // user-installed. The three built-in ids must never be listed as custom,
    // and any other id must be; the comparison list lives in factory.cpp.
    Latte::Indicator::Factory factory(nullptr);
    QVERIFY(!factory.isCustomType(QStringLiteral("org.kde.latte.default")));
    QVERIFY(!factory.isCustomType(QStringLiteral("org.kde.latte.plasma")));
    QVERIFY(!factory.isCustomType(QStringLiteral("org.kde.latte.plasmatabstyle")));
    QVERIFY(factory.isCustomType(QStringLiteral("org.example.custom")));
}

void IndicatorUnitTest::metadataFileAbsolutePathPrefersJson()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    QCOMPARE(Latte::Indicator::Factory::metadataFileAbsolutePath(dir.path()), QString());

    const QString desktopPath = writeFile(dir.path() + QStringLiteral("/metadata.desktop"), QByteArray("[Desktop Entry]\nName=Legacy\n"));
    QVERIFY(!desktopPath.isEmpty());
    QCOMPARE(Latte::Indicator::Factory::metadataFileAbsolutePath(dir.path()), desktopPath);

    const QString jsonPath = writeFile(dir.path() + QStringLiteral("/metadata.json"), indicatorMetadata(QStringLiteral("org.kde.latte.test")));
    QVERIFY(!jsonPath.isEmpty());
    QCOMPARE(Latte::Indicator::Factory::metadataFileAbsolutePath(dir.path()), jsonPath);
}

void IndicatorUnitTest::metadataValidationRequiresIndicatorCategoryAndMainScript()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    QString validPath = writeFile(dir.path() + QStringLiteral("/valid.json"), indicatorMetadata(QStringLiteral("org.kde.latte.valid")));
    KPluginMetaData validMetadata = KPluginMetaData::fromJsonFile(validPath);
    QVERIFY(Latte::Indicator::Factory::metadataAreValid(validMetadata));

    QString wrongCategoryPath = writeFile(dir.path() + QStringLiteral("/wrongcategory.json"),
                                          indicatorMetadata(QStringLiteral("org.kde.latte.wrongcategory"), QStringLiteral("Other")));
    KPluginMetaData wrongCategory = KPluginMetaData::fromJsonFile(wrongCategoryPath);
    QVERIFY(!Latte::Indicator::Factory::metadataAreValid(wrongCategory));

    QString missingScriptPath = writeFile(dir.path() + QStringLiteral("/missingscript.json"),
                                          indicatorMetadata(QStringLiteral("org.kde.latte.missingscript"), QStringLiteral("Latte Indicator"), QString()));
    KPluginMetaData missingScript = KPluginMetaData::fromJsonFile(missingScriptPath);
    QVERIFY(!Latte::Indicator::Factory::metadataAreValid(missingScript));
}

void IndicatorUnitTest::importIndicatorFileInstallsZipIntoIsolatedDataPath()
{
    QTemporaryDir dataRoot;
    QVERIFY(dataRoot.isValid());
    QVERIFY(QDir(dataRoot.path()).mkpath(QStringLiteral("latte/indicators")));

    s_standardPaths = {dataRoot.path()};

    QTemporaryDir archiveRoot;
    QVERIFY(archiveRoot.isValid());

    const QString pluginId = QStringLiteral("org.kde.latte.testimport");
    const QString archivePath = createIndicatorArchive(archiveRoot.path() + QStringLiteral("/indicator.zip"),
                                QStringLiteral("testimport"),
                                pluginId);
    QVERIFY(!archivePath.isEmpty());

    QCOMPARE(static_cast<int>(Latte::Indicator::Factory::importIndicatorFile(archivePath)),
             static_cast<int>(Latte::ImportExport::InstalledState));

    const QString installPath = dataRoot.path() + QStringLiteral("/latte/indicators/") + pluginId;
    QVERIFY(QFileInfo::exists(installPath + QStringLiteral("/metadata.json")));
    QVERIFY(QFileInfo::exists(installPath + QStringLiteral("/package/ui/main.qml")));
}

void IndicatorUnitTest::importIndicatorFileRejectsInvalidArchive()
{
    QTemporaryDir dataRoot;
    QVERIFY(dataRoot.isValid());
    s_standardPaths = {dataRoot.path()};

    QTemporaryDir archiveRoot;
    QVERIFY(archiveRoot.isValid());

    const QString invalidArchive = writeFile(archiveRoot.path() + QStringLiteral("/indicator.zip"), QByteArray("not an archive"));
    QVERIFY(!invalidArchive.isEmpty());

    QCOMPARE(static_cast<int>(Latte::Indicator::Factory::importIndicatorFile(invalidArchive)),
             static_cast<int>(Latte::ImportExport::FailedState));
}

void IndicatorUnitTest::importIndicatorFileRejectsInvalidMetadata()
{
    QTemporaryDir dataRoot;
    QVERIFY(dataRoot.isValid());
    QVERIFY(QDir(dataRoot.path()).mkpath(QStringLiteral("latte/indicators")));
    s_standardPaths = {dataRoot.path()};

    QTemporaryDir archiveRoot;
    QVERIFY(archiveRoot.isValid());

    const QString pluginId = QStringLiteral("org.kde.latte.invalidimport");
    const QString archivePath = archiveRoot.path() + QStringLiteral("/invalid-indicator.zip");

    KZip archive(archivePath);
    QVERIFY(archive.open(QIODevice::WriteOnly));
    archive.writeFile(QStringLiteral("invalid/metadata.json"), indicatorMetadata(pluginId, QStringLiteral("Other")));
    archive.writeFile(QStringLiteral("invalid/package/ui/main.qml"), QByteArray("import QtQml 2.15\nQtObject {}\n"));
    archive.close();

    QCOMPARE(static_cast<int>(Latte::Indicator::Factory::importIndicatorFile(archivePath)),
             static_cast<int>(Latte::ImportExport::FailedState));
    QVERIFY(!QFileInfo::exists(dataRoot.path() + QStringLiteral("/latte/indicators/") + pluginId));
}

void IndicatorUnitTest::importIndicatorFileReportsUpdatedStateForExistingIndicator()
{
    QTemporaryDir dataRoot;
    QVERIFY(dataRoot.isValid());
    QVERIFY(QDir(dataRoot.path()).mkpath(QStringLiteral("latte/indicators")));

    s_standardPaths = {dataRoot.path()};

    const QString pluginId = QStringLiteral("org.kde.latte.updateimport");
    const QString installPath = dataRoot.path() + QStringLiteral("/latte/indicators/") + pluginId;
    QVERIFY(QDir().mkpath(installPath));
    QVERIFY(!writeFile(installPath + QStringLiteral("/stale.txt"), QByteArray("old")).isEmpty());

    QTemporaryDir archiveRoot;
    QVERIFY(archiveRoot.isValid());

    const QString archivePath = createIndicatorArchive(archiveRoot.path() + QStringLiteral("/indicator.zip"),
                                QStringLiteral("updateimport"),
                                pluginId);
    QVERIFY(!archivePath.isEmpty());

    QCOMPARE(static_cast<int>(Latte::Indicator::Factory::importIndicatorFile(archivePath)),
             static_cast<int>(Latte::ImportExport::UpdatedState));
    QVERIFY(!QFileInfo::exists(installPath + QStringLiteral("/stale.txt")));
    QVERIFY(QFileInfo::exists(installPath + QStringLiteral("/package/ui/main.qml")));
}

void IndicatorUnitTest::indicatorConfigurationMapWritesConfigToGroupOnModification()
{
    QTemporaryFile configFile;
    QVERIFY(configFile.open());
    const QString configPath = configFile.fileName();
    configFile.close();

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString xmlPath = writeFile(tempDir.path() + QStringLiteral("/main.xml"), QByteArray(R"(<?xml version="1.0" encoding="UTF-8"?>
<kcfg xmlns="http://www.kde.org/standards/kcfg/1.0">
  <kcfgfile name=""/>
  <group name="General">
    <entry name="size" type="Double">
       <default>0.10</default>
    </entry>
    <entry name="glowEnabled" type="Bool">
       <default>false</default>
    </entry>
  </group>
</kcfg>)"));
    QVERIFY(!xmlPath.isEmpty());

    // Session 1: configure new values and verify writeConfig() commits them to disk
    {
        KConfig config(configPath, KConfig::SimpleConfig);
        KConfigGroup indicatorGroup = config.group(QStringLiteral("Containments")).group(QStringLiteral("1")).group(QStringLiteral("Indicator"));
        KConfigGroup pluginGroup = indicatorGroup.group(QStringLiteral("org.kde.latte.default"));

        QFile xmlFile(xmlPath);
        auto *loader = new KConfigLoader(pluginGroup, &xmlFile, this);
        auto *map = new KDeclarative::ConfigPropertyMap(loader, this);

        QCOMPARE(map->value(QStringLiteral("size")).toDouble(), 0.10);
        map->insert(QStringLiteral("size"), 0.35);
        map->insert(QStringLiteral("glowEnabled"), true);

        // writeConfig() is required in KF6 to commit in-memory skeleton properties to KConfigGroup
        map->writeConfig();
        Latte::syncConfig(indicatorGroup);
    }

    // Session 2: reload from disk and verify values were preserved across sessions
    {
        KConfig config(configPath, KConfig::SimpleConfig);
        KConfigGroup indicatorGroup = config.group(QStringLiteral("Containments")).group(QStringLiteral("1")).group(QStringLiteral("Indicator"));
        KConfigGroup pluginGroup = indicatorGroup.group(QStringLiteral("org.kde.latte.default"));

        QFile xmlFile(xmlPath);
        auto *loader = new KConfigLoader(pluginGroup, &xmlFile, this);
        auto *map = new KDeclarative::ConfigPropertyMap(loader, this);

        QCOMPARE(map->value(QStringLiteral("size")).toDouble(), 0.35);
        QCOMPARE(map->value(QStringLiteral("glowEnabled")).toBool(), true);
    }
}

void IndicatorUnitTest::factoryFallsBackToRemainingCopyWhenOverrideIsRemoved()
{
    QTemporaryDir home;
    QTemporaryDir system;
    QVERIFY(home.isValid());
    QVERIFY(system.isValid());
    const HomeGuard homeGuard(home.path());

    // Latte's own indicator is installed in a directory named "default", so
    // the directory name is not the plugin id.
    const QString pluginId = QStringLiteral("org.kde.latte.default");
    const QString localDir = home.path() + QStringLiteral("/data/latte/indicators/default");
    const QString systemDir = system.path() + QStringLiteral("/latte/indicators/default");
    QVERIFY(writeIndicatorPackage(localDir, pluginId));
    QVERIFY(writeIndicatorPackage(systemDir, pluginId));
    s_standardPaths = {home.path() + QStringLiteral("/data"), system.path()};

    Latte::Indicator::Factory factory(nullptr);
    QCOMPARE(QFileInfo(factory.metadata(pluginId).fileName()).absolutePath(), localDir);

    QTest::failOnWarning(QRegularExpression(QStringLiteral("Indicator removal list mismatch")));
    QVERIFY(QDir(localDir).removeRecursively());
    Q_EMIT KDirWatch::self()->deleted(localDir);

    QVERIFY(factory.pluginExists(pluginId));
    QCOMPARE(QFileInfo(factory.metadata(pluginId).fileName()).absolutePath(), systemDir);
    QCOMPARE(factory.uiPath(pluginId), systemDir + QStringLiteral("/package/ui"));
}

void IndicatorUnitTest::factoryForgetsCustomIndicatorWithoutAnotherCopy()
{
    QTemporaryDir home;
    QVERIFY(home.isValid());
    const HomeGuard homeGuard(home.path());

    const QString pluginId = QStringLiteral("org.kde.latte.testremoval");
    const QString localDir = home.path() + QStringLiteral("/data/latte/indicators/") + pluginId;
    QVERIFY(writeIndicatorPackage(localDir, pluginId));
    s_standardPaths = {home.path() + QStringLiteral("/data")};

    Latte::Indicator::Factory factory(nullptr);
    QVERIFY(factory.customPluginIds().contains(pluginId));
    QVERIFY(factory.customLocalPluginIds().contains(pluginId));

    QSignalSpy removed(&factory, &Latte::Indicator::Factory::indicatorRemoved);
    QVERIFY(QDir(localDir).removeRecursively());
    Q_EMIT KDirWatch::self()->deleted(localDir);

    QVERIFY(!factory.pluginExists(pluginId));
    QVERIFY(!factory.customPluginIds().contains(pluginId));
    QVERIFY(!factory.customLocalPluginIds().contains(pluginId));
    QVERIFY(removed.wait(3000));
    QCOMPARE(removed.first().first().toString(), pluginId);
}

QTEST_MAIN(IndicatorUnitTest)

#include "indicatorunittest.moc"
