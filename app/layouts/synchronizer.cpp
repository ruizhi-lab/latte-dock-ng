/*
    SPDX-FileCopyrightText: 2019 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <latte_debug.h>
#include "synchronizer.h"

//! local
#include <config-latte.h>
#include "importer.h"
#include "manager.h"
#include "../apptypes.h"
#include "../screenpool.h"
#include "../data/layoutdata.h"
#include "../lattecorona.h"
#include "../layout/centrallayout.h"
#include "../layout/genericlayout.h"
#include "../settings/universalsettings.h"
#include "../templates/templatesmanager.h"
#include "../view/view.h"
#include "../view/visibilitymanager.h"

// Qt
#include <QDir>
#include <QFile>
#include <QStringList>

// Plasma
#include <Plasma/Containment>

// KDE
#include <KActivities/Consumer>
#include <KActivities/Controller>

#define LAYOUTSINITINTERVAL 350

namespace Latte {
namespace Layouts {

Synchronizer::Synchronizer(QObject *parent)
    : QObject(parent),
      m_activitiesController(new KActivities::Controller(this))
{
    m_manager = qobject_cast<Manager *>(parent);

    connect(this, &Synchronizer::layoutsChanged, this, &Synchronizer::reloadAssignedLayouts);

    //! KActivities tracking
    connect(m_manager->corona()->activitiesConsumer(), &KActivities::Consumer::activityRemoved,
            this, &Synchronizer::onActivityRemoved);

    connect(m_manager->corona()->activitiesConsumer(), &KActivities::Consumer::currentActivityChanged,
    this, [&]() {
        if (m_manager->memoryUsage() == MemoryUsage::MultipleLayouts) {
            syncMultipleLayoutsToActivities();
        }
    });

    connect(m_manager->corona()->activitiesConsumer(), &KActivities::Consumer::activitiesChanged,
    this, [&](const QStringList &) {
        if (m_manager->memoryUsage() == MemoryUsage::MultipleLayouts) {
            syncMultipleLayoutsToActivities();
        }
    });

    m_singleModeInitTimer.setSingleShot(true);
    m_singleModeInitTimer.setInterval(LAYOUTSINITINTERVAL);
    connect(&m_singleModeInitTimer, &QTimer::timeout, this, &Synchronizer::completeSingleModeInit);
}

Synchronizer::~Synchronizer()
{
}

KActivities::Controller *Synchronizer::activitiesController() const
{
    return m_activitiesController;
}

bool Synchronizer::latteViewExists(Latte::View *view) const
{
    for (const auto layout : m_centralLayouts) {
        for (const auto views = layout->latteViews(); const auto &v : views) {
            if (v == view) {
                return true;
            }
        }
    }

    return false;
}

bool Synchronizer::layoutExists(QString layoutName) const
{
    return m_layouts.containsName(layoutName);
}


bool Synchronizer::isAssigned(QString layoutName) const
{
    for (const auto &assignedNames : m_assignedLayouts) {
        if (assignedNames.contains(layoutName)) {
            return true;
        }
    }

    return false;
}

int Synchronizer::centralLayoutPos(QString id) const
{
    for (int i = 0; i < m_centralLayouts.size(); ++i) {
        CentralLayout *layout = m_centralLayouts.at(i);

        if (layout->name() == id) {
            return i;
        }
    }

    return -1;
}

QString Synchronizer::layoutPath(QString layoutName)
{
    QString path = Layouts::Importer::layoutUserFilePath(layoutName);

    if (!QFile(path).exists()) {
        path = QString();
    }

    return path;
}

QStringList Synchronizer::activities()
{
    return m_manager->corona()->activitiesConsumer()->activities();
}

QStringList Synchronizer::freeActivities()
{
    QStringList frees = activities();

    for (auto assigned = m_assignedLayouts.keyBegin(); assigned != m_assignedLayouts.keyEnd(); ++assigned) {
        frees.removeAll(*assigned);
    }

    return frees;
}

QStringList Synchronizer::runningActivities()
{
    return m_manager->corona()->activitiesConsumer()->activities();
}

QStringList Synchronizer::freeRunningActivities()
{
    QStringList fActivities;

    for (const auto activityIds = runningActivities(); const auto &activity : activityIds) {
        if (!m_assignedLayouts.contains(activity)) {
            fActivities.append(activity);
        }
    }

    return fActivities;
}

QStringList Synchronizer::validActivities(const QStringList &layoutActivities)
{
    QStringList valids;
    QStringList allactivities = activities();

    for (const auto &activity : layoutActivities) {
        if (allactivities.contains(activity)) {
            valids << activity;
        }
    }

    return valids;
}

QStringList Synchronizer::centralLayoutsNames()
{
    QStringList names;

    if (m_manager->memoryUsage() == MemoryUsage::SingleLayout) {
        if (m_centralLayouts.count() > 0) {
            names << m_centralLayouts.at(0)->name();
        }
    } else {
        for (int i = 0; i < m_centralLayouts.size(); ++i) {
            CentralLayout *layout = m_centralLayouts.at(i);
            names << layout->name();
        }
    }

    return names;
}

QStringList Synchronizer::currentLayoutsNames() const
{
    QList<CentralLayout *> currents = currentLayouts();
    QStringList currentNames;

    for (int i = 0; i < currents.size(); ++i) {
        CentralLayout *layout = currents.at(i);
        currentNames << layout->name();
    }

    return currentNames;
}

QStringList Synchronizer::layouts() const
{
    return m_layouts.names();
}

QStringList Synchronizer::menuLayouts() const
{
    QStringList menulayouts;

    for (int i = 0; i < m_layouts.rowCount(); ++i) {
        if (!m_layouts[i].isShownInMenu) {
            continue;
        }

        menulayouts << m_layouts[i].name;
    }

    for (const auto layout : m_centralLayouts) {
        if (!menulayouts.contains(layout->name())) {
            menulayouts.prepend(layout->name());
        }
    }

    menulayouts.sort(Qt::CaseInsensitive);

    return menulayouts;
}

void Synchronizer::setIsSingleLayoutInDeprecatedRenaming(const bool &enabled)
{
    m_isSingleLayoutInDeprecatedRenaming = enabled;
}

Data::Layout Synchronizer::data(const QString &storedLayoutName) const
{
    Data::Layout l;

    if (m_layouts.containsName(storedLayoutName)) {
        QString lid = m_layouts.idForName(storedLayoutName);
        return m_layouts[lid];
    }

    return l;
}

Data::LayoutsTable Synchronizer::layoutsTable() const
{
    return m_layouts;
}

void Synchronizer::setLayoutsTable(const Data::LayoutsTable &table)
{
    if (m_layouts == table) {
        return;
    }

    m_layouts = table;
    Q_EMIT layoutsChanged();
}

void Synchronizer::updateLayoutsTable()
{
    for (int i = 0; i < m_centralLayouts.size(); ++i) {
        CentralLayout *layout = m_centralLayouts.at(i);

        if (m_layouts.containsId(layout->file())) {
            m_layouts[layout->file()] = layout->data();
        }
    }

    for (int i = 0; i < m_layouts.rowCount(); ++i) {
        if ((m_layouts[i].errors > 0 || m_layouts[i].warnings > 0) && !m_layouts[i].isActive) {
            CentralLayout central(this, m_layouts[i].id);
            m_layouts[i].errors = central.errors().count();
            m_layouts[i].warnings = central.warnings().count();
        }
    }
}

CentralLayout *Synchronizer::centralLayout(QString layoutname) const
{
    for (int i = 0; i < m_centralLayouts.size(); ++i) {
        CentralLayout *layout = m_centralLayouts.at(i);

        if (layout->name() == layoutname) {
            return layout;
        }
    }

    return nullptr;
}

bool Synchronizer::borderlessMaximizedEnabled() const
{
    const auto layouts = currentLayouts();
    for (const auto layout : layouts) {
        if (layout->disableBordersForMaximizedWindows()) {
            return true;
        }
    }

    return false;
}

QList<CentralLayout *> Synchronizer::currentLayouts() const
{
    QList<CentralLayout *> layouts;
    layouts.clear();

    if (m_centralLayouts.isEmpty()) {
        return layouts;
    }

    if (m_manager->memoryUsage() == MemoryUsage::SingleLayout) {
        layouts << m_centralLayouts[0];
    } else {
        for (auto layout : m_centralLayouts) {
            if (layout->isOnAllActivities() || layout->appliedActivities().contains(m_manager->corona()->activitiesConsumer()->currentActivity())) {
                layouts << layout;
            }
        }
    }

    return layouts;
}

QList<CentralLayout *> Synchronizer::centralLayoutsForActivity(const QString activityid) const
{
    QList<CentralLayout *> layouts;

    if (m_manager->memoryUsage() == MemoryUsage::SingleLayout && m_centralLayouts.count() >= 1) {
        layouts << m_centralLayouts.at(0);
    } else {
        for (auto layout : m_centralLayouts) {
            if (layout->isOnAllActivities() || layout->appliedActivities().contains(activityid)) {
                layouts << layout;
            }
        }
    }

    return layouts;
}

QList<Latte::View *> Synchronizer::currentViews() const
{
    QList<Latte::View *> views;

    for (const auto currents = currentLayouts(); auto layout : currents) {
        views << layout->latteViews();
    }

    return views;
}

QList<Latte::View *> Synchronizer::currentOriginalViews() const
{
    QList<Latte::View *> views;

    for (const auto currents = currentLayouts(); auto layout : currents) {
        views << layout->onlyOriginalViews();
    }

    return views;
}

QList<Latte::View *> Synchronizer::currentViewsWithPlasmaShortcuts() const
{
    QList<Latte::View *> views;

    for (const auto currents = currentLayouts(); auto layout : currents) {
        views << layout->viewsWithPlasmaShortcuts();
    }

    return views;
}

QList<Latte::View *> Synchronizer::sortedCurrentViews() const
{
    return Layout::GenericLayout::sortedLatteViews(currentViews(), m_manager->corona()->screenPool()->primaryScreen());
}

QList<Latte::View *> Synchronizer::sortedCurrentOriginalViews() const
{
    return Layout::GenericLayout::sortedLatteViews(currentOriginalViews(), m_manager->corona()->screenPool()->primaryScreen());
}

QList<Latte::View *> Synchronizer::viewsBasedOnActivityId(const QString &id) const
{
    QList<Latte::View *> views;

    for (const auto layoutsForActivity = centralLayoutsForActivity(id); auto layout : layoutsForActivity) {
        if (m_centralLayouts.contains(layout)) {
            views << layout->latteViews();
        }
    }

    return views;
}

Layout::GenericLayout *Synchronizer::layout(QString layoutname) const
{
    Layout::GenericLayout *l = centralLayout(layoutname);

    return l;
}

int Synchronizer::screenForContainment(Plasma::Containment *containment)
{
    for (auto layout : std::as_const(m_centralLayouts)) {
        if (layout->contains(containment)) {
            return layout->screenForContainment(containment);
        }
    }

    return -1;
}

Latte::View *Synchronizer::viewForContainment(uint id)
{
    for (auto layout : std::as_const(m_centralLayouts)) {
        Latte::View *view = layout->viewForContainment(id);

        if (view) {
            return view;
        }
    }

    return nullptr;
}

Latte::View *Synchronizer::viewForContainment(Plasma::Containment *containment)
{
    for (auto layout : std::as_const(m_centralLayouts)) {
        Latte::View *view = layout->viewForContainment(containment);

        if (view) {
            return view;
        }
    }

    return nullptr;
}

void Synchronizer::addLayout(CentralLayout *layout)
{
    if (!m_centralLayouts.contains(layout)) {
        m_centralLayouts.append(layout);
    }
}

void Synchronizer::onActivityRemoved(const QString &activityid)
{
    if (!m_assignedLayouts.contains(activityid)) {
        return;
    }

    //! remove any other explicit set layouts for the current activity
    QStringList explicits = m_assignedLayouts[activityid];

    for (const auto &explicitlayoutname : explicits) {
        //! an unknown name gives an empty id from idForName(), and the row lookup below would read outside the table
        if (!m_layouts.containsName(explicitlayoutname)) {
            continue;
        }

        QString explicitlayoutid = m_layouts.idForName(explicitlayoutname);

        m_layouts[explicitlayoutid].activities.removeAll(activityid);
        m_manager->setOnActivities(explicitlayoutname, m_layouts[explicitlayoutid].activities);
        Q_EMIT layoutActivitiesChanged(m_layouts[explicitlayoutid]);
    }

    QStringList freelayoutnames;

    if (m_assignedLayouts.contains(Data::Layout::FREEACTIVITIESID)) {
        freelayoutnames = m_assignedLayouts[Data::Layout::FREEACTIVITIESID];
    }

    reloadAssignedLayouts();

    for (const auto &freelayoutname : std::as_const(freelayoutnames)) {
        //! inform free activities layouts that their activities probably changed
        CentralLayout *central = centralLayout(freelayoutname);

        if (central) {
            Q_EMIT central->activitiesChanged();
        }
    }
}

void Synchronizer::hideAllViews()
{
    for (const auto layout : std::as_const(m_centralLayouts)) {
        Q_EMIT currentLayoutIsSwitching(layout->name());
    }
}

void Synchronizer::setHelperWindowsSuspended(bool suspended)
{
    for (const auto layout : std::as_const(m_centralLayouts)) {
        const auto views = layout->latteViews();

        for (Latte::View *view : views) {
            if (auto *visibility = view->visibility()) {
                visibility->setHelperWindowsSuspended(suspended);
            }
        }
    }
}

void Synchronizer::syncActiveLayoutsToOriginalFiles()
{
    if (m_manager->memoryUsage() == MemoryUsage::MultipleLayouts) {
        for (const auto layout : std::as_const(m_centralLayouts)) {
            layout->syncToLayoutFile();
        }
    }
}

void Synchronizer::syncLatteViewsToScreens()
{
    for (const auto layout : std::as_const(m_centralLayouts)) {
        layout->syncLatteViewsToScreens();
    }
}

void Synchronizer::unloadCentralLayout(CentralLayout *layout)
{
    int pos = m_centralLayouts.indexOf(layout);

    if (pos >= 0) {
        CentralLayout *central = m_centralLayouts.takeAt(pos);

        if (m_multipleModeInitialized && !m_manager->corona()->inQuit()) {
            central->syncToLayoutFile(true);
        }

        central->unloadLatteViews();
        central->unloadContainments();

        if (m_multipleModeInitialized && !m_manager->corona()->inQuit()) {
            m_manager->clearUnloadedContainmentsFromLinkedFile(central->unloadedContainmentsIds(), true);
        }

        delete central;
    }
}

void Synchronizer::initLayouts()
{
    m_layouts.clear();

    QDir layoutDir(Layouts::Importer::layoutUserDir());
    QStringList filter;
    filter.append(QStringLiteral("*.layout.latte"));
    QStringList files = layoutDir.entryList(filter, QDir::Files | QDir::NoSymLinks);

    for (const auto &layout : std::as_const(files)) {
        if (layout.contains(Layout::MULTIPLELAYOUTSHIDDENNAME())) {
            //! IMPORTANT: DON'T ADD MultipleLayouts hidden file in layouts list
            continue;
        }

        QString layoutpath = layoutDir.absolutePath() + QLatin1String("/") + layout;
        onLayoutAdded(layoutpath);
    }

    Q_EMIT layoutsChanged();

    if (!m_isLoaded) {
        m_isLoaded = true;
        connect(m_manager->corona()->templatesManager(), &Latte::Templates::Manager::newLayoutAdded, this, &Synchronizer::onLayoutAdded);
        connect(m_manager->importer(), &Latte::Layouts::Importer::newLayoutAdded, this, &Synchronizer::onLayoutAdded);
    }
}

void Synchronizer::onLayoutAdded(const QString &layout)
{
    CentralLayout centrallayout(this, layout);
    m_layouts.insertBasedOnName(centrallayout.data());

    if (m_isLoaded) {
        Q_EMIT layoutsChanged();
    }
}

void Synchronizer::reloadAssignedLayouts()
{
    m_assignedLayouts.clear();

    for (int i = 0; i < m_layouts.rowCount(); ++i) {
        for (const auto &activity : std::as_const(m_layouts[i].activities)) {
            if (m_assignedLayouts.contains(activity)) {
                m_assignedLayouts[activity] << m_layouts[i].name;
            } else {
                m_assignedLayouts[activity] = QStringList(m_layouts[i].name);
            }
        }
    }
}

void Synchronizer::unloadLayouts()
{
    //! Unload all CentralLayouts
    int guard = 0;

    while (!m_centralLayouts.isEmpty() && guard++ < 10000) {
        CentralLayout *layout = m_centralLayouts.at(0);
        unloadCentralLayout(layout);
    }

    if (!m_centralLayouts.isEmpty()) {
        qWarning() << "unloadLayouts: iteration cap reached,"
                   << m_centralLayouts.size() << "central layouts still loaded";
    }

    m_multipleModeInitialized = false;
}

void Synchronizer::unloadPreloadedLayouts()
{
    QStringList currentnames;
    QStringList preloadednames = Layouts::Storage::self()->storedLayoutsInMultipleFile();

    for (auto l : std::as_const(m_centralLayouts)) {
        if (l) {
            currentnames << l->name();
        }
    }

    for (const auto &lname : std::as_const(preloadednames)) {
        if (!currentnames.contains(lname)) {
            Layouts::Storage::self()->moveToLayoutFile(lname);
        }
    }
}

bool Synchronizer::memoryInitialized() const
{
    return ((m_manager->memoryUsage() == MemoryUsage::SingleLayout && m_centralLayouts.size() > 0)
            || (m_manager->memoryUsage() == MemoryUsage::MultipleLayouts && m_multipleModeInitialized));
}

bool Synchronizer::initSingleMode(QString layoutName)
{
    QString layoutpath = layoutName.isEmpty() ? layoutPath(m_manager->corona()->universalSettings()->singleModeLayoutName()) : layoutPath(layoutName);

    if (layoutpath.isEmpty()) {
        qCDebug(latteLayout) << "Layout : " << layoutName << " was not found...";
        return false;
    }

    if (m_centralLayouts.size() > 0) {
        Q_EMIT currentLayoutIsSwitching(m_centralLayouts[0]->name());
    }

    m_pendingSingleLayoutName = layoutName;
    m_singleModeInitTimer.start();

    return true;
}

void Synchronizer::completeSingleModeInit()
{
    //! Runs asynchronously from the debounced timer because synchronous
    //! unload/reload can crash callers such as the Tasks context menu.
    const QString layoutName = m_pendingSingleLayoutName;
    const QString layoutpath = layoutName.isEmpty() ? layoutPath(m_manager->corona()->universalSettings()->singleModeLayoutName()) : layoutPath(layoutName);

    if (layoutpath.isEmpty() || m_manager->memoryUsage() != MemoryUsage::SingleLayout) {
        return;
    }

    qCDebug(latteLayout) << " ... initializing layout in single mode : " << layoutName << " - " << layoutpath;
    unloadPreloadedLayouts();
    unloadLayouts();

    //! load the main single layout/corona file
    CentralLayout *newLayout = new CentralLayout(this, layoutpath, layoutName);

    //! Order of initialization steps is very important and guarantees correct startup initialization
    //! Step1: corona is set for the layout
    //! Step2: containments from file are loaded into main corona
    //! Step3: layout connects to corona signals and slots
    //! Step4: layout is added in manager and is accessible for others to find
    //! Step5: layout is attaching its initial containmens and is now considered ACTIVE
    newLayout->setCorona(m_manager->corona()); //step1
    m_manager->loadLatteLayout(layoutpath);    //step2
    newLayout->initCorona();                   //step3
    addLayout(newLayout);                      //step4
    newLayout->initContainments();             //step5

    Q_EMIT centralLayoutsChanged();

    if (m_isSingleLayoutInDeprecatedRenaming) {
        QString deprecatedlayoutpath = layoutPath(m_manager->corona()->universalSettings()->singleModeLayoutName());

        if (!deprecatedlayoutpath.isEmpty()) {
            qCDebug(latteLayout) << "Removing Deprecated single layout after renaming:: " << m_manager->corona()->universalSettings()->singleModeLayoutName();
            QFile(deprecatedlayoutpath).remove();
        }

        m_isSingleLayoutInDeprecatedRenaming = false;
    }

    m_manager->corona()->universalSettings()->setSingleModeLayoutName(layoutName);
    m_manager->importer()->setMultipleLayoutsStatus(Latte::MultipleLayouts::Uninitialized);
    Q_EMIT initializationFinished();
}

bool Synchronizer::initMultipleMode(QString layoutName)
{
    if (m_multipleModeInitialized) {
        return false;
    }

    for (const auto layout : std::as_const(m_centralLayouts)) {
        Q_EMIT currentLayoutIsSwitching(layout->name());
    }

    //! this code must be called asynchronously because it can create crashes otherwise.
    //! Tasks plasmoid case that triggers layouts switching through its context menu
    QTimer::singleShot(LAYOUTSINITINTERVAL, this, [this, layoutName]() {
        qCDebug(latteLayout) << " ... initializing layout in multiple mode : " << layoutName ;
        unloadLayouts();

        QStringList layoutsinmultiplestorage = Layouts::Storage::self()->storedLayoutsInMultipleFile();
        qCDebug(latteLayout) << "Preloaded Multiple Layouts in Storage :: " << layoutsinmultiplestorage;

        m_manager->loadLatteLayout(layoutPath(QString(Layout::MULTIPLELAYOUTSHIDDENNAME())));

        m_multipleModeInitialized = true;

        Q_EMIT centralLayoutsChanged();

        if (!layoutName.isEmpty()) {
            switchToLayoutInMultipleModeBasedOnActivities(layoutName);
        }

        syncMultipleLayoutsToActivities(layoutsinmultiplestorage);
        m_manager->importer()->setMultipleLayoutsStatus(Latte::MultipleLayouts::Running);
        Q_EMIT initializationFinished();
    });

    return true;
}

bool Synchronizer::switchToLayoutInSingleMode(QString layoutName)
{
    if (!memoryInitialized() || m_manager->memoryUsage() != MemoryUsage::SingleLayout) {
        return false;
    }

    if (m_centralLayouts.size() > 0 && m_centralLayouts[0]->name() == layoutName) {
        return true;
    }

    return initSingleMode(layoutName);
}

bool Synchronizer::switchToLayoutInMultipleModeBasedOnActivities(const QString &layoutName)
{
    Data::Layout layoutdata;
    CentralLayout *central = centralLayout(layoutName);

    if (central) {
        layoutdata = central->data();
    } else if (m_layouts.containsName(layoutName)) {
        QString layoutid = m_layouts.idForName(layoutName);
        CentralLayout storagedlayout(this, layoutid);
        layoutdata = storagedlayout.data();

        //! an empty result means the stored file is missing; writing it would blank the row, and the
        //! later idForName() lookups would then read an empty id outside the table
        if (!layoutdata.isEmpty()) {
            m_layouts[layoutid] = layoutdata;
        }
    }

    if (layoutdata.isEmpty()) {
        return false;
    }

    QString switchToActivity;

    //! try to not remove activityids that belong to different machines that are not currently present
    QStringList validlayoutactivities = validActivities(layoutdata.activities);

    if (layoutdata.isOnAllActivities()) {
        //! no reason to switch in any activity;
    } else if (layoutdata.isForFreeActivities()) {
        //! free-activities case
        QStringList freerunningactivities = freeRunningActivities();

        if (freerunningactivities.count() > 0) {
            if (freerunningactivities.contains(layoutdata.lastUsedActivity)) {
                switchToActivity = layoutdata.lastUsedActivity;
            } else {
                switchToActivity = freerunningactivities[0];
            }
        } else {
            QStringList freepausedactivities = freeActivities();

            if (freepausedactivities.count() > 0) {
                switchToActivity = freepausedactivities[0];
            }
        }
    } else if (!validlayoutactivities.isEmpty())  {
        //! set on-explicit activities
        if (validlayoutactivities.contains(layoutdata.lastUsedActivity)) {
            switchToActivity = layoutdata.lastUsedActivity;
        } else {
            switchToActivity = validlayoutactivities[0];
        }
    } else if (validlayoutactivities.isEmpty() && m_layouts.containsName(layoutName)) {
        //! no-activities are set
        //! has not been set in any activities but nonetheless it is requested probably by the user
        //! requested layout is assigned explicitly in current activity and any remaining explicit layouts
        //! are removing current activity from their activities list
        QString layoutid = m_layouts.idForName(layoutName);
        QString currentactivityid = m_activitiesController->currentActivity();

        QStringList layoutIdsChanged;

        m_layouts[layoutid].activities.append(currentactivityid);
        m_manager->setOnActivities(layoutName, m_layouts[layoutid].activities);
        Q_EMIT layoutActivitiesChanged(m_layouts[layoutid]);

        layoutIdsChanged << layoutid;

        if (m_assignedLayouts.contains(currentactivityid)) {
            //! remove any other explicit set layouts for the current activity
            QStringList explicits = m_assignedLayouts[currentactivityid];

            for (const auto &explicitlayoutname : explicits) {
                //! same guard as in onActivityRemoved(): an unknown name must not reach operator[] with an empty id
                if (!m_layouts.containsName(explicitlayoutname)) {
                    continue;
                }

                QString explicitlayoutid = m_layouts.idForName(explicitlayoutname);

                m_layouts[explicitlayoutid].activities.removeAll(currentactivityid);
                m_manager->setOnActivities(explicitlayoutname, m_layouts[explicitlayoutid].activities);
                Q_EMIT layoutActivitiesChanged(m_layouts[explicitlayoutid]);
            }
        }

        QStringList freelayoutnames;

        if (m_assignedLayouts.contains(Data::Layout::FREEACTIVITIESID)) {
            freelayoutnames = m_assignedLayouts[Data::Layout::FREEACTIVITIESID];
        }

        reloadAssignedLayouts();

        for (const auto &freelayoutname : std::as_const(freelayoutnames)) {
            //! inform free activities layouts that their activities probably changed
            CentralLayout *central = centralLayout(freelayoutname);

            if (central) {
                Q_EMIT central->activitiesChanged();
            }
        }
    }

    if (!switchToActivity.isEmpty()) {
        if (!m_manager->corona()->activitiesConsumer()->activities().contains(switchToActivity)) {
            // startActivity removed in KF6; just switch directly
        }

        m_activitiesController->setCurrentActivity(switchToActivity);
    }

    return true;
}

bool Synchronizer::switchToLayoutInMultipleMode(QString layoutName)
{
    if (!memoryInitialized() || m_manager->memoryUsage() != MemoryUsage::MultipleLayouts) {
        return false;
    }

    CentralLayout *layout = centralLayout(layoutName);

    if (layout) {
        QStringList appliedActivities = layout->appliedActivities();
        QString nextActivity = !layout->lastUsedActivity().isEmpty() ? layout->lastUsedActivity() : appliedActivities[0];

        if (!appliedActivities.contains(m_manager->corona()->activitiesConsumer()->currentActivity())) {
            //! it means we are at a foreign activity and we can switch to correct one
            m_activitiesController->setCurrentActivity(nextActivity);
            return true;
        }
    } else {
        if (!layoutName.isEmpty()) {
            switchToLayoutInMultipleModeBasedOnActivities(layoutName);
        }

        syncMultipleLayoutsToActivities();
    }

    return true;
}


bool Synchronizer::switchToLayout(QString layoutName, MemoryUsage::LayoutsMemory newMemoryUsage)
{
    qCDebug(latteLayout) << " >>>>> SWITCHING >> " << layoutName << " __ from memory: " << m_manager->memoryUsage() << " to memory: " << newMemoryUsage;

    if (newMemoryUsage == MemoryUsage::Current) {
        newMemoryUsage = m_manager->memoryUsage();
    }

    if (!memoryInitialized() || newMemoryUsage != m_manager->memoryUsage()) {
        //! Initiate Layouts memory properly
        m_manager->setMemoryUsage(newMemoryUsage);

        return (newMemoryUsage == MemoryUsage::SingleLayout ? initSingleMode(layoutName) : initMultipleMode(layoutName));
    }

    if (m_manager->memoryUsage() == MemoryUsage::SingleLayout) {
        return switchToLayoutInSingleMode(layoutName);
    } else {
        return switchToLayoutInMultipleMode(layoutName);
    }
}

void Synchronizer::syncMultipleLayoutsToActivities(QStringList preloadedLayouts)
{
    qCDebug(latteLayout) << "   ----  --------- ------    syncMultipleLayoutsToActivities       -------   ";
    qCDebug(latteLayout) << "   ----  --------- ------    -------------------------------       -------   ";

    QStringList layoutNamesToUnload;
    QStringList layoutNamesToLoad;
    QStringList currentNames = centralLayoutsNames();

    //! discover OnAllActivities layouts
    if (m_assignedLayouts.contains(Data::Layout::ALLACTIVITIESID)) {
        layoutNamesToLoad << m_assignedLayouts[Data::Layout::ALLACTIVITIESID];
    }

    //! discover ForFreeActivities layouts
    if (m_assignedLayouts.contains(Data::Layout::FREEACTIVITIESID) && freeRunningActivities().count() > 0) {
        layoutNamesToLoad << m_assignedLayouts[Data::Layout::FREEACTIVITIESID];
    }

    //! discover layouts assigned to explicit activities based on running activities
    for (const auto activityIds = runningActivities(); const auto &activity : activityIds) {
        if (m_assignedLayouts.contains(activity)) {
            layoutNamesToLoad << m_assignedLayouts[activity];
        }
    }

    //! discover layouts that must be unloaded because of running activities changes
    for (const auto layout : std::as_const(m_centralLayouts)) {
        if (!layoutNamesToLoad.contains(layout->name())) {
            layoutNamesToUnload << layout->name();
        }
    }

    for (const auto &lname : std::as_const(preloadedLayouts)) {
        if (!layoutNamesToLoad.contains(lname)) {
            layoutNamesToUnload << lname;
        }
    }

    QString defaultForcedLayout;

    //! Safety
    if (layoutNamesToLoad.isEmpty()) {
        //! If no layout is found then force loading Default Layout
        QString layoutPath = m_manager->corona()->templatesManager()->newLayout(QString(), i18n(Templates::DEFAULTLAYOUTTEMPLATENAME));
        layoutNamesToLoad << Layout::AbstractLayout::layoutName(layoutPath);
        m_manager->setOnAllActivities(layoutNamesToLoad[0]);
        defaultForcedLayout = layoutNamesToLoad[0];
    }

    QStringList newlyActivatedLayouts;

    //! Add needed Layouts based on Activities settings
    for (const auto &layoutname : std::as_const(layoutNamesToLoad)) {
        if (!centralLayout(layoutname)) {
            CentralLayout *newLayout = new CentralLayout(this, QString(layoutPath(layoutname)), layoutname);

            if (newLayout) {
                qCDebug(latteLayout) << "ACTIVATING LAYOUT ::::: " << layoutname;

                //! Order of initialization steps is very important and guarantees correct startup initialization
                //! Step1: corona is set for the layout
                //! Step2: containments from the layout file are adjusted and are imported into main corona
                //! Step3: layout connects to corona signals and slots
                //! Step4: layout is added in manager and is accessible for others to find
                //! Step5: layout is attaching its initial containmens and is now considered ACTIVE
                newLayout->setCorona(m_manager->corona()); //step1

                if (!preloadedLayouts.contains(layoutname)) {
                    newLayout->importToCorona();           //step2
                }

                newLayout->initCorona();                   //step3
                addLayout(newLayout);                      //step4
                newLayout->initContainments();             //step5

                if (!defaultForcedLayout.isEmpty() && defaultForcedLayout == layoutname) {
                    Q_EMIT newLayoutAdded(newLayout->data());
                }

                newlyActivatedLayouts << newLayout->name();
            }
        }
    }

    if (newlyActivatedLayouts.count() > 0 && m_manager->corona()->universalSettings()->showInfoWindow()) {
        m_manager->showInfoWindow(i18np("Activating layout: <b>%2</b> ...",
                                        "Activating layouts: <b>%2</b> ...",
                                        newlyActivatedLayouts.count(),
                                        newlyActivatedLayouts.join(QStringLiteral(", "))),
                                  4000, QStringList(Data::Layout::ALLACTIVITIESID));
    }

    //! Unload no needed Layouts

    //! hide layouts that will be removed in the end
    if (!layoutNamesToUnload.isEmpty()) {
        for (const auto &layoutname : std::as_const(layoutNamesToUnload)) {
            Q_EMIT currentLayoutIsSwitching(layoutname);
        }

        QTimer::singleShot(LAYOUTSINITINTERVAL, this, [this, layoutNamesToUnload, preloadedLayouts]() {
            unloadLayouts(layoutNamesToUnload, preloadedLayouts);
        });
    }

    currentNames.sort();
    layoutNamesToLoad.sort();

    if (currentNames != layoutNamesToLoad) {
        Q_EMIT centralLayoutsChanged();
    }
}

void Synchronizer::unloadLayouts(const QStringList &layoutNames, const QStringList &preloadedLayouts)
{
    if (layoutNames.isEmpty()) {
        return;
    }

    //! Unload no needed Layouts
    for (const auto &layoutname : layoutNames) {
        CentralLayout *layout = centralLayout(layoutname);
        int posLayout = centralLayoutPos(layoutname);

        if (posLayout >= 0) {
            qCDebug(latteLayout) << "REMOVING LAYOUT ::::: " << layoutname;
            m_centralLayouts.removeAt(posLayout);

            if (!m_manager->corona()->inQuit()) {
                layout->syncToLayoutFile(true);
            }

            layout->unloadContainments();
            layout->unloadLatteViews();

            if (!m_manager->corona()->inQuit()) {
                m_manager->clearUnloadedContainmentsFromLinkedFile(layout->unloadedContainmentsIds());
            }

            delete layout;
        } else if (preloadedLayouts.contains(layoutname)) {
            Layouts::Storage::self()->moveToLayoutFile(layoutname);
            //! just make sure that
        }
    }

    Q_EMIT centralLayoutsChanged();
}

}
} // end of namespace
