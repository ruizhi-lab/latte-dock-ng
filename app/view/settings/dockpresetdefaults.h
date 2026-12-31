/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong <ruizhi.zhong88@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef LATTE_DOCKPRESETDEFAULTS_H
#define LATTE_DOCKPRESETDEFAULTS_H

#include <KConfigGroup>
#include <KConfigLoader>
#include <KConfigPropertyMap>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>
#include <QVariantList>

namespace Latte::ViewPart::Config::DockPreset {

inline bool
isModernStyleLabel(const QVariant &styleValue)
{
    const QString s = styleValue.toString();
    return s == QLatin1String("Modern") || s == QLatin1String("1");
}

// Only the five arrangement switches use -1 as "inherit preset fallback".
inline bool
resolveStyleOption(const QVariant &optionValue, const QVariant &fallbackStyle)
{
    const int value = optionValue.toInt();
    if (value == -1 || !optionValue.isValid()) {
        return isModernStyleLabel(fallbackStyle);
    }
    return value != 0;
}

inline QStringList
switchKeys()
{
    return {
        QStringLiteral("singleRowLayout"),
        QStringLiteral("roundedBackground"),
        QStringLiteral("adaptiveItemSpacing"),
        QStringLiteral("automaticFloatingGap"),
        QStringLiteral("compactIndicators"),
    };
}

inline QStringList
classicCompareKeys()
{
    QStringList keys = switchKeys();
    keys.append(QStringLiteral("panelSize"));
    keys.append(QStringLiteral("screenEdgeMargin"));
    return keys;
}

inline QStringList
modernCompareKeys()
{
    // Modern computes capsule thickness and floating gap with its own formula.
    return switchKeys();
}


// Only editor options belong to a preset. Layout identity, applet order,
// launchers, migration flags and per-widget contents must never be reset.
// The shipped Dock template overrides schema defaults; schemas remain the
// authority for options not explicitly set in that template.
inline QStringList
dockKeys()
{
    return {
        QStringLiteral("activeWindowFilter"),
        QStringLiteral("adaptiveItemSpacing"),
        QStringLiteral("alignment"),
        QStringLiteral("animationsEnabled"),
        QStringLiteral("appletShadowsEnabled"),
        QStringLiteral("appletsZoomEnabled"),
        QStringLiteral("autoSizeEnabled"),
        QStringLiteral("automaticFloatingGap"),
        QStringLiteral("backgroundAllCorners"),
        QStringLiteral("backgroundColorScheduleEnabled"),
        QStringLiteral("backgroundDayStart"),
        QStringLiteral("backgroundNightStart"),
        QStringLiteral("backgroundOnlyOnMaximized"),
        QStringLiteral("backgroundRadius"),
        QStringLiteral("backgroundShadowSize"),
        QStringLiteral("blurEnabled"),
        QStringLiteral("closeActiveWindowEnabled"),
        QStringLiteral("compactIndicators"),
        QStringLiteral("customBackgroundColor"),
        QStringLiteral("customBackgroundColorEnabled"),
        QStringLiteral("customNightBackgroundColor"),
        QStringLiteral("disablePanelShadowForMaximized"),
        QStringLiteral("dragActiveWindowEnabled"),
        QStringLiteral("durationTime"),
        QStringLiteral("floatingGapHidingWaitsMouse"),
        QStringLiteral("floatingGapIsMirrored"),
        QStringLiteral("floatingInternalGapIsForced"),
        QStringLiteral("glassMaterial"),
        QStringLiteral("hideFloatingGapForMaximized"),
        QStringLiteral("iconSize"),
        QStringLiteral("itemsAlignment"),
        QStringLiteral("lastDodgeVisibilityMode"),
        QStringLiteral("lastWindowsVisibilityMode"),
        QStringLiteral("lengthExtMargin"),
        QStringLiteral("maxLength"),
        QStringLiteral("maximizeWhenMaximized"),
        QStringLiteral("minLength"),
        QStringLiteral("mouseWheelActions"),
        QStringLiteral("offset"),
        QStringLiteral("panelOutline"),
        QStringLiteral("panelShadows"),
        QStringLiteral("panelSize"),
        QStringLiteral("panelTransparency"),
        QStringLiteral("plasmaBackgroundForPopups"),
        QStringLiteral("proportionIconSize"),
        QStringLiteral("roundedBackground"),
        QStringLiteral("screenEdgeMargin"),
        QStringLiteral("scrollAction"),
        QStringLiteral("shadowColor"),
        QStringLiteral("shadowColorType"),
        QStringLiteral("shadowOpacity"),
        QStringLiteral("shadowSize"),
        QStringLiteral("singleRowLayout"),
        QStringLiteral("smoothGlassEdge"),
        QStringLiteral("solidBackgroundForMaximized"),
        QStringLiteral("themeColors"),
        QStringLiteral("thickMargin"),
        QStringLiteral("titleTooltips"),
        QStringLiteral("useThemePanel"),
        QStringLiteral("windowColors"),
        QStringLiteral("windowGap"),
        QStringLiteral("zoomLevel"),
    };
}


inline QVariantMap
stylePresetTable(KConfigLoader *schema, const KConfigGroup &styles, bool panelBehavior, int currentIconSize)
{
    constexpr int kPanelBehaviorPanelSize = 100;
    constexpr int kLegacyOversizedIconLimit = 160;
    constexpr int kLegacyResetIconSize = 64;
    constexpr int kClassicDefaultPanelSize = 6;

    QVariantMap table;
    table.insert(QStringLiteral("switchKeys"), switchKeys());

    QStringList allCompare;
    const QStringList keysInPreset = dockKeys();

    for (const QString &name : {QStringLiteral("Classic"), QStringLiteral("Modern")}) {
        const KConfigGroup group = styles.group(name);
        QVariantMap values;
        for (const QString &key : keysInPreset) {
            if (!group.hasKey(key)) {
                continue;
            }
            const auto *item = schema ? schema->findItemByName(key) : nullptr;
            const QVariant def = item ? item->getDefault() : QVariant(group.readEntry(key, QString()));
            values.insert(key, group.readEntry(key, def));
        }

        QStringList compare;
        if (name == QLatin1String("Classic")) {
            values.insert(QStringLiteral("panelSize"), panelBehavior ? kPanelBehaviorPanelSize : values.value(QStringLiteral("panelSize"), kClassicDefaultPanelSize).toInt());
            if (currentIconSize > kLegacyOversizedIconLimit) {
                values.insert(QStringLiteral("iconSize"), kLegacyResetIconSize);
            }
            compare = classicCompareKeys();
        } else {
            compare = modernCompareKeys();
        }

        QVariantMap entry;
        entry.insert(QStringLiteral("values"), values);
        entry.insert(QStringLiteral("compareKeys"), compare);
        QVariantMap indicator;
        indicator.insert(QStringLiteral("type"), QStringLiteral("org.kde.latte.default"));
        indicator.insert(QStringLiteral("activeStyle"), name == QLatin1String("Modern") ? 1 : 0);
        entry.insert(QStringLiteral("indicator"), indicator);
        table.insert(name, entry);

        for (const QString &key : compare) {
            if (!allCompare.contains(key)) {
                allCompare.append(key);
            }
        }
    }

    table.insert(QStringLiteral("trackKeys"), allCompare);
    return table;
}

inline QStringList
taskKeys()
{
    return {
        QStringLiteral("animationLauncherBouncing"),
        QStringLiteral("animationNewWindowSliding"),
        QStringLiteral("animationWindowAddedInGroup"),
        QStringLiteral("animationWindowInAttention"),
        QStringLiteral("animationWindowRemovedFromGroup"),
        QStringLiteral("audioBadgeActionsEnabled"),
        QStringLiteral("autoScrollTasksEnabled"),
        QStringLiteral("groupTasksByDefault"),
        QStringLiteral("hideAllTasks"),
        QStringLiteral("hoverAction"),
        QStringLiteral("infoBadgeProminentColorEnabled"),
        QStringLiteral("isPreferredForDroppedLaunchers"),
        QStringLiteral("isPreferredForPositionShortcuts"),
        QStringLiteral("launchersGroup"),
        QStringLiteral("leftClickAction"),
        QStringLiteral("manualScrollTasksType"),
        QStringLiteral("middleClickAction"),
        QStringLiteral("modifier"),
        QStringLiteral("modifierClick"),
        QStringLiteral("modifierClickAction"),
        QStringLiteral("previewWindowAsPopup"),
        QStringLiteral("scrollTasksEnabled"),
        QStringLiteral("showAudioBadge"),
        QStringLiteral("showInfoBadge"),
        QStringLiteral("showOnlyCurrentActivity"),
        QStringLiteral("showOnlyCurrentDesktop"),
        QStringLiteral("showOnlyCurrentScreen"),
        QStringLiteral("showProgressBadge"),
        QStringLiteral("showWindowActions"),
        QStringLiteral("showWindowsOnlyFromLaunchers"),
        QStringLiteral("taskScrollAction"),
    };
}

inline bool
restore(KConfigLoader *schema, KConfigPropertyMap *map, const QStringList &keys, const KConfigGroup &preset, const KConfigGroup &overrides = {})
{
    if (!schema || !map) {
        return false;
    }

    for (const QString &key : keys) {
        auto *item = schema->findItemByName(key);
        if (!item || item->isImmutable() || map->isImmutable(key)) {
            continue;
        }
        const QVariant base = preset.isValid() ? preset.readEntry(key, item->getDefault()) : item->getDefault();
        const QVariant value = overrides.isValid() ? overrides.readEntry(key, base) : base;
        if (map->value(key) != value) {
            map->insert(key, value);
            // Programmatic insert updates bindings but not valueChanged. Emit
            // the same notification as an editor write so existing persistence
            // and applet observers see the reset instead of stale cached values.
            Q_EMIT map->valueChanged(key, value);
        }
    }
    map->writeConfig();
    return true;
}

inline bool
restoreDockAppearanceAndBehavior(KConfigLoader *schema, KConfigPropertyMap *map, const KConfigGroup &base, const KConfigGroup &styles)
{
    if (!map) {
        return false;
    }

    // The editor map owns the selected preset before it reaches disk. Older
    // layouts can store the enum by name. Overlay only style-specific values
    // so both presets inherit future changes to the common defaults.
    const bool modern = isModernStyleLabel(map->value(QStringLiteral("dockStyle")));
    const auto overrides = styles.group(modern ? QStringLiteral("Modern") : QStringLiteral("Classic"));
    return restore(schema, map, dockKeys(), base, overrides);
}
}

#endif
