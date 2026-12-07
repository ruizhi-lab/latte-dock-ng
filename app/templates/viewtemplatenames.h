/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong <ruizhi.zhong88@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef VIEWTEMPLATENAMES_H
#define VIEWTEMPLATENAMES_H

// Qt
#include <QList>
#include <QString>

namespace Latte {
namespace Templates {

//! A view template as Templates::Manager lists it: its file and the name the UI shows.
struct ViewTemplateEntry
{
    QString id;   //! path of the *.view.latte file
    QString name; //! shown name: translated for system templates, the base name for user templates
};

//! Untranslated name of a view template: the file name without the ".view.latte" suffix.
//! This is the name that --available-dock-templates prints. Dots inside the name are kept,
//! so "My.Dock.view.latte" gives "My.Dock"; QFileInfo::baseName() would cut it at the first dot.
QString viewTemplateBaseName(const QString &filePath);

//! Select a template by its displayed name first, then by its untranslated
//! file name. Use the same table for startup and running-dock D-Bus requests.
//! Returns an empty string when no template matches.
QString selectViewTemplateId(const QList<ViewTemplateEntry> &templates, const QString &name);

}
}

#endif
