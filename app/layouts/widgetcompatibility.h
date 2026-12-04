/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong <ruizhi.zhong88@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef WIDGETCOMPATIBILITY_H
#define WIDGETCOMPATIBILITY_H

#include <QList>
#include <QSet>
#include <QString>

namespace Latte {
namespace Layouts {

struct WidgetCompatibilityIssue
{
    QString viewName;
    QString pluginId;
    QString replacementId;
};

QSet<QString>
availableAppletPluginIds();
QList<WidgetCompatibilityIssue>
widgetCompatibilityIssues(const QString &layoutFile, const QSet<QString> &availablePluginIds);

}
}

#endif
