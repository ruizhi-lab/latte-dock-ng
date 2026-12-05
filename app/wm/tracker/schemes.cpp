/*
    SPDX-FileCopyrightText: 2019 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <latte_debug.h>
#include "schemes.h"

// local
#include "../abstractwindowinterface.h"
#include "../../lattecorona.h"
#include "../../tools/commontools.h"

// Qt
#include <QDir>
#include <QLatin1String>
#include <QSet>

// KDE
#include <KDirWatch>


namespace Latte {
namespace WindowSystem {
namespace Tracker {

Schemes::Schemes(AbstractWindowInterface *parent)
    : QObject(parent)
{
    m_wm = parent;
    init();
}

Schemes::~Schemes()
{
    m_windowScheme.clear();
    //! it is just a reference to a real scheme file
    m_schemes.take(QStringLiteral("kdeglobals"));
    qDeleteAll(m_schemes.values());
    m_schemes.clear();
}

void Schemes::init()
{
    updateDefaultScheme();

    connect(this, &Schemes::colorSchemeChanged, this, [this](WindowId wid) {
        if (wid == m_wm->activeWindow()) {
            Q_EMIT m_wm->activeWindowChanged(wid);
        }

        Q_EMIT m_wm->windowChanged(wid);
    });

    connect(m_wm, &AbstractWindowInterface::windowRemoved, this, [this](WindowId wid) {
        m_windowScheme.remove(wid);
        Q_EMIT colorSchemeChanged(wid);
    });

    //! track for changing default scheme
    QString kdeSettingsFile = Latte::configPath() + QLatin1String("/kdeglobals");

    KDirWatch::self()->addFile(kdeSettingsFile);

    connect(KDirWatch::self(), &KDirWatch::dirty, this, [ &, kdeSettingsFile](const QString & path) {
        if (path == kdeSettingsFile) {
            this->updateDefaultScheme();
        }
    });

    connect(KDirWatch::self(), &KDirWatch::created, this, [ &, kdeSettingsFile](const QString & path) {
        if (path == kdeSettingsFile) {
            this->updateDefaultScheme();
        }
    });
}

//! Scheme support for windows
void Schemes::updateDefaultScheme()
{
    QString defaultSchemePath = SchemeColors::possibleSchemeFile(QStringLiteral("kdeglobals"));

    qCDebug(latteWm) << " Windows default color scheme :: " << defaultSchemePath;

    SchemeColors *dScheme;

    if (!m_schemes.contains(defaultSchemePath)) {
        dScheme = new SchemeColors(this, defaultSchemePath);
        m_schemes[defaultSchemePath] = dScheme;
    } else {
        dScheme = m_schemes[defaultSchemePath];
    }

    if (!m_schemes.contains(QStringLiteral("kdeglobals")) || m_schemes[QStringLiteral("kdeglobals")]->schemeFile() != defaultSchemePath) {
        m_schemes[QStringLiteral("kdeglobals")] = dScheme;
    }

    //! Clean up scheme files no longer referenced by any window or the default.
    QSet<QString> referencedFiles;
    referencedFiles.insert(defaultSchemePath);
    referencedFiles.insert(QStringLiteral("kdeglobals"));

    for (auto it = m_windowScheme.constBegin(); it != m_windowScheme.constEnd(); ++it) {
        referencedFiles.insert(it.value());
    }

    for (auto it = m_schemes.begin(); it != m_schemes.end();) {
        if (!referencedFiles.contains(it.key())) {
            delete it.value();
            it = m_schemes.erase(it);
        } else {
            ++it;
        }
    }

    Q_EMIT defaultSchemeChanged();
}

SchemeColors *Schemes::schemeForFile(const QString &scheme)
{
    QString schemeFile = SchemeColors::possibleSchemeFile(scheme);

    if (!schemeFile.isEmpty() && !m_schemes.contains(schemeFile)) {
        //! when this scheme file has not been loaded yet
        m_schemes[schemeFile] = new SchemeColors(this, schemeFile);
    }

    return m_schemes.contains(schemeFile) ? m_schemes[schemeFile] : nullptr;
}

SchemeColors *
Schemes::schemeForWindow(WindowId wid, bool fallbackToDefault)
{
    if (!m_windowScheme.contains(wid)) {
        return fallbackToDefault ? m_schemes.value(QStringLiteral("kdeglobals")) : nullptr;
    } else {
        return m_schemes[m_windowScheme[wid]];
    }

    return nullptr;
}

void
Schemes::setColorSchemeForWindow(WindowId wid, QString scheme)
{
    if (scheme == QLatin1String("kdeglobals") && !m_windowScheme.contains(wid)) {
        // default scheme does not have to be set
        return;
    }

    if (scheme == QLatin1String("kdeglobals")) {
        //! a window that previously had an explicit set scheme now is set back to default scheme
        m_windowScheme.remove(wid);
    } else {
        const QString schemeFile = SchemeColors::possibleSchemeFile(scheme);
        qCDebug(latteWm) << "Window color scheme file:" << wid << schemeFile;

        if (schemeFile.isEmpty()) {
            m_windowScheme.remove(wid);
        } else {
            if (!m_schemes.contains(schemeFile)) {
                //! when this scheme file has not been loaded yet
                m_schemes[schemeFile] = new SchemeColors(this, schemeFile);
            }

            m_windowScheme[wid] = schemeFile;
        }
    }

    Q_EMIT colorSchemeChanged(wid);
}

void
Schemes::clearColorSchemes()
{
    if (m_windowScheme.isEmpty()) {
        return;
    }

    const auto windowIds = m_windowScheme.keys();
    m_windowScheme.clear();

    for (const auto &windowId : windowIds) {
        Q_EMIT colorSchemeChanged(windowId);
    }

    updateDefaultScheme();
}
}
}
}
