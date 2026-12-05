/*
    SPDX-FileCopyrightText: 2017 Smith AR <audoban@openmailbox.org>
    SPDX-FileCopyrightText: 2019 Michail Vourlakos <mvourlakos@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <latte_debug.h>
#include <kconfigsync.h>
#include "manager.h"

// local
#include "pluginids.h"
#include "importer.h"
#include "syncedlaunchers.h"
#include "../infoview.h"
#include "../screenpool.h"
#include "../data/layoutdata.h"
#include "../data/generictable.h"
#include "../layout/abstractlayout.h"
#include "../layout/centrallayout.h"
#include "../layouts/storage.h"
#include "../settings/universalsettings.h"
#include "../templates/templatesmanager.h"
#include "../tools/commontools.h"

// Qt
#include <algorithm>
#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QLatin1String>

// KDE
#include <KMessageBox>
#include <KLocalizedString>
#include <KNotification>
#include <KPackage/Package>

namespace Latte {
namespace Layouts {

Manager::Manager(QObject *parent)
    : QObject(parent),
      m_importer(new Importer(this)),
      m_syncedLaunchers(new SyncedLaunchers(this))
{
    m_corona = qobject_cast<Latte::Corona *>(parent);
    //! needs to be created AFTER corona assignment
    m_synchronizer = new Synchronizer(this);

    if (m_corona) {
        connect(m_synchronizer, &Synchronizer::centralLayoutsChanged, this, &Manager::centralLayoutsChanged);
        connect(m_synchronizer, &Synchronizer::currentLayoutIsSwitching, this, &Manager::currentLayoutIsSwitching);
    }
}

Manager::~Manager()
{
    if (memoryUsage() == Latte::MemoryUsage::MultipleLayouts) {
        m_importer->setMultipleLayoutsStatus(Latte::MultipleLayouts::Paused);
    }

    m_importer->deleteLater();
    m_syncedLaunchers->deleteLater();

    // Corona coordinates the layout unload during shutdown.

    m_synchronizer->deleteLater();
}

void Manager::init()
{
    QDir layoutsDir(Layouts::Importer::layoutUserDir());
    bool firstRun = !layoutsDir.exists();

    int configVer = m_corona->universalSettings()->version();
    qCDebug(latteLayout) << "Universal Settings version : " << configVer;

    if (firstRun) {
        m_corona->universalSettings()->setVersion(2);
        m_corona->universalSettings()->setSingleModeLayoutName(i18n("My Layout"));

        // Match the original Latte default: a first-run installation is
        // enabled for XDG autostart. Later launches only read the entry's
        // state, so an explicit user disable is never overridden.
        if (!Layouts::Importer::autostartEntryExists()) {
            Layouts::Importer::enableAutostart();
        }

        //startup create what is necessary....
        if (!layoutsDir.exists()) {
            QDir(Latte::configPath()).mkdir(QStringLiteral("latte"));
        }

        QString defpath = m_corona->templatesManager()->newLayout(i18n("My Layout"), i18n(Templates::DEFAULTLAYOUTTEMPLATENAME));
        setOnAllActivities(Layout::AbstractLayout::layoutName(defpath));

        m_corona->templatesManager()->importSystemLayouts();
    } else if (configVer < 2 && !firstRun) {
        m_corona->universalSettings()->setVersion(2);

        bool isOlderVersion = m_importer->updateOldConfiguration();

        if (isOlderVersion) {
            qCDebug(latteLayout) << "Latte is updating its older configuration...";
            m_corona->templatesManager()->importSystemLayouts();
        } else {
            m_corona->universalSettings()->setSingleModeLayoutName(i18n("My Layout"));
        }
    }

    //! Custom Templates path creation
    QDir localTemplatesDir(Latte::configPath() + QLatin1String("/latte/templates"));

    if (!localTemplatesDir.exists()) {
        QDir(Latte::configPath() + QLatin1String("/latte")).mkdir(QStringLiteral("templates"));
    }

    //! Check if the multiple-layouts hidden file is present, add it if it isnt
    if (!QFile(Layouts::Importer::layoutUserFilePath(Layout::MULTIPLELAYOUTSHIDDENNAME())).exists()) {
        m_corona->templatesManager()->newLayout(QString(), Layout::MULTIPLELAYOUTSHIDDENNAME());
    }

    qCDebug(latteLayout) << "Latte is loading  its layouts...";

    m_synchronizer->initLayouts();
}

void Manager::unload()
{
    m_synchronizer->unloadLayouts();
}

Latte::Corona *Manager::corona()
{
    return m_corona;
}

Importer *Manager::importer()
{
    return m_importer;
}

SyncedLaunchers *Manager::syncedLaunchers() const
{
    return m_syncedLaunchers;
}

Synchronizer *Manager::synchronizer() const
{
    return m_synchronizer;
}

MemoryUsage::LayoutsMemory Manager::memoryUsage() const
{
    return m_corona->universalSettings()->layoutsMemoryUsage();
}

void Manager::setMemoryUsage(MemoryUsage::LayoutsMemory memoryUsage)
{
    m_corona->universalSettings()->setLayoutsMemoryUsage(memoryUsage);
}

QStringList Manager::centralLayoutsNames()
{
    return m_synchronizer->centralLayoutsNames();
}

QStringList Manager::currentLayoutsNames() const
{
    return m_synchronizer->currentLayoutsNames();
}

QStringList Manager::viewTemplateNames() const
{
    Latte::Data::GenericTable<Data::Generic> viewtemplates = m_corona->templatesManager()->viewTemplates();

    QStringList names;

    for (int i = 0; i < viewtemplates.rowCount(); ++i) {
        names << viewtemplates[i].name;
    }

    return names;
}

QStringList Manager::viewTemplateIds() const
{
    Latte::Data::GenericTable<Data::Generic> viewtemplates = m_corona->templatesManager()->viewTemplates();

    QStringList ids;

    for (int i = 0; i < viewtemplates.rowCount(); ++i) {
        ids << viewtemplates[i].id;
    }

    return ids;
}

Latte::Data::LayoutIcon Manager::iconForLayout(const QString &storedLayoutName) const
{
    Data::Layout l = m_synchronizer->data(storedLayoutName);
    return iconForLayout(l);
}

Latte::Data::LayoutIcon Manager::iconForLayout(const Data::Layout &layout) const
{
    Latte::Data::LayoutIcon _icon;

    if (!layout.icon.isEmpty()) {
        _icon.name = layout.icon;
        _icon.isBackgroundFile = false;
        return _icon;
    }

    _icon.name = QStringLiteral("user-desktop");
    _icon.isBackgroundFile = false;
    return _icon;
}

QList<CentralLayout *> Manager::currentLayouts() const
{
    return m_synchronizer->currentLayouts();
}

bool Manager::switchToLayout(QString layoutName,  MemoryUsage::LayoutsMemory newMemoryUsage)
{
    return m_synchronizer->switchToLayout(layoutName, newMemoryUsage);
}

void Manager::loadLayoutOnStartup(QString layoutName)
{
    /*   QStringList layouts = m_importer->checkRepairMultipleLayoutsLinkedFile();

       //! Latte didn't close correctly, maybe a crash
       if (layouts.size() > 0) {
           QDialog* dialog = new QDialog(nullptr);
           dialog->setWindowTitle(i18n("Multiple Layouts Startup Warning"));
           dialog->setObjectName(QStringLiteral("sorry"));
           dialog->setAttribute(Qt::WA_DeleteOnClose);

           auto buttonbox = new QDialogButtonBox(QDialogButtonBox::Ok);

           KMessageBox::createKMessageBox(dialog,
                                          buttonbox,
                                          QMessageBox::Warning,
                                          i18np("<b>Multiple Layouts based on Activities</b> mode did not close properly during the last session.<br/><br/>The following layout <b>[ %2 ]</b> had to be updated for consistency!",
                                                "<b>Multiple Layouts based on Activities</b> mode did not close properly during the last session.<br/><br/>The following layouts <b>[ %2 ]</b> had to be updated for consistency!",
                                                layouts.count(),
                                                layouts.join(", ")),
                                          QStringList(),
                                          QString(),
                                          0,
                                          KMessageBox::Options{KMessageBox::NoExec},
                                          QString());
           dialog->show();
       }*/

    m_synchronizer->switchToLayout(layoutName);
}

