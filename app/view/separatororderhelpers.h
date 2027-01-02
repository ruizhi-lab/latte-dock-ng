/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong <ruizhi.zhong88@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef LATTE_SEPARATORORDERHELPERS_H
#define LATTE_SEPARATORORDERHELPERS_H

#include "../pluginids.h"

#include <QHash>
#include <QList>
#include <QSet>
#include <QString>

namespace Latte {
namespace ViewPart {

inline QList<int>
bestOrderForApplet(const QList<int> &appletOrder, const QList<int> &layoutOrder, const int appletId)
{
    if (!layoutOrder.isEmpty() && layoutOrder.contains(appletId)) {
        return layoutOrder;
    }

    if (!appletOrder.isEmpty() && appletOrder.contains(appletId)) {
        return appletOrder;
    }

    if (!layoutOrder.isEmpty()) {
        return layoutOrder;
    }

    return appletOrder;
}

template<typename AppletDataMap>
inline QList<int>
sanitizeSeparatorOrder(const QList<int> &order, const AppletDataMap &appletData, const QHash<int, QString> &containmentPlugins)
{
    QList<int> sanitized;
    sanitized.reserve(order.size());

    auto hasAppletId = [&appletData, &containmentPlugins](const int appletId) -> bool { return appletData.contains(appletId) || containmentPlugins.contains(appletId); };

    auto pluginIdFor = [&appletData, &containmentPlugins](const int appletId) -> QString {
        auto it = appletData.constFind(appletId);

        if (it != appletData.constEnd()) {
            return it->plugin;
        }

        return containmentPlugins.value(appletId);
    };

    enum class ItemKind
    {
        Separator,
        Splitter,
        Content,
        Unknown
    };

    auto itemKind = [&pluginIdFor](const int appletId) -> ItemKind {
        const QString pluginId = pluginIdFor(appletId);

        if (pluginId.isEmpty()) {
            return ItemKind::Unknown;
        }

        if (pluginId == QLatin1String(Latte::PluginId::kSplitter)) {
            return ItemKind::Splitter;
        }

        if (Latte::PluginId::isSeparatorPluginId(pluginId)) {
            return ItemKind::Separator;
        }

        return ItemKind::Content;
    };

    bool seenRenderableApplet{ false };
    bool previousWasSeparator{ false };

    for (int i = 0; i < order.count(); ++i) {
        const int appletId = order.at(i);

        if (!hasAppletId(appletId)) {
            // Drop stale ids only; keep existing applets even if plugin lookup is
            // temporarily unresolved to avoid boundary separator drift.
            continue;
        }

        const ItemKind kind = itemKind(appletId);

        if (kind == ItemKind::Separator) {
            if (!seenRenderableApplet || previousWasSeparator) {
                continue;
            }

            sanitized << appletId;
            previousWasSeparator = true;
            continue;
        }

        sanitized << appletId;
        seenRenderableApplet = true;
        previousWasSeparator = false;
    }

    // Never keep trailing separators at containment edges.
    while (!sanitized.isEmpty()) {
        const ItemKind tailKind = itemKind(sanitized.constLast());

        if (tailKind != ItemKind::Separator) {
            break;
        }

        sanitized.removeLast();
    }

    return sanitized;
}

inline QList<int>
insertedSeparatorOrder(const QList<int> &effectiveOrder, const int targetIndex, const int separatorId)
{
    QList<int> newOrder = effectiveOrder;
    if (!newOrder.contains(separatorId)) {
        newOrder << separatorId;
    }

    newOrder.removeAll(separatorId);
    newOrder.insert(targetIndex, separatorId);
    return newOrder;
}

//! Returns the separator id only when the first non-splitter item next to appletId
//! in the requested direction is a separator; never scans past another content item.
inline int
adjacentSeparatorForRemoval(const QList<int> &effectiveOrder, const int appletId, const bool leftBoundary, const QHash<int, QString> &pluginById)
{
    const int currentIndex = effectiveOrder.indexOf(appletId);
    if (currentIndex < 0 || (leftBoundary && currentIndex == 0) || (!leftBoundary && currentIndex >= effectiveOrder.count() - 1)) {
        return -1;
    }

    const int step = leftBoundary ? -1 : 1;
    for (int i = currentIndex + step; i >= 0 && i < effectiveOrder.count(); i += step) {
        const int candidateId = effectiveOrder.at(i);
        const QString pluginId = pluginById.value(candidateId);

        if (pluginId == QLatin1String(Latte::PluginId::kSplitter)) {
            continue;
        }

        if (Latte::PluginId::isSeparatorPluginId(pluginId)) {
            return candidateId;
        }

        break;
    }

    return -1;
}

template<typename AppletDataMap>
inline QSet<int>
separatorIdsToDestroyForCleanup(const QList<int> &currentOrder, const QList<int> &sanitizedOrder, const AppletDataMap &appletData, const QHash<int, QString> &containmentPlugins)
{
    auto pluginFor = [&appletData, &containmentPlugins](const int id) -> QString {
        const auto it = appletData.constFind(id);
        if (it != appletData.constEnd() && !it->plugin.isEmpty()) {
            return it->plugin;
        }
        return containmentPlugins.value(id);
    };

    QSet<int> orderIds;
    QSet<int> separatorIdsToDestroy;

    for (const int id : currentOrder) {
        if (id > 0) {
            orderIds.insert(id);
        }

        if (!sanitizedOrder.contains(id) && Latte::PluginId::isSeparatorPluginId(pluginFor(id))) {
            separatorIdsToDestroy.insert(id);
        }
    }

    for (auto it = containmentPlugins.constBegin(); it != containmentPlugins.constEnd(); ++it) {
        if (!orderIds.contains(it.key()) && Latte::PluginId::isSeparatorPluginId(it.value())) {
            separatorIdsToDestroy.insert(it.key());
        }
    }

    return separatorIdsToDestroy;
}

}
}

#endif // LATTE_SEPARATORORDERHELPERS_H
