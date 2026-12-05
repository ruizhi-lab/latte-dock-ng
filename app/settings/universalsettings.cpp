/*
    SPDX-FileCopyrightText: 2017 Smith AR <audoban@openmailbox.org>
    SPDX-FileCopyrightText: 2017 Michail Vourlakos <mvourlakos@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <latte_debug.h>
#include <kconfigsync.h>
#include "universalsettings.h"

// local
#include "../data/contextmenudata.h"
#include "../data/layoutdata.h"
#include "../layout/centrallayout.h"
#include "../layouts/importer.h"
#include "../layouts/manager.h"
#include "../tools/commontools.h"

// KPackage
#include <KPackage/Package>

// Qt
#include <QDebug>
#include <QDir>

// KDE
#include <KActivities/Consumer>
#include <KDirWatch>

#define KWINCOLORSSCRIPT QStringLiteral("kwin/scripts/lattewindowcolors")

namespace Latte {

UniversalSettings::UniversalSettings(KSharedConfig::Ptr config, QObject *parent)
    : QObject(parent),
      m_universalGroup(KConfigGroup(config, QStringLiteral("UniversalSettings"))),
      m_config(config)
{
    m_corona = qobject_cast<Latte::Corona *>(parent);

    connect(this, &UniversalSettings::actionsChanged, this, &UniversalSettings::saveConfig);
    connect(this, &UniversalSettings::badges3DStyleChanged, this, &UniversalSettings::saveConfig);
    connect(this, &UniversalSettings::inAdvancedModeForEditSettingsChanged, this, &UniversalSettings::saveConfig);
    connect(this, &UniversalSettings::isAvailableGeometryBroadcastedToPlasmaChanged, this, &UniversalSettings::saveConfig);
    connect(this, &UniversalSettings::launchersChanged, this, &UniversalSettings::saveConfig);
    connect(this, &UniversalSettings::layoutsMemoryUsageChanged, this, &UniversalSettings::saveConfig);
    connect(this, &UniversalSettings::metaPressAndHoldEnabledChanged, this, &UniversalSettings::saveConfig);
    connect(this, &UniversalSettings::parabolicSpreadChanged, this, &UniversalSettings::saveConfig);
    connect(this, &UniversalSettings::screenTrackerIntervalChanged, this, &UniversalSettings::saveConfig);
    connect(this, &UniversalSettings::showInfoWindowChanged, this, &UniversalSettings::saveConfig);
    connect(this, &UniversalSettings::singleModeLayoutNameChanged, this, &UniversalSettings::saveConfig);
    connect(this, &UniversalSettings::thicknessMarginInfluenceChanged, this, &UniversalSettings::saveConfig);
    connect(this, &UniversalSettings::versionChanged, this, &UniversalSettings::saveConfig);

    connect(this, &UniversalSettings::screenScalesChanged, this, &UniversalSettings::saveScalesConfig);

    //! screensChanged is the NOTIFY of the screens property, which reads qGuiApp->screens() on each access.
    //! Qt updates that list before it emits these signals (verified on Qt 6.11.2), so a binding re-read from
    //! the handler sees the new list. If a Qt version emitted first, such a binding would keep the old list.
    //! primaryScreenChanged is included because a primary change reorders the list without add or remove.
    //! screensCountChanged keeps its own two connections for BehaviorConfig.qml.
    connect(qGuiApp, &QGuiApplication::screenAdded, this, &UniversalSettings::screensCountChanged);
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, &UniversalSettings::screensCountChanged);
    connect(qGuiApp, &QGuiApplication::screenAdded, this, &UniversalSettings::screensChanged);
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, &UniversalSettings::screensChanged);
    connect(qGuiApp, &QGuiApplication::primaryScreenChanged, this, &UniversalSettings::screensChanged);

}

UniversalSettings::~UniversalSettings()
{
    saveConfig();
    cleanupSettings();
}

void UniversalSettings::load()
{
    //! init screen scales
    m_screenScalesGroup = m_universalGroup.group(QStringLiteral("ScreenScales"));

    //! load configuration
    loadConfig();

    //! Track KWin Colors Script Presence
    updateColorsScriptIsPresent();

    QStringList colorsScriptPaths = Layouts::Importer::standardPathsFor(KWINCOLORSSCRIPT);

    for (const auto &path : std::as_const(colorsScriptPaths)) {
        KDirWatch::self()->addDir(path);
    }

    connect(KDirWatch::self(), &KDirWatch::created, this, &UniversalSettings::trackedFileChanged);
    connect(KDirWatch::self(), &KDirWatch::deleted, this, &UniversalSettings::trackedFileChanged);
    connect(KDirWatch::self(), &KDirWatch::dirty, this, &UniversalSettings::trackedFileChanged);

    //! this is needed to inform globalshortcuts to update its modifiers tracking
    Q_EMIT metaPressAndHoldEnabledChanged();
}

bool UniversalSettings::inAdvancedModeForEditSettings() const
{
    return m_inAdvancedModeForEditSettings;
}

void UniversalSettings::setInAdvancedModeForEditSettings(const bool &inAdvanced)
{
    if (m_inAdvancedModeForEditSettings == inAdvanced) {
        return;
    }

    m_inAdvancedModeForEditSettings = inAdvanced;
    Q_EMIT inAdvancedModeForEditSettingsChanged();
}

bool UniversalSettings::isAvailableGeometryBroadcastedToPlasma() const
{
    return m_isAvailableGeometryBroadcastedToPlasma;
}

void UniversalSettings::setIsAvailableGeometryBroadcastedToPlasma(const bool &isBroadcasted)
{
    if (m_isAvailableGeometryBroadcastedToPlasma == isBroadcasted) {
        return;
    }

    m_isAvailableGeometryBroadcastedToPlasma = isBroadcasted;
    Q_EMIT isAvailableGeometryBroadcastedToPlasmaChanged();
}

bool UniversalSettings::showInfoWindow() const
{
    return m_showInfoWindow;
}

void UniversalSettings::setShowInfoWindow(bool show)
{
    if (m_showInfoWindow == show) {
        return;
    }

    m_showInfoWindow = show;
    Q_EMIT showInfoWindowChanged();
}

int UniversalSettings::version() const
{
    return m_version;
}

void UniversalSettings::setVersion(int ver)
{
    if (m_version == ver) {
        return;
    }

    m_version = ver;
    qCDebug(latteSettings) << "Universal Settings version updated to : " << m_version;

    Q_EMIT versionChanged();
}

int UniversalSettings::screenTrackerInterval() const
{
    return m_screenTrackerInterval;
}

void UniversalSettings::setScreenTrackerInterval(int duration)
{
    if (m_screenTrackerInterval == duration) {
        return;
    }

    m_screenTrackerInterval = duration;
    Q_EMIT screenTrackerIntervalChanged();
}

int UniversalSettings::parabolicSpread() const
{
    return m_parabolicSpread;
}

void UniversalSettings::setParabolicSpread(const int &spread)
{
    if (m_parabolicSpread == spread) {
        return;
    }

    m_parabolicSpread = spread;
    Q_EMIT parabolicSpreadChanged();
}

float UniversalSettings::thicknessMarginInfluence() const
{
    return m_thicknessMarginInfluence;
}

void UniversalSettings::setThicknessMarginInfluence(const float &influence)
{
    if (m_thicknessMarginInfluence == influence) {
        return;
    }

    m_thicknessMarginInfluence = influence;
    Q_EMIT thicknessMarginInfluenceChanged();
}

QString UniversalSettings::singleModeLayoutName() const
{
    return m_singleModeLayoutName;
}

void UniversalSettings::setSingleModeLayoutName(QString layoutName)
{
    if (m_singleModeLayoutName == layoutName) {
        return;
    }

    m_singleModeLayoutName = layoutName;
    Q_EMIT singleModeLayoutNameChanged();
}

QStringList UniversalSettings::contextMenuActionsAlwaysShown() const
{
    return m_contextMenuActionsAlwaysShown;
}

void UniversalSettings::setContextMenuActionsAlwaysShown(const QStringList &actions)
{
    if (m_contextMenuActionsAlwaysShown == actions) {
        return;
    }

    m_contextMenuActionsAlwaysShown = actions;
    Q_EMIT actionsChanged();
}

QStringList UniversalSettings::launchers() const
{
    return m_launchers;
}

void UniversalSettings::setLaunchers(QStringList launcherList)
{
    if (m_launchers == launcherList) {
        return;
    }

    m_launchers = launcherList;
    Q_EMIT launchersChanged();
}


bool UniversalSettings::autostart() const
{
    return Layouts::Importer::isAutostartEnabled();
}

void UniversalSettings::setAutostart(bool state)
{
    if (autostart() == state) {
        return;
    }

    if (state) {
        Layouts::Importer::enableAutostart();
    } else {
        Layouts::Importer::disableAutostart();
    }

    Q_EMIT autostartChanged();
}

bool UniversalSettings::badges3DStyle() const
{
    return m_badges3DStyle;
}

void UniversalSettings::setBadges3DStyle(bool enable)
{
    if (m_badges3DStyle == enable) {
        return;
    }

    m_badges3DStyle = enable;
    Q_EMIT badges3DStyleChanged();
}


bool UniversalSettings::colorsScriptIsPresent() const
{
    return m_colorsScriptIsPresent;
}

void UniversalSettings::setColorsScriptIsPresent(bool present)
{
    if (m_colorsScriptIsPresent == present) {
        return;
    }

    m_colorsScriptIsPresent = present;
    Q_EMIT colorsScriptIsPresentChanged();
}

void UniversalSettings::updateColorsScriptIsPresent()
{
    qCDebug(latteSettings) << "Updating Latte Colors Script presence...";

    if (Layouts::Importer::standardPath(KWINCOLORSSCRIPT).isEmpty()) {
        setColorsScriptIsPresent(false);
    }
}

void UniversalSettings::trackedFileChanged(const QString &file)
{
    if (file.endsWith(KWINCOLORSSCRIPT)) {
        updateColorsScriptIsPresent();
    }
}

bool UniversalSettings::metaPressAndHoldEnabled() const
{
    return m_metaPressAndHoldEnabled;
}

void UniversalSettings::setMetaPressAndHoldEnabled(bool enabled)
{
    if (m_metaPressAndHoldEnabled == enabled) {
        return;
    }

    m_metaPressAndHoldEnabled = enabled;

    Q_EMIT metaPressAndHoldEnabledChanged();
}

MemoryUsage::LayoutsMemory UniversalSettings::layoutsMemoryUsage() const
{
    return m_memoryUsage;
}

void UniversalSettings::setLayoutsMemoryUsage(MemoryUsage::LayoutsMemory layoutsMemoryUsage)
{
    if (m_memoryUsage == layoutsMemoryUsage) {
        return;
    }

    m_memoryUsage = layoutsMemoryUsage;
    Q_EMIT layoutsMemoryUsageChanged();
}


float UniversalSettings::screenWidthScale(QString screenName) const
{
    if (!m_screenScales.contains(screenName)) {
        return 1;
    }

    return m_screenScales[screenName].first;
}

float UniversalSettings::screenHeightScale(QString screenName) const
{
    if (!m_screenScales.contains(screenName)) {
        return 1;
    }

    return m_screenScales[screenName].second;
}

void UniversalSettings::setScreenScales(QString screenName, float widthScale, float heightScale)
{
    if (!m_screenScales.contains(screenName)) {
        m_screenScales[screenName].first = widthScale;
        m_screenScales[screenName].second = heightScale;
    } else {
        if (m_screenScales[screenName].first == widthScale
            && m_screenScales[screenName].second == heightScale) {
            return;
        }

        m_screenScales[screenName].first = widthScale;
        m_screenScales[screenName].second = heightScale;
    }

    Q_EMIT screenScalesChanged();
}

void UniversalSettings::syncSettings()
{
    Latte::syncConfig(m_universalGroup);
}

void UniversalSettings::upgrade_v010()
{
    if (m_singleModeLayoutName.isEmpty()) {
        //!Upgrading path for v0.9 to v0.10
        QString lastNonAssigned = m_universalGroup.readEntry(QStringLiteral("lastNonAssignedLayout"), QString());
        QString currentLayout = m_universalGroup.readEntry(QStringLiteral("currentLayout"), QString());

        if (!lastNonAssigned.isEmpty()) {
            m_singleModeLayoutName = lastNonAssigned;
        } else if (!currentLayout.isEmpty()) {
            m_singleModeLayoutName = currentLayout;
        }

        if (!m_singleModeLayoutName.isEmpty() && Layouts::Importer::layoutExists(m_singleModeLayoutName)) {
            //! it is executed only after the upgrade path
            m_universalGroup.writeEntry(QStringLiteral("singleModeLayoutName"), m_singleModeLayoutName);
            CentralLayout storage(this, Layouts::Importer::layoutUserFilePath(m_singleModeLayoutName));

            if (m_singleModeLayoutName == lastNonAssigned) {
                storage.setActivities(QStringList(Data::Layout::FREEACTIVITIESID));
            } else if (storage.activities().isEmpty()) {
                storage.setActivities(QStringList(Data::Layout::ALLACTIVITIESID));
            }
        }
    }
}

void UniversalSettings::loadConfig()
{
    m_version = m_universalGroup.readEntry(QStringLiteral("version"), 1);
    m_badges3DStyle = m_universalGroup.readEntry(QStringLiteral("badges3DStyle"), false);
    m_contextMenuActionsAlwaysShown = m_universalGroup.readEntry(QStringLiteral("contextMenuActionsAlwaysShown"), Latte::Data::ContextMenu::ACTIONSALWAYSVISIBLE());
    m_inAdvancedModeForEditSettings = m_universalGroup.readEntry(QStringLiteral("inAdvancedModeForEditSettings"), false);
    m_isAvailableGeometryBroadcastedToPlasma = m_universalGroup.readEntry(QStringLiteral("isAvailableGeometryBroadcastedToPlasma"), true);
    m_launchers = m_universalGroup.readEntry(QStringLiteral("launchers"), QStringList());
    // The old key "metaPressAndHoldEnabled" is deliberately not read. While Meta tracking could not work
    // on Wayland every config save wrote it as true and every apply of the Preferences page as false, so
    // neither value records a choice. Reading it would switch the feature on for most existing
    // configurations, and with Plasma's default Meta shortcut a hold then also opens Plasma's launcher.
    m_metaPressAndHoldEnabled = m_universalGroup.readEntry(QStringLiteral("metaPressHoldShowsBadges"), false);
    m_screenTrackerInterval = m_universalGroup.readEntry(QStringLiteral("screenTrackerInterval"), 2500);
    m_showInfoWindow = m_universalGroup.readEntry(QStringLiteral("showInfoWindow"), true);
    m_singleModeLayoutName = m_universalGroup.readEntry(QStringLiteral("singleModeLayoutName"), QString());
    m_parabolicSpread = m_universalGroup.readEntry(QStringLiteral("parabolicSpread"), Data::Preferences::PARABOLICSPREAD);
    m_thicknessMarginInfluence = m_universalGroup.readEntry(QStringLiteral("parabolicThicknessMarginInfluence"), Data::Preferences::THICKNESSMARGININFLUENCE);
    m_memoryUsage = static_cast<MemoryUsage::LayoutsMemory>(m_universalGroup.readEntry(QStringLiteral("memoryUsage"), static_cast<int>(MemoryUsage::SingleLayout)));

    loadScalesConfig();

    if (m_singleModeLayoutName.isEmpty()) {
        upgrade_v010();
    }
}

void UniversalSettings::saveConfig()
{
    m_universalGroup.writeEntry(QStringLiteral("version"), m_version);
    m_universalGroup.writeEntry(QStringLiteral("badges3DStyle"), m_badges3DStyle);
    m_universalGroup.writeEntry(QStringLiteral("contextMenuActionsAlwaysShown"), m_contextMenuActionsAlwaysShown);
    m_universalGroup.writeEntry(QStringLiteral("inAdvancedModeForEditSettings"), m_inAdvancedModeForEditSettings);
    m_universalGroup.writeEntry(QStringLiteral("isAvailableGeometryBroadcastedToPlasma"), m_isAvailableGeometryBroadcastedToPlasma);
    m_universalGroup.writeEntry(QStringLiteral("launchers"), m_launchers);
    m_universalGroup.writeEntry(QStringLiteral("metaPressHoldShowsBadges"), m_metaPressAndHoldEnabled);
    m_universalGroup.deleteEntry(QStringLiteral("metaPressAndHoldEnabled")); // replaced key, see loadConfig()
    m_universalGroup.writeEntry(QStringLiteral("screenTrackerInterval"), m_screenTrackerInterval);
    m_universalGroup.writeEntry(QStringLiteral("showInfoWindow"), m_showInfoWindow);
    m_universalGroup.writeEntry(QStringLiteral("singleModeLayoutName"), m_singleModeLayoutName);
    m_universalGroup.writeEntry(QStringLiteral("parabolicSpread"), m_parabolicSpread);
    m_universalGroup.writeEntry(QStringLiteral("parabolicThicknessMarginInfluence"), m_thicknessMarginInfluence);
    m_universalGroup.writeEntry(QStringLiteral("memoryUsage"), static_cast<int>(m_memoryUsage));
    syncSettings();
}

void UniversalSettings::cleanupSettings()
{
    KConfigGroup containments = KConfigGroup(m_config, QStringLiteral("Containments"));
    containments.deleteGroup();

    Latte::syncConfig(containments);
}

QString UniversalSettings::splitterIconPath()
{
    return m_corona->kPackage().filePath("splitter");
}

QString UniversalSettings::trademarkPath()
{
    return m_corona->kPackage().filePath("trademark");
}

QString UniversalSettings::trademarkIconPath()
{
    return m_corona->kPackage().filePath("trademarkicon");
}

QQmlListProperty<QScreen> UniversalSettings::screens()
{
    return QQmlListProperty<QScreen>(this, nullptr, &countScreens, &atScreens);
}

qsizetype UniversalSettings::countScreens(QQmlListProperty<QScreen> *property)
{
    Q_UNUSED(property)
    return qGuiApp->screens().count();
}

QScreen *UniversalSettings::atScreens(QQmlListProperty<QScreen> *property, qsizetype index)
{
    Q_UNUSED(property)
    return qGuiApp->screens().at(index);
}

void UniversalSettings::loadScalesConfig()
{
    for (const auto screenNames = m_screenScalesGroup.keyList(); const auto &screenName : screenNames) {
        QString scalesStr = m_screenScalesGroup.readEntry(screenName, QString());
        QStringList scales = scalesStr.split(QLatin1Char(';'));

        if (scales.count() == 2) {
            m_screenScales[screenName] = qMakePair(scales[0].toFloat(), scales[1].toFloat());
        }
    }
}

void UniversalSettings::saveScalesConfig()
{
    for (const auto &[screenName, screenScales] : std::as_const(m_screenScales).asKeyValueRange()) {
        QStringList scales;
        scales << QString::number(screenScales.first) << QString::number(screenScales.second);
        m_screenScalesGroup.writeEntry(screenName, scales.join(QLatin1Char(';')));
    }

    Latte::syncConfig(m_screenScalesGroup);
}

}