void Manager::moveView(QString originLayoutName, uint originViewId, QString destinationLayoutName)
{
    if (memoryUsage() != Latte::MemoryUsage::MultipleLayouts
        || originLayoutName.isEmpty()
        || destinationLayoutName.isEmpty()
        || originViewId <= 0
        || originLayoutName == destinationLayoutName) {
        return;
    }

    auto originlayout = m_synchronizer->layout(originLayoutName);
    auto destinationlayout = m_synchronizer->layout(destinationLayoutName);

    if (!originlayout || !destinationlayout || originlayout == destinationlayout) {
        return;
    }

    Plasma::Containment *originviewcontainment = originlayout->containmentForId(originViewId);
    Latte::View *originview = originlayout->viewForContainment(originViewId);

    if (!originviewcontainment) {
        return;
    }

    QList<Plasma::Containment *> origincontainments = originlayout->unassignFromLayout(originviewcontainment);

    if (origincontainments.size() > 0) {
        destinationlayout->assignToLayout(originview, origincontainments);
    }
}

void Manager::loadLatteLayout(QString layoutPath)
{
    qCDebug(latteLayout) << " -------------------------------------------------------------------- ";
    qCDebug(latteLayout) << " -------------------------------------------------------------------- ";

    if (m_corona->containments().size() > 0) {
        qCDebug(latteLayout) << "LOAD LATTE LAYOUT ::: There are still containments present !!!! :: " << m_corona->containments().size();
    }

    if (!layoutPath.isEmpty() && m_corona->containments().size() == 0) {
        cleanupOnStartup(layoutPath);
        qCDebug(latteLayout) << "LOADING CORONA LAYOUT:" << layoutPath;
        m_corona->loadLayout(layoutPath);
    }
}

