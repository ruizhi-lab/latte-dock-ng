/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong <ruizhi.zhong88@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <KConfigGroup>
#include <KSharedConfig>
#include <kconfigsync.h>

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include "../app/layouts/uniquelayoutname.h"

// Tests the production layout-name helper and legacy importer utility copies.

namespace ImporterLogic {

enum FileVersion { Unknown = -1, LayoutV2 = 2, ConfigV2 = 3 };

QString nameOfConfigFile(const QString &fileName)
{
    int lastSlash = fileName.lastIndexOf(QLatin1Char('/'));
    QString temp = fileName;
    QString layoutName = temp.remove(0, lastSlash + 1);
    int ext = layoutName.lastIndexOf(QStringLiteral(".latterc"));
    return (ext >= 0) ? layoutName.remove(ext, 8) : layoutName;
}

FileVersion fileVersion(const QString &file, KSharedConfig::Ptr config = {})
{
    auto cfg = config ? config : KSharedConfig::openConfig(file);

    if (!QFile::exists(file))
        return Unknown;

    if (file.endsWith(QStringLiteral(".layout.latte"))) {
        KConfigGroup lg(cfg, QStringLiteral("LayoutSettings"));
        int v = lg.readEntry(QStringLiteral("version"), 1);
        return (v == 2) ? LayoutV2 : Unknown;
    }

    if (file.endsWith(QStringLiteral(".latterc"))) {
        KConfigGroup lg(cfg, QStringLiteral("LayoutSettings"));
        int v = lg.readEntry(QStringLiteral("version"), 1);
        return (v == 2) ? ConfigV2 : Unknown;
    }

    return Unknown;
}

QString layoutUserFilePath(const QString &layoutName)
{
    return layoutName.isEmpty() ? QString()
           : QStringLiteral("/tmp/latte-test/latte/") + layoutName + QStringLiteral(".layout.latte");
}

} // namespace ImporterLogic

class ImporterLogicTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void nameStripsPathAndExtension();
    void nameWithNoExtensionPreserved();
    void nameFromEmptyString();

    void unknownFileTypeForNonexistent();
    void layoutV2Recognized();
    void layoutV1IsUnknown();

    void userFilePathEndsWithExtension();
    void emptyNameProducesEmptyPath();
    void uniqueLayoutNameUsesAvailableFileSuffix();
    void uniqueLayoutNameStripsExistingNumericSuffix();
    void legacyTemplatesPreserveViewsGroupsAndTray();
    void originalLegacyFixturesKeepUnsupportedWidgetData();
};

void ImporterLogicTest::nameStripsPathAndExtension()
{
    QCOMPARE(ImporterLogic::nameOfConfigFile(QStringLiteral("/home/user/myconfig.latterc")),
             QStringLiteral("myconfig"));
    QCOMPARE(ImporterLogic::nameOfConfigFile(QStringLiteral("dock.latterc")),
             QStringLiteral("dock"));
}

void ImporterLogicTest::nameWithNoExtensionPreserved()
{
    QCOMPARE(ImporterLogic::nameOfConfigFile(QStringLiteral("/path/justname")),
             QStringLiteral("justname"));
}

void ImporterLogicTest::nameFromEmptyString()
{
    QCOMPARE(ImporterLogic::nameOfConfigFile(QString()), QString());
}

void ImporterLogicTest::unknownFileTypeForNonexistent()
{
    QCOMPARE(ImporterLogic::fileVersion(QStringLiteral("/nonexistent.layout.latte")),
             ImporterLogic::Unknown);
}

void ImporterLogicTest::layoutV2Recognized()
{
    QTemporaryDir dir;
    const QString path = dir.path() + QStringLiteral("/v2.layout.latte");
    auto cfg = KSharedConfig::openConfig(path);
    KConfigGroup(cfg, QStringLiteral("LayoutSettings")).writeEntry(QStringLiteral("version"), 2);
    Latte::syncConfig(*cfg);
    QCOMPARE(ImporterLogic::fileVersion(path, cfg), ImporterLogic::LayoutV2);
}

void ImporterLogicTest::layoutV1IsUnknown()
{
    QTemporaryDir dir;
    const QString path = dir.path() + QStringLiteral("/v1.layout.latte");
    auto cfg = KSharedConfig::openConfig(path);
    KConfigGroup(cfg, QStringLiteral("LayoutSettings")).writeEntry(QStringLiteral("version"), 1);
    Latte::syncConfig(*cfg);
    QCOMPARE(ImporterLogic::fileVersion(path, cfg), ImporterLogic::Unknown);
}

void ImporterLogicTest::userFilePathEndsWithExtension()
{
    const QString path = ImporterLogic::layoutUserFilePath(QStringLiteral("MyDock"));
    QVERIFY(path.endsWith(QStringLiteral("/MyDock.layout.latte")));
}

void ImporterLogicTest::emptyNameProducesEmptyPath()
{
    QVERIFY(ImporterLogic::layoutUserFilePath(QString()).isEmpty());
}

void ImporterLogicTest::uniqueLayoutNameUsesAvailableFileSuffix()
{
    QTemporaryDir layoutDir;
    QVERIFY(layoutDir.isValid());

    const auto createLayout = [&layoutDir](const QString &name) {
        QFile file(layoutDir.filePath(name + QStringLiteral(".layout.latte")));
        return file.open(QFile::WriteOnly);
    };

    QVERIFY(createLayout(QStringLiteral("Work")));
    QVERIFY(createLayout(QStringLiteral("Work - 2")));

    const auto layoutExists = [&layoutDir](const QString &name) {
        return QFile::exists(layoutDir.filePath(name + QStringLiteral(".layout.latte")));
    };

    const QString name = Latte::Layouts::Private::uniqueLayoutName(QStringLiteral("Work"), layoutExists);

    QCOMPARE(name, QStringLiteral("Work - 3"));
    QVERIFY(!layoutExists(name));
}

