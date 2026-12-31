/*
    SPDX-FileCopyrightText: 2019 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <latte_debug.h>
#include <kconfigsync.h>
#include "indicator.h"
#include "../settings/dockpresetdefaults.h"

// local
#include "pluginids.h"
#include <coretypes.h>
#include "indicatorinfo.h"
#include "../containmentinterface.h"
#include "../view.h"
#include "../../lattecorona.h"
#include "../../indicator/factory.h"

// Qt
#include <QFileDialog>
#include <QQmlEngine>
#include <QQmlContext>
#include <QQmlPropertyMap>
#include <QFileInfo>
#include <QLatin1String>

// KDE
#include <KLocalizedString>
#include <KPluginMetaData>
#include <KDeclarative/ConfigPropertyMap>
#include <KDeclarative/QmlObjectSharedEngine>


namespace Latte {
namespace ViewPart {

Indicator::Indicator(Latte::View *parent)
    : QObject(parent),
      m_view(parent),
      m_info(new IndicatorPart::Info(this)),
      m_resources(new IndicatorPart::Resources(this))
{
    m_configSyncTimer.setSingleShot(true);
    m_configSyncTimer.setInterval(500);
    connect(&m_configSyncTimer, &QTimer::timeout, this, &Indicator::flushConfig);

    m_corona = qobject_cast<Latte::Corona *>(m_view->corona());
    loadConfig();

    connect(this, &Indicator::enabledChanged, this, &Indicator::saveConfig);
    connect(this, &Indicator::pluginChanged, this, &Indicator::saveConfig);

    connect(m_view->extendedInterface(), &ContainmentInterface::hasLatteTasksChanged, this, &Indicator::latteTasksArePresentChanged);

    connect(m_view, &Latte::View::indicatorPluginChanged, this, [this](const QString & indicatorId) {
        if (m_corona && m_corona->indicatorFactory()->isCustomType(indicatorId)) {
            Q_EMIT customPluginsChanged();
        }
    });

    connect(m_view, &Latte::View::indicatorPluginRemoved, this, [this](const QString & indicatorId) {
        if (m_corona && m_type == indicatorId && !m_corona->indicatorFactory()->pluginExists(indicatorId)) {
            setType(QStringLiteral("org.kde.latte.default"));
        }

        if (m_corona && m_corona->indicatorFactory()->isCustomType(indicatorId)) {
            Q_EMIT customPluginsChanged();
        }
    });

    load(m_type);

    loadPlasmaComponent();

    QTimer::singleShot(0, this, &Indicator::ensureStyleConfigConnection);
}

Indicator::~Indicator()
{
    m_configSyncTimer.stop();
    unloadIndicators();
    saveConfig();

    if (m_component) {
        m_component->deleteLater();
    }

    if (m_configLoader) {
        m_configLoader->deleteLater();
    }

    if (m_configuration) {
        m_configuration->deleteLater();
    }

    if (m_info) {
        m_info->deleteLater();
    }
}

bool Indicator::enabled() const
{
    return m_enabled;
}

void Indicator::setEnabled(bool enabled)
{
    if (m_enabled == enabled) {
        return;
    }

    m_enabled = enabled;
    Q_EMIT enabledChanged();
}

bool Indicator::enabledForApplets() const
{
    return m_enabledForApplets;
}

void Indicator::setEnabledForApplets(bool enabled)
{
    if (m_enabledForApplets == enabled) {
        return;
    }

    m_enabledForApplets = enabled;
    Q_EMIT enabledForAppletsChanged();
}

bool Indicator::isCustomIndicator() const
{
    return m_corona->indicatorFactory()->isCustomType(type());
}

bool Indicator::latteTasksArePresent()
{
    return m_view->extendedInterface()->hasLatteTasks();
}

bool Indicator::pluginIsReady()
{
    return m_pluginIsReady;
}

bool Indicator::isModernDockStyle() const
{
    if (!m_view || !m_view->containment()) {
        return false;
    }

    // The legacy property name is part of the indicator options API.
    // Read the live plasmoid configuration map and fall back to the preset label
    // for -1 options, matching QML presetOptionEnabled exactly.
    QVariant option;
    QVariant style;
    if (m_styleConfigMap) {
        option = m_styleConfigMap->value(QStringLiteral("compactIndicators"));
        style = m_styleConfigMap->value(QStringLiteral("dockStyle"));
    } else {
        const auto general = m_view->containment()->config().group(QStringLiteral("General"));
        option = general.readEntry(QStringLiteral("compactIndicators"), -1);
        style = general.readEntry(QStringLiteral("dockStyle"), QStringLiteral("Classic"));
    }

    return Config::DockPreset::resolveStyleOption(option, style);
}

void Indicator::ensureStyleConfigConnection()
{
    if (m_styleConfigMap) {
        return;
    }

    if (m_view && m_view->containment()) {
        m_styleConfigMap = qobject_cast<QQmlPropertyMap *>(m_view->containment()->property("configuration").value<QObject *>());
    }

    if (!m_styleConfigMap && m_view && m_view->rootObject()) {
        QQmlEngine *engine = qmlEngine(m_view->rootObject());
        QQmlContext *ctx = engine ? engine->contextForObject(m_view->rootObject()) : nullptr;
        while (ctx && !m_styleConfigMap) {
            QObject *pl = ctx->contextProperty(QStringLiteral("plasmoid")).value<QObject *>();
            if (pl) {
                m_styleConfigMap = qobject_cast<QQmlPropertyMap *>(pl->property("configuration").value<QObject *>());
            }
            ctx = ctx->parentContext();
        }
    }

    if (!m_styleConfigMap) {
        if (m_styleConfigAttempts < 50) {
            ++m_styleConfigAttempts;
            QTimer::singleShot(200, this, &Indicator::ensureStyleConfigConnection);
        }
        return;
    }

    connect(m_styleConfigMap, &QQmlPropertyMap::valueChanged, this, [this](const QString &key, const QVariant &) {
        if (key == QLatin1String("compactIndicators") || key == QLatin1String("dockStyle")) {
            Q_EMIT isModernDockStyleChanged();
        }
    });
    Q_EMIT isModernDockStyleChanged();
}

void Indicator::setPluginIsReady(bool ready)
{
    if (m_pluginIsReady == ready) {
        return;
    }

    m_pluginIsReady = ready;
    Q_EMIT pluginIsReadyChanged();
}

int Indicator::index(const QString &type)
{
    if (type == QLatin1String(Latte::PluginId::kDefaultIndicator)) {
        return 0;
    } else if (type == QLatin1String(Latte::PluginId::kPlasmaTabStyleIndicator)) {
        return 1;
    } else if (customPluginIds().contains(type)) {
        return 2 + customPluginIds().indexOf(type);
    }

    return -1;
}

QString Indicator::type() const
{
    return m_type;
}

void Indicator::setType(QString type)
{
    if (type == QLatin1String(Latte::PluginId::kPlasmaIndicator)) {
        type = QStringLiteral("org.kde.latte.default");
    }

    if (m_type == type) {
        return;
    }

    load(type);
}

QString Indicator::customType() const
{
    return m_customType;
}

void Indicator::setCustomType(QString type)
{
    if (m_customType == type) {
        return;
    }

    m_customType = type;
    Q_EMIT customPluginChanged();
}

int Indicator::customPluginsCount() const
{
    return m_corona->indicatorFactory()->customPluginsCount();
}

QString Indicator::uiPath() const
{
    return m_corona->indicatorFactory()->uiPath(m_type);
}

QStringList Indicator::customPluginIds() const
{
    return m_corona->indicatorFactory()->customPluginIds();
}

QStringList Indicator::customPluginNames() const
{
    return m_corona->indicatorFactory()->customPluginNames();
}

QStringList Indicator::customLocalPluginIds() const
{
    return m_corona->indicatorFactory()->customLocalPluginIds();
}

IndicatorPart::Info *Indicator::info() const
{
    return m_info;
}

IndicatorPart::Resources *Indicator::resources() const
{
    return m_resources;
}

QQmlComponent *Indicator::component() const
{
    //! Create the indicator component lazily on first access instead of at
    //! construction time. The org.kde.plasma.plasmoid QML module is only
    //! registered by PlasmaQuick once the first AppletQuickItem exists, so
    //! creating the component early (View construction happens before any
    //! applet item) fails on Plasma 6.3 with "module is not installed".
    //! By the time the containment QML instantiates the Indicators ability
    //! the module is registered and the import resolves.
    if (!m_component) {
        const QString uiPath = m_metadata.value(QStringLiteral("X-Latte-MainScript"));

        if (!uiPath.isEmpty()) {
            const QString fullPath = m_pluginPath + QLatin1String("/package/") + uiPath;
            m_component = new QQmlComponent(containmentViewEngine(m_view).get(), fullPath);
        }
    }

    return m_component;
}

QQmlComponent *Indicator::plasmaComponent() const
{
    //! Same lazy creation as component(): the plasma tab style indicator
    //! package runs in the same engine and must not be created before the
    //! plasmoid QML module is registered.
    if (!m_plasmaComponent) {
        KPluginMetaData metadata = m_corona->indicatorFactory()->metadata(QStringLiteral("org.kde.latte.plasmatabstyle"));
        QString uiPath = metadata.value(QStringLiteral("X-Latte-MainScript"));

        if (!uiPath.isEmpty()) {
            uiPath = QFileInfo(metadata.fileName()).absolutePath() + QLatin1String("/package/") + uiPath;
            m_plasmaComponent = new QQmlComponent(containmentViewEngine(m_view).get(), uiPath);
        }
    }

    return m_plasmaComponent;
}

QObject *Indicator::configuration() const
{
    return m_configuration;
}

void Indicator::load(QString type)
{
    KPluginMetaData metadata = m_corona->indicatorFactory()->metadata(type);

    if (metadata.isValid()) {
        //! remove all previous indicators
        setPluginIsReady(false);

        m_metadata = metadata;
        m_type = type;
        m_pluginPath = QFileInfo(m_metadata.fileName()).absolutePath();

        if (m_corona && m_corona->indicatorFactory()->isCustomType(type)) {
            setCustomType(type);
        }

        updateScheme();
        updateComponent();

        Q_EMIT pluginChanged();

        //! create all indicators with the new type
        setPluginIsReady(true);
    } else if (type != QStringLiteral("org.kde.latte.default")) {
        qCDebug(latteIndicator) << " Indicator metadata are not valid : " << type;
        setType(QStringLiteral("org.kde.latte.default"));
    }
}

void Indicator::updateComponent()
{
    auto prevComponent = m_component;
    //! drop the old component and let component() recreate it lazily
    m_component = nullptr;

    if (prevComponent) {
        prevComponent->deleteLater();
    }
}

void Indicator::loadPlasmaComponent()
{
    auto prevComponent = m_plasmaComponent;
    //! drop the old component and let plasmaComponent() recreate it lazily
    m_plasmaComponent = nullptr;

    if (prevComponent) {
        prevComponent->deleteLater();
    }

    Q_EMIT plasmaComponentChanged();
}

void Indicator::unloadIndicators()
{
    setPluginIsReady(false);
}

void Indicator::updateScheme()
{
    auto prevConfigLoader = m_configLoader;
    auto prevConfiguration = m_configuration;

    QString xmlPath = m_metadata.value(QStringLiteral("X-Latte-ConfigXml"));

    if (!xmlPath.isEmpty()) {
        QFile file(m_pluginPath + QLatin1String("/package/") + xmlPath);
        m_configLoader = new KConfigLoader(m_view->containment()->config().group(QStringLiteral("Indicator")).group(m_metadata.pluginId()), &file);
        m_configuration = new KDeclarative::ConfigPropertyMap(m_configLoader, this);

        // In KF6, KConfigPropertyMap dropped autosave on property assignment,
        // keeping changes in-memory until writeConfig() is explicitly called.
        // Without writeConfig(), m_configLoader never writes dirty items to the
        // underlying containment Indicator KConfigGroup, causing a config sync
        // to flush an empty group and resetting all indicator settings on restart.
        connect(m_configuration, &QQmlPropertyMap::valueChanged, this, [this]() {
            m_configSyncTimer.start();
        });
    } else {
        m_configLoader = nullptr;
        m_configuration = nullptr;
    }

    if (prevConfigLoader) {
        prevConfigLoader->deleteLater();
    }

    if (prevConfiguration) {
        m_configSyncTimer.stop();
        prevConfiguration->writeConfig();
        if (m_view && m_view->containment()) {
            auto config = m_view->containment()->config().group(QStringLiteral("Indicator"));
            Latte::syncConfig(config);
        }
        prevConfiguration->deleteLater();
    }

    Q_EMIT configurationChanged();
}

bool
Indicator::restoreDefaults()
{
    setType(QStringLiteral("org.kde.latte.default"));
    if (!m_configLoader || !m_configuration) {
        return false;
    }
    QStringList keys;
    // Keep the returned item list as a const snapshot: iterating the temporary
    // through a mutable range iterator detaches Qt's implicitly shared list.
    const auto items = m_configLoader->items();
    for (const auto *item : items) {
        keys.append(item->name());
    }
    const bool restored = Config::DockPreset::restore(m_configLoader, m_configuration, keys, KConfigGroup());
    if (restored) {
        setEnabled(true);
        setEnabledForApplets(true);
        setCustomType(QString());
        saveConfig();
    }
    return restored;
}

void Indicator::loadConfig()
{
    auto config = m_view->containment()->config().group(QStringLiteral("Indicator"));
    m_customType = config.readEntry(QStringLiteral("customType"), QString());
    m_enabled = config.readEntry(QStringLiteral("enabled"), true);
    m_type = config.readEntry(QStringLiteral("type"), "org.kde.latte.default");

    if (m_type == QLatin1String(Latte::PluginId::kPlasmaIndicator)) {
        m_type = QStringLiteral("org.kde.latte.default");
    }
}

void Indicator::saveConfig()
{
    m_configSyncTimer.stop();
    if (m_configuration) {
        m_configuration->writeConfig();
    }

    auto config = m_view->containment()->config().group(QStringLiteral("Indicator"));
    config.writeEntry(QStringLiteral("customType"), m_customType);
    config.writeEntry(QStringLiteral("enabled"), m_enabled);
    config.writeEntry(QStringLiteral("type"), m_type);
    Latte::syncConfig(config);
}

void Indicator::flushConfig()
{
    if (m_configuration) {
        m_configuration->writeConfig();
    }

    if (m_view && m_view->containment()) {
        auto config = m_view->containment()->config().group(QStringLiteral("Indicator"));
        Latte::syncConfig(config);
    }
}

}
}