void Manager::setOnAllActivities(QString layoutName)
{
    CentralLayout *central = m_synchronizer->centralLayout(layoutName);

    if (central) {
        central->setActivities(QStringList(Data::Layout::ALLACTIVITIESID));
    } else if (m_importer->layoutExists(layoutName)) {
        CentralLayout storage(this, m_importer->layoutUserFilePath(layoutName));
        storage.setActivities(QStringList(Data::Layout::ALLACTIVITIESID));
    }
}

void Manager::setOnActivities(QString layoutName, QStringList activities)
{
    CentralLayout *central = m_synchronizer->centralLayout(layoutName);

    if (central) {
        central->setActivities(activities);
    } else if (m_importer->layoutExists(layoutName)) {
        CentralLayout storage(this, m_importer->layoutUserFilePath(layoutName));
        storage.setActivities(activities);
    }
}

void Manager::cleanupOnStartup(QString path)
{
    Layouts::Storage::self()->removeAllClonedViews(path);

    KSharedConfigPtr filePtr = KSharedConfig::openConfig(path);

    KConfigGroup actionGroups = KConfigGroup(filePtr, QStringLiteral("ActionPlugins"));

    QStringList deprecatedActionGroup;

    for (const auto actionGroupNames = actionGroups.groupList(); const auto &actId : actionGroupNames) {
        QString pluginId = actionGroups.group(actId).readEntry(QStringLiteral("RightButton;NoModifier"), "");

        if (pluginId == QStringLiteral("org.kde.contextmenu")) {
            deprecatedActionGroup << actId;
        }
    }

    for (const auto &pId : std::as_const(deprecatedActionGroup)) {
        qCDebug(latteLayout) << "!!!!!!!!!!!!!!!!  !!!!!!!!!!!! !!!!!!! REMOVING :::: " << pId;
        actionGroups.group(pId).deleteGroup();
    }

    KConfigGroup containmentGroups = KConfigGroup(filePtr, QStringLiteral("Containments"));

    QStringList removeContaimentsList;

    for (const auto containmentGroupNames = containmentGroups.groupList(); const auto &cId : containmentGroupNames) {
        KConfigGroup containment = containmentGroups.group(cId);
        QString pluginId = containment.readEntry(QStringLiteral("plugin"), "");

        if (pluginId == QLatin1String(Latte::PluginId::kDesktopContainment)) { //!must remove ghost containments first
            removeContaimentsList << cId;
            continue;
        }

        if (pluginId == QStringLiteral("org.kde.latte.containment")) {
            KConfigGroup general = containment.group(QStringLiteral("General"));
            const QString appletOrder = general.readEntry(QStringLiteral("appletOrder"), QString());
            KConfigGroup applets = containment.group(QStringLiteral("Applets"));

            if (appletOrder.isEmpty()) {
                QStringList appletIds = applets.groupList();

                if (!appletIds.isEmpty()) {
                    std::sort(appletIds.begin(), appletIds.end(), [](const QString & lhs, const QString & rhs) {
                        bool lhsOk{false};
                        bool rhsOk{false};
                        const int lhsId = lhs.toInt(&lhsOk);
                        const int rhsId = rhs.toInt(&rhsOk);

                        if (lhsOk && rhsOk) {
                            return lhsId < rhsId;
                        }

                        return lhs < rhs;
                    });

                    const QString rebuiltOrder = appletIds.join(QStringLiteral(";"));
                    general.writeEntry(QStringLiteral("appletOrder"), rebuiltOrder);
                    Latte::syncConfig(general);
                    qWarning() << "Repaired missing appletOrder for containment" << cId << ":" << rebuiltOrder;
                }
            }

            const QStringList orderedAppletIds = general.readEntry(QStringLiteral("appletOrder"), QString()).split(QLatin1Char(';'), Qt::SkipEmptyParts);

            if (orderedAppletIds.size() == 2) {
                QString tasksAppletId;
                QString analogClockAppletId;

                for (const auto &aId : orderedAppletIds) {
                    const QString appletPluginId = applets.group(aId).readEntry(QStringLiteral("plugin"), QString());

                    if (appletPluginId == QLatin1String(Latte::PluginId::kPlasmoid)) {
                        tasksAppletId = aId;
                    } else if (appletPluginId == QLatin1String(Latte::PluginId::kAnalogClock)) {
                        analogClockAppletId = aId;
                    }
                }

                //! Migrate the legacy "Default Dock" template shape that bundled the analog clock in the same dock.
                //! On Plasma 6 this applet can dominate dock sizing and interfere with hover UX.
                if (!tasksAppletId.isEmpty() && !analogClockAppletId.isEmpty()
                    && tasksAppletId == QStringLiteral("2") && analogClockAppletId == QStringLiteral("3")) {
                    applets.group(analogClockAppletId).deleteGroup();
                    Latte::syncConfig(applets);
                    general.writeEntry(QStringLiteral("appletOrder"), tasksAppletId);
                    Latte::syncConfig(general);
                    qWarning() << "Removed legacy analog clock from default dock containment" << cId;
                }
            }
        }
    }

    for (const auto &cId : std::as_const(removeContaimentsList)) {
        containmentGroups.group(cId).deleteGroup();
    }

    Latte::syncConfig(containmentGroups);
    Latte::syncConfig(*filePtr);
}


