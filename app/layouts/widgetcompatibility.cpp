/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong <ruizhi.zhong88@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "widgetcompatibility.h"
#include "pluginids.h"

#include <QHash>

#include <algorithm>

#include <KConfigGroup>
#include <KPluginMetaData>
#include <KSharedConfig>
#include <Plasma/PluginLoader>

namespace Latte {
namespace Layouts {
namespace {

QString
replacementId(const QString &pluginId, const QSet<QString> &availablePluginIds)
{
    QString candidate;

    if (pluginId == QLatin1String("org.kde.plasma.pkupdates")) {
        candidate = QStringLiteral("org.kde.discovernotifier");
    } else if (pluginId == QLatin1String("org.kde.plasma.userswitcher")) {
        candidate = QStringLiteral("org.kde.plasma.usermanager");
    }

    return availablePluginIds.contains(candidate) ? candidate : QString();
}

}

QSet<QString>
availableAppletPluginIds()
{
    QSet<QString> pluginIds;

    for (const auto &metadata = Plasma::PluginLoader::self()->listAppletMetaData(QString()); const auto &plugin : metadata) {
        pluginIds.insert(plugin.pluginId());
    }

    return pluginIds;
}

QList<WidgetCompatibilityIssue>
widgetCompatibilityIssues(const QString &layoutFile, const QSet<QString> &availablePluginIds)
{
    QList<WidgetCompatibilityIssue> issues;
    KSharedConfigPtr config = KSharedConfig::openConfig(layoutFile);
    KConfigGroup containments(config, QStringLiteral("Containments"));

    QHash<QString, QString> nestedViews;
    const auto inspectApplets = [&issues, &nestedViews, &availablePluginIds](const KConfigGroup &containment, const QString &viewName) {
        const KConfigGroup applets = containment.group(QStringLiteral("Applets"));

        for (const auto appletIds = applets.groupList(); const auto &appletId : appletIds) {
            const KConfigGroup applet = applets.group(appletId);
            const QString pluginId = applet.readEntry(QStringLiteral("plugin"), QString());
            if (!pluginId.isEmpty() && !availablePluginIds.contains(pluginId)) {
                issues.append({ viewName, pluginId, replacementId(pluginId, availablePluginIds) });
            }

            const QString nestedId = applet.group(QStringLiteral("Configuration")).readEntry(QStringLiteral("SystrayContainmentId"), QString());
            if (!nestedId.isEmpty()) {
                nestedViews.insert(nestedId, viewName);
            }
        }
    };

    for (const auto containmentIds = containments.groupList(); const auto &containmentId : containmentIds) {
        const KConfigGroup containment = containments.group(containmentId);
        if (containment.readEntry(QStringLiteral("plugin"), QString()) != QLatin1String(Latte::PluginId::kContainment)) {
            continue;
        }

        const QString viewName = containment.readEntry(QStringLiteral("name"), QStringLiteral("Containment %1").arg(containmentId));
        inspectApplets(containment, viewName);
    }

    for (const auto nestedId = nestedViews.keys(); const auto &containmentId : nestedId) {
        if (containments.hasGroup(containmentId)) {
            inspectApplets(containments.group(containmentId), nestedViews[containmentId]);
        }
    }

    std::sort(issues.begin(), issues.end(), [](const auto &left, const auto &right) { return std::tie(left.viewName, left.pluginId) < std::tie(right.viewName, right.pluginId); });

    return issues;
}

}
}