void ImporterLogicTest::uniqueLayoutNameStripsExistingNumericSuffix()
{
    QTemporaryDir layoutDir;
    QVERIFY(layoutDir.isValid());

    QFile file(layoutDir.filePath(QStringLiteral("Work - 2.layout.latte")));
    QVERIFY(file.open(QFile::WriteOnly));

    const auto layoutExists = [&layoutDir](const QString &name) {
        return QFile::exists(layoutDir.filePath(name + QStringLiteral(".layout.latte")));
    };

    const QString name = Latte::Layouts::Private::uniqueLayoutName(QStringLiteral("Work - 2"), layoutExists);

    QCOMPARE(name, QStringLiteral("Work"));
    QVERIFY(!layoutExists(name));
}

void
ImporterLogicTest::legacyTemplatesPreserveViewsGroupsAndTray()
{
    const auto containment = [](const QString &name, const QString &id) {
        const QString path = QStringLiteral(LATTE_SOURCE_DIR "/shell/package/contents/templates/%1.layout.latte").arg(name);
        auto config = KSharedConfig::openConfig(path);
        return KConfigGroup(config, QStringLiteral("Containments")).group(id);
    };
    const auto general = [](KConfigGroup containment) { return containment.group(QStringLiteral("General")); };

    const auto plasma = containment(QStringLiteral("Plasma"), QStringLiteral("1"));
    QCOMPARE(plasma.readEntry(QStringLiteral("name"), QString()), QStringLiteral("Plasma Panel"));
    QCOMPARE(plasma.readEntry(QStringLiteral("viewType"), -1), 1);
    QVERIFY(general(plasma).readEntry(QStringLiteral("panelBehaviorEnabled"), false));
    QCOMPARE(general(plasma).readEntry(QStringLiteral("appletOrder"), QString()), QStringLiteral("4;57;3;5"));
    QCOMPARE(general(plasma).readEntry(QStringLiteral("splitterPosition"), -1), 3);
    QCOMPARE(general(plasma).readEntry(QStringLiteral("splitterPosition2"), -1), 4);
    QCOMPARE(plasma.group(QStringLiteral("Applets")).group(QStringLiteral("5")).group(QStringLiteral("Configuration")).readEntry(QStringLiteral("SystrayContainmentId"), -1), 6);

    const auto unityDock = containment(QStringLiteral("Unity"), QStringLiteral("1"));
    QCOMPARE(unityDock.readEntry(QStringLiteral("viewType"), -1), 0);
    const auto unityPanel = containment(QStringLiteral("Unity"), QStringLiteral("4"));
    QCOMPARE(unityPanel.readEntry(QStringLiteral("name"), QString()), QStringLiteral("Unity Panel"));
    QCOMPARE(unityPanel.readEntry(QStringLiteral("viewType"), -1), 1);
    QVERIFY(general(unityPanel).readEntry(QStringLiteral("panelBehaviorEnabled"), false));
    QCOMPARE(general(unityPanel).readEntry(QStringLiteral("appletOrder"), QString()), QStringLiteral("8;25;10"));
    QCOMPARE(general(unityPanel).readEntry(QStringLiteral("splitterPosition"), -1), 2);
    QCOMPARE(general(unityPanel).readEntry(QStringLiteral("splitterPosition2"), -1), 3);
    QCOMPARE(unityPanel.group(QStringLiteral("Applets")).group(QStringLiteral("10")).group(QStringLiteral("Configuration")).readEntry(QStringLiteral("SystrayContainmentId"), -1), 11);

    const auto extendedDock = containment(QStringLiteral("Extended"), QStringLiteral("1"));
    QCOMPARE(extendedDock.readEntry(QStringLiteral("name"), QString()), QStringLiteral("Extended Dock"));
    QCOMPARE(extendedDock.readEntry(QStringLiteral("viewType"), -1), 0);
    const auto extendedPanel = containment(QStringLiteral("Extended"), QStringLiteral("4"));
    QCOMPARE(extendedPanel.readEntry(QStringLiteral("viewType"), -1), 1);
    QCOMPARE(general(extendedPanel).readEntry(QStringLiteral("appletOrder"), QString()), QStringLiteral("8;25;10"));
    QCOMPARE(general(extendedPanel).readEntry(QStringLiteral("splitterPosition2"), -1), 3);
}

void
ImporterLogicTest::originalLegacyFixturesKeepUnsupportedWidgetData()
{
    const QString path = QStringLiteral(LATTE_SOURCE_DIR "/autotests/fixtures/legacy-templates/Unity.layout.latte");
    auto config = KSharedConfig::openConfig(path);
    const KConfigGroup containments(config, QStringLiteral("Containments"));
    const KConfigGroup tray = containments.group(QStringLiteral("11")).group(QStringLiteral("Applets"));
    QCOMPARE(tray.group(QStringLiteral("13")).readEntry(QStringLiteral("plugin"), QString()), QStringLiteral("org.kde.plasma.pkupdates"));
    QCOMPARE(tray.group(QStringLiteral("20")).readEntry(QStringLiteral("plugin"), QString()), QStringLiteral("org.kde.ktp-contactlist"));
    const KConfigGroup panel = containments.group(QStringLiteral("4")).group(QStringLiteral("Applets"));
    QCOMPARE(panel.group(QStringLiteral("24")).readEntry(QStringLiteral("plugin"), QString()), QStringLiteral("org.kde.plasma.userswitcher"));
}

QTEST_MAIN(ImporterLogicTest)
#include "importerlogictest.moc"