void Manager::showAboutDialog()
{
    m_corona->aboutApplication();
}

void Manager::clearUnloadedContainmentsFromLinkedFile(QStringList containmentsIds, bool bypassChecks)
{
    if (!m_corona || (memoryUsage() == MemoryUsage::SingleLayout && !bypassChecks)) {
        return;
    }

    auto containments = m_corona->config()->group(QStringLiteral("Containments"));

    for (const auto &conId : containmentsIds) {
        qCDebug(latteLayout) << "unloads ::: " << conId;
        KConfigGroup containment = containments.group(conId);
        containment.deleteGroup();
        Latte::syncConfig(containment);
    }

    Latte::syncConfig(containments);
}

void Manager::showLatteSettingsDialog(int firstPage, bool toggleCurrentPage)
{
    if (!m_latteSettingsDialog) {
        // The dialog is intentionally a parentless singleton that is reused
        // across opens; it is destroyed via deleteLater() in
        // hideLatteSettingsDialog() during application quit.
        m_latteSettingsDialog = new Latte::Settings::Dialog::SettingsDialog(nullptr, m_corona);
    }

    m_latteSettingsDialog->show();

    if (m_latteSettingsDialog->isMinimized()) {
        m_latteSettingsDialog->showNormal();
    }

    if (toggleCurrentPage) {
        m_latteSettingsDialog->toggleCurrentPage();
    } else {
        m_latteSettingsDialog->setCurrentPage(firstPage);
    }

    m_latteSettingsDialog->activateWindow();
}

void Manager::hideLatteSettingsDialog()
{
    if (m_latteSettingsDialog) {
        m_latteSettingsDialog->deleteLater();
        m_latteSettingsDialog = nullptr;
    }
}

void Manager::showInfoWindow(QString info, int duration, QStringList activities)
{
    for (const auto screens = qGuiApp->screens(); const auto screen : screens) {
        InfoView *infoView = new InfoView(m_corona, info, screen);

        infoView->show();
        infoView->setOnActivities(activities);

        QTimer::singleShot(duration, infoView, [infoView]() {
            infoView->deleteLater();
        });
    }
}

}
}
