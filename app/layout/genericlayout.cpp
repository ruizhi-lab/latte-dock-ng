/*
    SPDX-FileCopyrightText: 2019 Michail Vourlakos <mvourlakos@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <latte_debug.h>
#include "genericlayout.h"
#include "containmentscreenresolver.h"
#include "initialviewscreenresolver.h"

#include <algorithm>

// local
#include "abstractlayout.h"
#include "../apptypes.h"
#include "../lattecorona.h"
#include "../screenpool.h"
#include "../layouts/importer.h"
#include "../layouts/manager.h"
#include "../layouts/storage.h"
#include "../layouts/synchronizer.h"
#include "../shortcuts/shortcutstracker.h"
#include "../templates/templatesmanager.h"
#include "../view/clonedview.h"
#include "../view/originalview.h"
#include "../view/positioner.h"
#include "../view/view.h"

// Qt
#include <QDebug>
#include <QScreen>

// Plasma
#include <Plasma/Plasma>
#include <Plasma/Applet>
#include <Plasma/Containment>

// KDE
#include <KActionCollection>
#include <KConfigGroup>

namespace Latte {
namespace Layout {

GenericLayout::GenericLayout(QObject *parent, QString layoutFile, QString assignedName)
    : AbstractLayout(parent, layoutFile, assignedName)
{
}

GenericLayout::~GenericLayout()
{
}

Type GenericLayout::type() const
{
    return Type::Generic;
}

void GenericLayout::unloadContainments()
{
    if (!m_corona) {
        return;
    }

    qCDebug(latteLayout) << QStringLiteral("Layout - ") + name() + QStringLiteral(" : [unloadContainments]")
                         << "containments ::: " << m_containments.size()
                         << " ,latteViews in memory ::: " << m_latteViews.size()
                         << " ,hidden latteViews in memory :::  " << m_waitingLatteViews.size();

    for (const auto view : std::as_const(m_latteViews)) {
        view->disconnectSensitiveSignals();
    }

    for (const auto view : std::as_const(m_waitingLatteViews)) {
        view->disconnectSensitiveSignals();
    }

    m_unloadedContainmentsIds.clear();

    QList<Plasma::Containment *> subcontainments;

    //!identify subcontainments and unload them first
    for (const auto containment : std::as_const(m_containments)) {
        if (qobject_cast<Plasma::Applet *>(containment->parent())) {
            subcontainments.append(containment);
        }
    }

    while (!subcontainments.isEmpty()) {
        Plasma::Containment *sub = subcontainments.at(0);
        m_unloadedContainmentsIds << QString::number(sub->id());
        subcontainments.removeFirst();
        m_containments.removeAll(sub);
        delete sub;
    }

    while (!m_containments.isEmpty()) {
        Plasma::Containment *containment = m_containments.at(0);
        m_unloadedContainmentsIds << QString::number(containment->id());
        m_containments.removeFirst();
        delete containment;
    }
}

void GenericLayout::unloadLatteViews()
{
    if (!m_corona) {
        return;
    }

    qCDebug(latteLayout) << QStringLiteral("Layout - ") + name() + QStringLiteral(" : [unloadLatteViews]")
                         << "containments ::: " << m_containments.size()
                         << " ,latteViews in memory ::: " << m_latteViews.size()
                         << " ,hidden latteViews in memory :::  " << m_waitingLatteViews.size();

    //!disconnect signals in order to avoid crashes when the layout is unloading
    // lambda-based connects cannot be disconnected by signal pointer
    disconnect(this, &GenericLayout::activitiesChanged, this, &GenericLayout::updateLastUsedActivity);
    disconnect(m_corona->activitiesConsumer(), &KActivities::Consumer::currentActivityChanged, this, &GenericLayout::updateLastUsedActivity);

    for (const auto view : std::as_const(m_latteViews)) {
        view->disconnectSensitiveSignals();
    }

    for (const auto view : std::as_const(m_waitingLatteViews)) {
        view->disconnectSensitiveSignals();
    }

    qDeleteAll(m_latteViews);
    qDeleteAll(m_waitingLatteViews);
    m_latteViews.clear();
    m_waitingLatteViews.clear();
}

bool GenericLayout::blockAutomaticLatteViewCreation() const
{
    return m_blockAutomaticLatteViewCreation;
}

void GenericLayout::setBlockAutomaticLatteViewCreation(bool block)
{
    if (m_blockAutomaticLatteViewCreation == block) {
        return;
    }

    m_blockAutomaticLatteViewCreation = block;
}

bool GenericLayout::isActive() const
{
    return m_corona && m_hasInitializedContainments && (m_corona->layoutsManager()->synchronizer()->layout(m_layoutName) != nullptr);
}

bool GenericLayout::isCurrent()
{
    if (!m_corona) {
        return false;
    }

    return m_corona->layoutsManager()->currentLayoutsNames().contains(name());
}

bool GenericLayout::hasCorona() const
{
    return (m_corona != nullptr);
}

void GenericLayout::setCorona(Latte::Corona *corona)
{
    m_corona = corona;
}

QString GenericLayout::background() const
{
    return QString();
}

QString GenericLayout::textColor() const
{
    return AbstractLayout::textColor();
}

int GenericLayout::viewsCount(int screen) const
{
    if (!m_corona) {
        return 0;
    }

    QScreen *scr = m_corona->screenPool()->screenForId(screen);

    int views{0};

    for (const auto view : m_latteViews) {
        if (view && view->screen() == scr && !view->containment()->destroyed()) {
            ++views;
        }
    }

    return views;
}

int GenericLayout::viewsCount(QScreen *screen) const
{
    if (!m_corona) {
        return 0;
    }

    int views{0};

    for (const auto view : m_latteViews) {
        if (view && view->screen() == screen && !view->containment()->destroyed()) {
            ++views;
        }
    }

    return views;
}

int GenericLayout::viewsCount() const
{
    if (!m_corona) {
        return 0;
    }

    int views{0};

    for (const auto view : m_latteViews) {
        if (view && view->containment() && !view->containment()->destroyed()) {
            ++views;
        }
    }

    return views;
}

QList<Plasma::Types::Location> GenericLayout::freeEdges(QScreen *scr) const
{
    using Plasma::Types;
    QList<Types::Location> edges{Types::BottomEdge, Types::LeftEdge,
                                 Types::TopEdge, Types::RightEdge};

    if (!m_corona) {
        return edges;
    }

    for (const auto view : m_latteViews) {
        if (view && view->positioner()->currentScreenName() == scr->name()) {
            edges.removeOne(view->location());
        }
    }

    return edges;
}

QList<Plasma::Types::Location> GenericLayout::freeEdges(int screen) const
{
    using Plasma::Types;
    QList<Types::Location> edges{Types::BottomEdge, Types::LeftEdge,
                                 Types::TopEdge, Types::RightEdge};

    if (!m_corona) {
        return edges;
    }

    QScreen *scr = m_corona->screenPool()->screenForId(screen);

    for (const auto view : m_latteViews) {
        if (view && scr && view->positioner()->currentScreenName() == scr->name()) {
            edges.removeOne(view->location());
        }
    }

    return edges;
}

int GenericLayout::viewsWithTasks() const
{
    if (!m_corona) {
        return 0;
    }

    int result = 0;

    for (const auto view : m_latteViews) {
        if (view->extendedInterface()->hasLatteTasks() || view->extendedInterface()->hasPlasmaTasks()) {
            result++;
        }
    }

    return result;
}

QStringList GenericLayout::unloadedContainmentsIds()
{
    return m_unloadedContainmentsIds;
}

Latte::Corona *GenericLayout::corona() const
{
    return m_corona;
}

Types::ViewType GenericLayout::latteViewType(uint containmentId) const
{
    for (const auto view : m_latteViews) {
        if (view->containment() && view->containment()->id() == containmentId) {
            return view->type();
        }
    }

    for (const auto containment : m_containments) {
        if (containment->id() == containmentId) {
            const auto config = containment->config();
            const bool panelBehaviorEnabled =
                config.group(QStringLiteral("General")).readEntry(QStringLiteral("panelBehaviorEnabled"), false);
            const int savedType = config.readEntry(QStringLiteral("viewType"), static_cast<int>(Types::DockView));
            return panelBehaviorEnabled && savedType == Types::PanelView ? Types::PanelView : Types::DockView;
        }
    }

    return Types::DockView;
}

Latte::View *GenericLayout::highestPriorityView()
{
    QList<Latte::View *> views = sortedLatteViews();

    return (views.count() > 0 ? views[0] : nullptr);
}

Latte::View *GenericLayout::lastConfigViewFor()
{
    return m_lastConfigViewFor;
}

void GenericLayout::setLastConfigViewFor(Latte::View *view)
{
    if (m_lastConfigViewFor == view) {
        return;
    }

    m_lastConfigViewFor = view;

    if (view) {
        Q_EMIT lastConfigViewForChanged(view);
    }
}

void GenericLayout::onLastConfigViewChangedFrom(Latte::View *view)
{
    if (std::find(m_latteViews.cbegin(), m_latteViews.cend(), view) == m_latteViews.cend()) {
        setLastConfigViewFor(nullptr);
    }
}

Latte::View *GenericLayout::viewForContainment(uint id) const
{
    for (auto view : m_latteViews) {
        if (view && view->containment()->id() == id) {
            return view;
        }
    }

    for (auto view : m_waitingLatteViews) {
        if (view && view->containment()->id() == id) {
            return view;
        }
    }

    return nullptr;
}

Plasma::Containment *GenericLayout::containmentForId(uint id) const
{
    for (auto containment : m_containments) {
        if (containment->id() == id) {
            return containment;
        }
    }

    return nullptr;
}

bool GenericLayout::contains(Plasma::Containment *containment) const
{
    return m_containments.contains(containment);
}

int GenericLayout::screenForContainment(Plasma::Containment *containment)
{
    if (!containment) {
        return -1;
    }

    const QString containmentId = QString::number(containment->id());
    std::optional<PendingContainmentScreen> pending;
    if (m_pendingContainmentUpdates.containsId(containmentId)) {
        const auto &update = m_pendingContainmentUpdates[containmentId];
        pending = PendingContainmentScreen{ update.onPrimary, update.screen };
    }

    // The pending table wins before either live view map is read. When absent,
    // the live map remains authoritative over waiting views even for a null
    // entry. Preserve ScreenPool's negative unknown/disconnected sentinel as
    // the live-map result; a higher caller may apply its own fallback. Defer
    // this lookup so lastScreen cannot override either authoritative source.
    return ContainmentScreenResolver::resolve(
      pending,
      m_corona != nullptr,
      [this] { return m_corona->screenPool()->primaryScreenId(); },
      [this, containment]() -> std::optional<int> {
          Latte::View *view{ nullptr };
          if (m_latteViews.contains(containment)) {
              view = m_latteViews[containment];
          } else if (m_waitingLatteViews.contains(containment)) {
              view = m_waitingLatteViews[containment];
          }

          if (view && view->screen()) {
              return m_corona->screenPool()->id(view->screen()->name());
          }

          return std::nullopt;
      },
      [containment] { return containmentLastScreen(containment); });
}

bool GenericLayout::containsView(const int &containmentId) const
{
    if (!isActive()) {
        return Layouts::Storage::self()->containsView(file(), containmentId);
    }

    for (auto containment : m_containments) {
        if (static_cast<int>(containment->id()) == containmentId && Layouts::Storage::self()->isLatteContainment(containment)) {
            return true;
        }
    }

    return false;
}

Latte::View *GenericLayout::viewForContainment(Plasma::Containment *containment) const
{
    if (m_containments.contains(containment) && m_latteViews.contains(containment)) {
        return m_latteViews[containment];
    }

    return nullptr;
}

QList<Latte::View *> GenericLayout::latteViews()
{
    return m_latteViews.values();
}

QList<Latte::View *> GenericLayout::onlyOriginalViews()
{
    QList<Latte::View *> viewslist;

    for (const auto v : std::as_const(m_latteViews)) {
        if (v->isOriginal()) {
            viewslist << v;
        }
    }

    return viewslist;
}

QList<Latte::View *> GenericLayout::sortedLatteViews()
{
    QScreen *primaryScreen = (m_corona ? m_corona->screenPool()->primaryScreen() : nullptr);
    return sortedLatteViews(latteViews(), primaryScreen);
}

QList<Latte::View *> GenericLayout::sortedLatteViews(QList<Latte::View *> views, QScreen *primaryScreen)
{
    QList<Latte::View *> sortedViews = views;

    qCDebug(latteLayout) << " -------- ";

    for (int i = 0; i < sortedViews.count(); ++i) {
        qCDebug(latteLayout) << i << ". " << sortedViews[i]->screen()->name() << " - " << sortedViews[i]->location();
    }

    //! sort the views based on screens and edges priorities
    //! views on primary screen have higher priority and
    //! for views in the same screen the priority goes to
    //! Bottom,Left,Top,Right
    std::stable_sort(sortedViews.begin(), sortedViews.end(), [primaryScreen](Latte::View *first, Latte::View *second) {
        return viewAtLowerScreenPriority(second, first, primaryScreen)
               || (first->screen() == second->screen()
                   && viewAtLowerEdgePriority(second, first));
    });

    Latte::View *highestPriorityView{nullptr};

    for (int i = 0; i < sortedViews.size(); ++i) {
        if (sortedViews[i]->isPreferredForShortcuts()) {
            highestPriorityView = sortedViews[i];
            sortedViews.removeAt(i);
            break;
        }
    }

    if (highestPriorityView) {
        sortedViews.prepend(highestPriorityView);
    }

    qCDebug(latteLayout) << " -------- sorted -----";

    for (int i = 0; i < sortedViews.count(); ++i) {
        qCDebug(latteLayout) << i << ". " << sortedViews[i]->isPreferredForShortcuts() << " - " << sortedViews[i]->screen()->name() << " - " << sortedViews[i]->location();
    }

    return sortedViews;
}

bool GenericLayout::viewAtLowerScreenPriority(Latte::View *test, Latte::View *base, QScreen *primaryScreen)
{
    if (!base || ! test) {
        return true;
    }

    if (base->screen() == test->screen()) {
        return false;
    } else if (base->screen() != primaryScreen && test->screen() == primaryScreen) {
        return false;
    } else if (base->screen() == primaryScreen && test->screen() != primaryScreen) {
        return true;
    } else {
        int basePriority = -1;
        int testPriority = -1;

        for (int i = 0; i < qGuiApp->screens().count(); ++i) {
            if (base->screen() == qGuiApp->screens().at(i)) {
                basePriority = i;
            }

            if (test->screen() == qGuiApp->screens().at(i)) {
                testPriority = i;
            }
        }

        if (testPriority <= basePriority) {
            return true;
        } else {
            return false;
        }

    }

    qCDebug(latteLayout) << "viewAtLowerScreenPriority : shouldn't had reached here...";
    return false;
}

bool GenericLayout::viewAtLowerEdgePriority(Latte::View *test, Latte::View *base)
{
    if (!base || ! test) {
        return true;
    }

    QList<Plasma::Types::Location> edges{Plasma::Types::RightEdge, Plasma::Types::TopEdge,
                                         Plasma::Types::LeftEdge, Plasma::Types::BottomEdge};

    int testPriority = -1;
    int basePriority = -1;

    for (int i = 0; i < edges.count(); ++i) {
        if (edges[i] == base->location()) {
            basePriority = i;
        }

        if (edges[i] == test->location()) {
            testPriority = i;
        }
    }

    if (testPriority < basePriority) {
        return true;
    } else {
        return false;
    }
}

bool GenericLayout::viewDataAtLowerScreenPriority(const Latte::Data::View &test, const Latte::Data::View &base) const
{
    if (test.onPrimary && base.onPrimary) {
        return false;
    } else if (!base.onPrimary && test.onPrimary) {
        return false;
    } else if (base.onPrimary && !test.onPrimary) {
        return true;
    } else {
        return test.screen <= base.screen;
    }
}

bool GenericLayout::viewDataAtLowerStatePriority(const Latte::Data::View &test, const Latte::Data::View &base) const
{
    if (test.isActive == base.isActive) {
        return false;
    } else if (!base.isActive && test.isActive) {
        return false;
    } else if (base.isActive && !test.isActive) {
        return true;
    }

    return false;
}

bool GenericLayout::viewDataAtLowerEdgePriority(const Latte::Data::View &test, const Latte::Data::View &base) const
{
    QList<Plasma::Types::Location> edges{Plasma::Types::RightEdge, Plasma::Types::TopEdge,
                                         Plasma::Types::LeftEdge, Plasma::Types::BottomEdge};

    int testPriority = -1;
    int basePriority = -1;

    for (int i = 0; i < edges.count(); ++i) {
        if (edges[i] == base.edge) {
            basePriority = i;
        }

        if (edges[i] == test.edge) {
            testPriority = i;
        }
    }

    if (testPriority < basePriority) {
        return true;
    } else {
        return false;
    }
}

QList<Latte::Data::View> GenericLayout::sortedViewsData(const QList<Latte::Data::View> &viewsData)
{
    QList<Latte::Data::View> sortedData = viewsData;

    //! sort the views based on screens and edges priorities
    //! views on primary screen have higher priority and
    //! for views in the same screen the priority goes to
    //! Bottom,Left,Top,Right
    std::stable_sort(sortedData.begin(), sortedData.end(), [this](const Latte::Data::View &first, const Latte::Data::View &second) {
        return viewDataAtLowerStatePriority(second, first)
               || viewDataAtLowerScreenPriority(second, first)
               || (!viewDataAtLowerScreenPriority(second, first)
                   && viewDataAtLowerEdgePriority(second, first));
    });

    return sortedData;
}


const QList<Plasma::Containment *> *GenericLayout::containments() const
{
    return &m_containments;
}

QList<Latte::View *> GenericLayout::viewsWithPlasmaShortcuts()
{
    QList<Latte::View *> views;

    if (!m_corona) {
        return views;
    }

    QList<uint> appletsWithShortcuts = m_corona->globalShortcuts()->shortcutsTracker()->appletsWithPlasmaShortcuts();

    for (const auto &appletId : std::as_const(appletsWithShortcuts)) {
        for (const auto view : std::as_const(m_latteViews)) {
            bool found{false};

            for (const auto applets = view->containment()->applets(); const auto applet : applets) {
                if (appletId == applet->id()) {
                    if (!views.contains(view)) {
                        views.append(view);
                        found = true;
                        break;
                    }
                }
            }

            if (found) {
                break;
            }
        }
    }

    return views;
}


//! Containments Actions
void GenericLayout::addContainment(Plasma::Containment *containment)
{
    if (!containment || m_containments.contains(containment)) {
        return;
    }

    bool containmentInLayout{false};

    if (m_corona->layoutsManager()->memoryUsage() == MemoryUsage::SingleLayout) {
        m_containments.append(containment);
        containmentInLayout = true;
    } else if (m_corona->layoutsManager()->memoryUsage() == MemoryUsage::MultipleLayouts) {
        QString layoutId = containment->config().readEntry(QStringLiteral("layoutId"), QString());

        if (!layoutId.isEmpty() && (layoutId == m_layoutName)) {
            m_containments.append(containment);
            containmentInLayout = true;
        }
    }

    if (containmentInLayout) {
        // Plasma::Containment::restore() loads containmentActions from
        // corona->config()'s top-level [ActionPlugins][<type>] group, but on
        // Latte's per-layout corona config that section is serialized away
        // on save and never re-populated, so right-click on the dock loses
        // its menu after the first save cycle. Re-assert the default mapping
        // whenever a containment is wired up to this layout, so it's always
        // present in the live containment regardless of on-disk state.
        if (!containment->containmentActions().contains(QStringLiteral("RightButton;NoModifier"))) {
            containment->setContainmentActions(QStringLiteral("RightButton;NoModifier"),
                                               QStringLiteral("org.kde.latte.contextmenu"));
        }

        if (!blockAutomaticLatteViewCreation()) {
            addView(containment);
        } else {
            qCDebug(latteLayout) << "delaying LatteView creation for containment :: " << containment->id();
        }

        connect(containment, &QObject::destroyed, this, &GenericLayout::containmentDestroyed);
    }
}

void GenericLayout::appletCreated(Plasma::Applet *applet)
{
    //! In Multiple Layout the orphaned subcontainments must be assigned to layouts
    //! when the user adds them
    KConfigGroup appletSettings = applet->containment()->config().group(QStringLiteral("Applets")).group(QString::number(applet->id()));

    int subId = Layouts::Storage::self()->subContainmentId(appletSettings);

    if (Layouts::Storage::isValid(subId)) {
        uint sId = static_cast<uint>(subId);

        for (const auto coronaContainments = m_corona->containments(); const auto containment : coronaContainments) {
            if (containment->id() == sId) {
                containment->config().writeEntry(QStringLiteral("layoutId"), m_layoutName);
            }

            addContainment(containment);
        }
    }
}

void GenericLayout::containmentDestroyed(QObject *cont)
{
    if (!m_corona) {
        return;
    }

    Plasma::Containment *containment = static_cast<Plasma::Containment *>(cont);

    if (containment) {
        int containmentIndex = m_containments.indexOf(containment);

        if (containmentIndex >= 0) {
            m_containments.removeAt(containmentIndex);
        }

        qCDebug(latteLayout) << "Layout " << name() << " :: containment destroyed!!!!";
        auto view = m_latteViews.take(containment);

        if (!view) {
            view = m_waitingLatteViews.take(containment);
        }

        if (view) {
            view->disconnectSensitiveSignals();
            view->positioner()->slideOutDuringExit(containment->location());
            view->deleteLater();

            Q_EMIT viewEdgeChanged();
            Q_EMIT viewsCountChanged();
        }
    }
}

void GenericLayout::destroyedChanged(bool destroyed)
{
    if (!m_corona) {
        return;
    }

    qCDebug(latteLayout) << "dock containment destroyed changed!!!!";
    Plasma::Containment *sender = qobject_cast<Plasma::Containment *>(QObject::sender());

    if (!sender) {
        return;
    }

    Latte::View *view;

    if (destroyed) {
        view = m_latteViews.take(static_cast<Plasma::Containment *>(sender));
        m_waitingLatteViews[sender] = view;
    } else {
        view = m_waitingLatteViews.take(static_cast<Plasma::Containment *>(sender));
        m_latteViews[sender] = view;
    }

    if (view) {
        Q_EMIT m_corona->availableScreenRectChangedFrom(view);
        Q_EMIT m_corona->availableScreenRegionChangedFrom(view);
        Q_EMIT viewEdgeChanged();
        Q_EMIT viewsCountChanged();
    }
}

void GenericLayout::renameLayout(QString newName)
{
    if (!m_corona || m_corona->layoutsManager()->memoryUsage() != MemoryUsage::MultipleLayouts) {
        return;
    }

    if (m_layoutFile != Layouts::Importer::layoutUserFilePath(newName)) {
        setFile(Layouts::Importer::layoutUserFilePath(newName));
    }

    setName(newName);

    for (const auto containment : std::as_const(m_containments)) {
        qCDebug(latteLayout) << "Cont ID :: " << containment->id();
        containment->config().writeEntry(QStringLiteral("layoutId"), m_layoutName);
    }
}

void GenericLayout::addView(Plasma::Containment *containment)
{
    qCDebug(latteLayout).noquote() << "Adding View: Called for layout:" << m_layoutName << "with m_containments.size() ::" << m_containments.size();

    if (!containment || !m_corona || !containment->corona()->kPackage().isValid()) {
        qWarning() << "Adding View: The requested containment plugin can not be located or loaded";
        return;
    }

    qCDebug(latteLayout) << "Adding View:" << containment->id() << "- Step 1...";

    if (!Layouts::Storage::self()->isLatteContainment(containment)) {
        return;
    }

    qCDebug(latteLayout) << "Adding View:" << containment->id() << "- Step 2...";

    if (hasLatteView(containment)) {
        return;
    }

    qCDebug(latteLayout) << "Adding View:" << containment->id() << "- Step 3...";

    QScreen *nextScreen{m_corona->screenPool()->primaryScreen()};
    Data::View viewdata = Layouts::Storage::self()->view(this, containment);
    viewdata.screen = Layouts::Storage::self()->expectedViewScreenId(m_corona, viewdata);

    QString nextScreenName = m_corona->screenPool()->hasScreenId(viewdata.screen) ? m_corona->screenPool()->connector(viewdata.screen) : QString();
    QString preferredScreenToRestore;

    qCDebug(latteLayout).noquote() << "Adding View:" << viewdata.id << "-"
                                   << "IsClonedFrom:" << viewdata.isClonedFrom
                                   << ", NextScreen:" << viewdata.screen << "-" << nextScreenName
                                   << ", OnPrimary:" << viewdata.onPrimary
                                   << ", Edge:" << viewdata.edge;

    if (!viewdata.onPrimary && Layouts::Storage::isValid(viewdata.screen)) {
        QScreen *explicitScreen = m_corona->screenPool()->isScreenActive(viewdata.screen)
                                      ? m_corona->screenPool()->screenForId(viewdata.screen)
                                      : nullptr;
        const auto assignment = InitialViewScreenResolver::resolve(viewdata.screen,
                                                                   explicitScreen != nullptr,
                                                                   m_corona->screenPool()->primaryScreenId());

        if (assignment.temporaryPrimaryFallback) {
            QScreen *primaryScreen = m_corona->screenPool()->primaryScreen();

            if (!primaryScreen) {
                qCDebug(latteLayout).noquote() << "Adding View:" << viewdata.id << "- Rejected because Screen is not available and no primary screen exists :: " << nextScreenName;
                return;
            }

            qWarning().noquote() << "Adding View:" << viewdata.id
                                 << "- Assigned screen is unavailable, falling back to primary screen ::"
                                 << nextScreenName;

            nextScreen = m_corona->screenPool()->screenForId(assignment.runtimeScreenId);
            if (!nextScreen) {
                nextScreen = primaryScreen;
            }
            preferredScreenToRestore = m_corona->screenPool()->connector(assignment.preferredScreenId);
        } else {
            nextScreen = explicitScreen;
        }
    }

    Latte::View *latteView;

    if (!viewdata.isCloned()) {
        latteView = new Latte::OriginalView(m_corona, nextScreen);
    } else {
        auto view = viewForContainment(static_cast<uint>(viewdata.isClonedFrom));

        if (!containsView(viewdata.isClonedFrom) || !view) {
            qCDebug(latteLayout).noquote() << "Adding View:" << viewdata.id << "- Clone did not find OriginalView and as such was stopped!!!";
            return;
        }

        auto originalview = qobject_cast<Latte::OriginalView *>(view);
        latteView = new Latte::ClonedView(m_corona, originalview, nextScreen);
    }

    if (!preferredScreenToRestore.isEmpty()) {
        latteView->positioner()->setPreferredScreenName(preferredScreenToRestore);
    }

    qCDebug(latteLayout).noquote() << "Adding View:" << viewdata.id << "- Passed ALL checks !!!";
    m_latteViews[containment] = latteView;

    latteView->init(containment);
    latteView->setContainment(containment);
    latteView->setLayout(this);

    //! Keep explicit show call so copied docks become visible after cloning.
    latteView->show();

    Q_EMIT viewsCountChanged();
}

void GenericLayout::toggleHiddenState(QString viewName, QString screenName, Plasma::Types::Location edge)
{
    if (!m_corona) {
        return;
    }

    QString validScreenName = m_corona->screenPool()->primaryScreen()->name();

    if (!screenName.isEmpty()) {
        validScreenName = screenName;
    }

    int viewsOnEdge{0};

    for (const auto views = latteViews(); const auto view : views) {
        if ((viewName.isEmpty() || (!viewName.isEmpty() && viewName == view->name()))
            && view->positioner()->currentScreenName() == validScreenName
            && (edge == Plasma::Types::Floating || ((edge != Plasma::Types::Floating) && view->location() == edge))) {
            viewsOnEdge++;
        }
    }

    if (viewsOnEdge >= 1) {
        for (const auto views = latteViews(); const auto view : views) {
            if ((viewName.isEmpty() || (!viewName.isEmpty() && viewName == view->name()))
                && view->positioner()->currentScreenName() == validScreenName
                && (edge == Plasma::Types::Floating || ((edge != Plasma::Types::Floating) && view->location() == edge))) {
                view->visibility()->toggleHiddenState();
            }
        }
    }
}

bool GenericLayout::initCorona()
{
    if (!m_corona) {
        return false;
    }

    connect(m_corona, &Plasma::Corona::containmentAdded, this, &GenericLayout::addContainment);

    updateLastUsedActivity();

    //! signals
    connect(this, &GenericLayout::activitiesChanged, this, &GenericLayout::updateLastUsedActivity);
    connect(m_corona->activitiesConsumer(), &KActivities::Consumer::currentActivityChanged, this, &GenericLayout::updateLastUsedActivity);
    connect(m_corona->activitiesConsumer(), &KActivities::Consumer::activitiesChanged, this, [this](const QStringList &) { updateLastUsedActivity(); });

    connect(this, &GenericLayout::lastConfigViewForChanged, m_corona->layoutsManager(), &Layouts::Manager::lastConfigViewChangedFrom);
    connect(m_corona->layoutsManager(), &Layouts::Manager::lastConfigViewChangedFrom, this, &GenericLayout::onLastConfigViewChangedFrom);

    //!connect signals after adding the containment
    connect(this, &GenericLayout::viewsCountChanged, m_corona, [this]() { Q_EMIT m_corona->availableScreenRectChanged(-1); });

    connect(this, &GenericLayout::viewsCountChanged, m_corona, [this]() { Q_EMIT m_corona->availableScreenRegionChanged(-1); });

    return true;
}

bool GenericLayout::initContainments()
{
    if (!m_corona || m_hasInitializedContainments) {
        return false;
    }

    qCDebug(latteLayout) << "Layout ::::: " << name() << " added containments ::: " << m_containments.size();

    for (int pass = 1; pass <= 2; ++pass) {
        for (const auto coronaContainments = m_corona->containments(); const auto containment : coronaContainments) {
            //! in first pass we load subcontainments
            //! in second pass we load main dock and panel containments
            //! this way subcontainments will be always available to find when the layout is activating
            //! for example during startup that clones must be created and subcontainments should be taken into account
            if ((pass == 1 && Layouts::Storage::self()->isLatteContainment(containment))
                || (pass == 2 && !Layouts::Storage::self()->isLatteContainment(containment))) {
                continue;
            }

            if (m_corona->layoutsManager()->memoryUsage() == MemoryUsage::SingleLayout) {
                addContainment(containment);
            } else if (m_corona->layoutsManager()->memoryUsage() == MemoryUsage::MultipleLayouts) {
                QString layoutId = containment->config().readEntry(QStringLiteral("layoutId"), QString());

                if (!layoutId.isEmpty() && (layoutId == m_layoutName)) {
                    addContainment(containment);
                }
            }
        }
    }

    m_hasInitializedContainments = true;
    Q_EMIT viewsCountChanged();
    return true;
}

void GenericLayout::updateLastUsedActivity()
{
    if (!m_corona) {
        return;
    }

    QString currentId = m_corona->activitiesConsumer()->currentActivity();
    QStringList appliedActivitiesIds = appliedActivities();

    if (appliedActivitiesIds.contains(Data::Layout::ALLACTIVITIESID)
        || (m_lastUsedActivity != currentId && appliedActivitiesIds.contains(currentId))) {
        m_lastUsedActivity = currentId;
        Q_EMIT lastUsedActivityChanged();
    }
}

void GenericLayout::assignToLayout(Latte::View *latteView, QList<Plasma::Containment *> containments)
{
    if (!m_corona || containments.isEmpty()) {
        return;
    }

    if (latteView) {
        m_latteViews[latteView->containment()] = latteView;
    }

    m_containments << containments;

    for (const auto containment : std::as_const(containments)) {
        containment->config().writeEntry(QStringLiteral("layoutId"), name());

        if (!latteView || (latteView && latteView->containment() != containment)) {
            //! assign signals only to subcontainments
            //! the View::setLayout() is responsible for the View::Containment signals
            connect(containment, &QObject::destroyed, this, &GenericLayout::containmentDestroyed);
            connect(containment, &Plasma::Applet::destroyedChanged, this, &GenericLayout::destroyedChanged);
            connect(containment, &Plasma::Containment::appletCreated, this, &GenericLayout::appletCreated);
        }
    }

    if (latteView) {
        latteView->setLayout(this);
    }

    Q_EMIT viewsCountChanged();

    //! sync the original layout file for integrity
    if (m_corona->layoutsManager()->memoryUsage() == MemoryUsage::MultipleLayouts) {
        Layouts::Storage::self()->syncToLayoutFile(this, false);
    }
}

QList<Plasma::Containment *> GenericLayout::unassignFromLayout(Plasma::Containment *latteContainment)
{
    QList<Plasma::Containment *> containments;

    if (!m_corona || !latteContainment || !contains(latteContainment)) {
        return containments;
    }

    containments << latteContainment;

    for (const auto containment : std::as_const(m_containments)) {
        Plasma::Applet *parentApplet = qobject_cast<Plasma::Applet *>(containment->parent());

        //! add subcontainments from that latteView
        if (parentApplet && parentApplet->containment() && parentApplet->containment() == latteContainment) {
            containments << containment;
            //! unassign signals only to subcontainments
            //! the View::setLayout() is responsible for the View::Containment signals
            disconnect(containment, &QObject::destroyed, this, &GenericLayout::containmentDestroyed);
            disconnect(containment, &Plasma::Applet::destroyedChanged, this, &GenericLayout::destroyedChanged);
            disconnect(containment, &Plasma::Containment::appletCreated, this, &GenericLayout::appletCreated);
        }
    }

    for (const auto containment : std::as_const(containments)) {
        m_containments.removeAll(containment);
    }

    if (containments.size() > 0) {
        m_latteViews.remove(latteContainment);
    }

    //! sync the original layout file for integrity
    if (m_corona && m_corona->layoutsManager()->memoryUsage() == MemoryUsage::MultipleLayouts) {
        Layouts::Storage::self()->syncToLayoutFile(this, false);
    }

    return containments;
}

void GenericLayout::recreateView(Plasma::Containment *containment, bool delayed)
{
    if (!m_corona || m_viewsToRecreate.contains(containment) || !containment || !m_latteViews.contains(containment)) {
        return;
    }

    int delay = delayed ? 350 : 0;
    m_viewsToRecreate << containment;

    //! give the time to config window to close itself first and then recreate the dock
    //! step:1 remove the latteview
    QTimer::singleShot(delay, this, [this, containment]() {
        auto view = m_latteViews[containment];
        view->disconnectSensitiveSignals();

        //! step:2 add the new latteview
        connect(view, &QObject::destroyed, this, [this, containment]() {
            m_latteViews.take(containment);
            QTimer::singleShot(250, this, [this, containment]() {
                if (!m_latteViews.contains(containment)) {
                    qCDebug(latteLayout) << "recreate - step 2: adding dock for containment:" << containment->id();
                    addView(containment);
                    m_viewsToRecreate.removeAll(containment);
                }
            });
        });

        view->deleteLater();
    });
}


bool GenericLayout::hasLatteView(Plasma::Containment *containment)
{
    if (!m_corona) {
        return false;
    }

    return m_latteViews.contains(containment);
}

QList<Plasma::Types::Location> GenericLayout::availableEdgesForView(QScreen *scr, Latte::View *forView) const
{
    using Plasma::Types;
    QList<Types::Location> edges{Types::BottomEdge, Types::LeftEdge,
                                 Types::TopEdge, Types::RightEdge};

    if (!m_corona) {
        return edges;
    }

    for (const auto view : m_latteViews) {
        //! make sure that available edges takes into account only views that should be excluded,
        //! this is why the forView should not be excluded
        if (view && view != forView && view->positioner()->currentScreenName() == scr->name()) {
            edges.removeOne(view->location());
        }
    }

    return edges;
}

bool GenericLayout::explicitDockOccupyEdge(int screen, Plasma::Types::Location location) const
{
    if (!m_corona) {
        return false;
    }

    for (const auto containment : m_containments) {
        if (Layouts::Storage::self()->isLatteContainment(containment)) {
            bool onPrimary = containment->config().readEntry(QStringLiteral("onPrimary"), true);
            int id = containmentLastScreen(containment);
            Plasma::Types::Location contLocation = containment->location();

            if (!onPrimary && id == screen && contLocation == location) {
                return true;
            }
        }
    }

    return false;
}

bool GenericLayout::primaryDockOccupyEdge(Plasma::Types::Location location) const
{
    if (!m_corona) {
        return false;
    }

    for (const auto containment : m_containments) {
        if (Layouts::Storage::self()->isLatteContainment(containment)) {
            bool onPrimary{false};

            if (m_latteViews.contains(containment)) {
                onPrimary = m_latteViews[containment]->onPrimary();
            } else {
                onPrimary = containment->config().readEntry(QStringLiteral("onPrimary"), true);
            }

            Plasma::Types::Location contLocation = containment->location();

            if (onPrimary && contLocation == location) {
                return true;
            }
        }
    }

    return false;
}

bool GenericLayout::mapContainsId(const Layout::ViewsMap *map, uint viewId) const
{
    for (const auto &edges : *map) {
        for (const auto &ids : edges) {
            if (ids.contains(viewId)) {
                return true;
            }
        }
    }

    return false;
}

QString GenericLayout::mapScreenName(const ViewsMap *map, uint viewId) const
{
    for (const auto &[scr, edges] : map->asKeyValueRange()) {
        for (const auto &ids : edges) {
            if (ids.contains(viewId)) {
                return scr;
            }
        }
    }

    return QString::number(Latte::ScreenPool::NOSCREENID);
}

//! screen name, location, containmentId
Layout::ViewsMap GenericLayout::validViewsMap()
{
    Layout::ViewsMap map;

    if (!m_corona) {
        return map;
    }

    QString prmScreenName = m_corona->screenPool()->primaryScreen()->name();

    for (const auto containment : std::as_const(m_containments)) {
        if (Layouts::Storage::self()->isLatteContainment(containment)
            && !Layouts::Storage::self()->isClonedView(containment)) {
            Data::View view = hasLatteView(containment) ? m_latteViews[containment]->data() : Latte::Layouts::Storage::self()->view(this, containment);
            view.screen = Layouts::Storage::self()->expectedViewScreenId(m_corona, view);

            if (view.onPrimary) {
                map[prmScreenName][view.edge] << containment->id();
            } else {
                QString expScreenName = m_corona->screenPool()->connector(view.screen);

                if (m_corona->screenPool()->isScreenActive(view.screen)) {
                    map[expScreenName][view.edge] << containment->id();
                }
            }
        }
    }

    return map;
}


//! the central functions that updates loading/unloading latteviews
//! concerning screen changed (for multi-screen setups mainly)
void GenericLayout::syncLatteViewsToScreens()
{
    if (!m_corona) {
        return;
    }

    qCDebug(latteLayout) << "START of SyncLatteViewsToScreens ....";
    qCDebug(latteLayout) << "LAYOUT ::: " << name();
    qCDebug(latteLayout) << "screen count changed -+-+ " << qGuiApp->screens().size();

    //! Clear up pendingContainmentUpdates when no-needed any more
    QStringList clearpendings;

    for (int i = 0; i < m_pendingContainmentUpdates.rowCount(); ++i) {
        auto viewdata = m_pendingContainmentUpdates[i];
        auto containment = containmentForId(viewdata.id.toUInt());

        if (containment) {
            if ((viewdata.onPrimary && containmentLastScreen(containment) == m_corona->screenPool()->primaryScreenId())
                || (!viewdata.onPrimary && containmentLastScreen(containment) == viewdata.screen)) {
                clearpendings << viewdata.id;
            }
        }
    }

    for (const auto &pendingid : std::as_const(clearpendings)) {
        m_pendingContainmentUpdates.remove(pendingid);
    }

    if (m_pendingContainmentUpdates.rowCount() > 0) {
        qDebug() << "  Pending View updates still valid : ";
        m_pendingContainmentUpdates.print();
    }

    //! use valid views map based on active screens
    Layout::ViewsMap viewsMap = validViewsMap();

    QString prmScreenName = m_corona->screenPool()->primaryScreen()->name();

    qCDebug(latteLayout) << "PRIMARY SCREEN :: " << prmScreenName;
    qCDebug(latteLayout) << "LATTEVIEWS MAP :: " << viewsMap;

    //! add views
    //! The loop walks a copy of m_containments because addView() can append to the live list: addView() ->
    //! View::setLayout() emits layoutChanged -> OriginalView::syncClonesToScreens() -> createClone() -> newView() ->
    //! Storage::newView() -> Storage::importLayoutFile() -> ImportedContainments::restore() emits
    //! Corona::containmentAdded -> GenericLayout::addContainment() -> m_containments.append(). An append can
    //! reallocate the buffer the loop reads, which is undefined behavior. The copy shares that buffer, and
    //! m_containments detaches on its first append, so the copy keeps the entries present when the loop started.
    //! Containments appended during the loop are not visited: validViewsMap() ran before the loop, so their ids
    //! are not in viewsMap and the body would do nothing for them. An entry that left m_containments meanwhile
    //! (containmentDestroyed() drops a destroyed containment, removeViewWithoutDestroyingContainment() drops a
    //! clone) fails the membership test before its pointer is dereferenced.
    const auto containmentsSnapshot = m_containments;

    for (const auto containment : containmentsSnapshot) {
        if (!m_containments.contains(containment)) {
            continue;
        }

        if (!hasLatteView(containment) && mapContainsId(&viewsMap, containment->id())) {
            qCDebug(latteLayout) << "syncLatteViewsToScreens: view must be added... for containment:" << containment->id() << " at screen:" << mapScreenName(&viewsMap, containment->id());
            addView(containment);
        }
    }

    //! remove views
    QList<Plasma::Containment *> viewsToDelete;

    for (auto view : std::as_const(m_latteViews)) {
        auto containment = view->containment();

        if (containment && view->isOriginal() && !mapContainsId(&viewsMap, containment->id())) {
            viewsToDelete << containment;
        }
    }

    while (!viewsToDelete.isEmpty()) {
        auto containment = viewsToDelete.takeFirst();
        auto view = m_latteViews.take(containment);
        qCDebug(latteLayout) << "syncLatteViewsToScreens: view must be deleted... for containment:" << containment->id() << " at screen:" << view->positioner()->currentScreenName();
        view->disconnectSensitiveSignals();
        view->deleteLater();
    }

    //! reconsider views
    //! The loop walks QPointer copies of m_latteViews because reconsiderScreen() of an original view can take other
    //! entries out of the hash: OriginalView::syncClonesToScreens() -> removeClone() ->
    //! removeViewWithoutDestroyingContainment() -> m_latteViews.take(). A QHash must not change while it is iterated.
    //! An entry is used only while it is still registered for its containment. The null check alone is not enough:
    //! deleteLater() keeps a removed view alive until the event loop runs. Views created during the loop are not
    //! visited; the body ignores clones anyway, because it requires isOriginal().
    QList<QPointer<Latte::View>> reconsiderSnapshot;

    for (const auto view : std::as_const(m_latteViews)) {
        reconsiderSnapshot << view;
    }

    for (const auto &guardedView : std::as_const(reconsiderSnapshot)) {
        Latte::View *view = guardedView.data();

        if (!view || m_latteViews.value(view->containment()) != view) {
            continue;
        }

        if (view->containment() && view->isOriginal() && mapContainsId(&viewsMap, view->containment()->id())) {
            //! if the dock will not be deleted its a very good point to reconsider
            //! if the screen in which is running is the correct one
            qCDebug(latteLayout) << "syncLatteViewsToScreens: view must consider its screen... for containment:" << view->containment()->id() << " at screen:" << view->positioner()->currentScreenName();
            view->reconsiderScreen();
        }
    }

    qCDebug(latteLayout) << "end of, syncLatteViewsToScreens ....";
}

QList<Plasma::Containment *> GenericLayout::subContainmentsOf(uint id) const
{
    QList<Plasma::Containment *> subs;

    auto containment = containmentForId(id);

    if (!containment || !Layouts::Storage::self()->isLatteContainment(containment)) {
        return subs;
    }

    auto applets = containment->config().group(QStringLiteral("Applets"));

    for (const auto groups = applets.groupList(); const auto &applet : groups) {
        int tSubId = Layouts::Storage::self()->subContainmentId(applets.group(applet));

        if (Layouts::Storage::isValid(tSubId)) {
            auto subcontainment = containmentForId(tSubId);

            if (subcontainment) {
                subs << subcontainment;
            }
        }
    }

    return subs;
}

QList<int> GenericLayout::subContainmentsOf(Plasma::Containment *containment) const
{
    QList<int> subs;

    if (Layouts::Storage::self()->isLatteContainment(containment)) {
        auto applets = containment->config().group(QStringLiteral("Applets"));

        for (const auto groups = applets.groupList(); const auto &applet : groups) {
            int tSubId = Layouts::Storage::self()->subContainmentId(applets.group(applet));

            if (Layouts::Storage::isValid(tSubId)) {
                subs << tSubId;
            }
        }
    }

    return subs;
}

QList<int> GenericLayout::viewsExplicitScreens()
{
    Data::ViewsTable views = viewsTable();
    QList<int> screens;

    for (int i = 0; i < views.rowCount(); ++i) {
        if (!views[i].onPrimary && !screens.contains(views[i].screen)) {
            screens << views[i].screen;
        }
    }

    return screens;
}

//! STORAGE

bool GenericLayout::isWritable() const
{
    return Layouts::Storage::self()->isWritable(this);
}

void GenericLayout::lock()
{
    Layouts::Storage::self()->lock(this);
}

void GenericLayout::unlock()
{
    Layouts::Storage::self()->unlock(this);
}

void GenericLayout::syncToLayoutFile(bool removeLayoutId)
{
    syncSettings();
    Layouts::Storage::self()->syncToLayoutFile(this, removeLayoutId);
}

bool GenericLayout::newView(const QString &templateName)
{
    if (!isActive()) {
        return false;
    }

    //! templateName is the shown name or the untranslated base name (viewtemplatenames.h). The template files are
    //! the authoritative source. An unknown name must not fail silently: --available-dock-templates lists base
    //! names, and under a translated UI a listed name used to add nothing and log nothing.
    Templates::Manager *templatesManager = m_corona->templatesManager();
    const QString templatefilepath = templatesManager->viewTemplateFilePath(templateName);

    if (templatefilepath.isEmpty()) {
        qCWarning(latteApp) << "No dock is added: the dock template" << templateName << "is unknown. Known dock templates:" << templatesManager->knownViewTemplateNames();
        return false;
    }

    Data::ViewsTable templateviews = Layouts::Storage::self()->views(templatefilepath);

    if (templateviews.rowCount() <= 0) {
        qCWarning(latteApp) << "No dock is added: the dock template file" << templatefilepath << "has no dock.";
        return false;
    }

    Data::View nextdata = templateviews[0];
    int scrId = m_corona->screenPool()->primaryScreenId();

    QList<Plasma::Types::Location> freeedges = freeEdges(scrId);

    if (!freeedges.contains(nextdata.edge)) {
        nextdata.edge = (freeedges.count() > 0 ? freeedges[0] : Plasma::Types::BottomEdge);
    }

    nextdata.setState(Data::View::OriginFromViewTemplate, templatefilepath);

    newView(nextdata);

    return true;
}

Data::View GenericLayout::newView(const Latte::Data::View &nextViewData)
{
    if (nextViewData.state() == Data::View::IsInvalid) {
        return Data::View();
    }

    Data::View result = Layouts::Storage::self()->newView(this, nextViewData);
    Q_EMIT viewEdgeChanged();

    return result;
}

void GenericLayout::updateView(const Latte::Data::View &viewData)
{
    //! storage -> storage [view scenario]
    if (!isActive()) {
        Layouts::Storage::self()->updateView(this, viewData);
        return;
    }

    //! active -> active [view scenario]
    Latte::View *view = viewForContainment(viewData.id.toUInt());
    bool viewMustBeDeleted = (view && !viewData.onPrimary && !m_corona->screenPool()->isScreenActive(viewData.screen));

    QString nextactivelayoutname = (viewData.state() == Data::View::OriginFromLayout && !viewData.originLayout().isEmpty() ? viewData.originLayout() : QString());

    if (view) {
        if (!viewMustBeDeleted) {
            QString scrName = Latte::Data::Screen::ONPRIMARYNAME;

            if (!viewData.onPrimary) {
                if (m_corona->screenPool()->hasScreenId(viewData.screen)) {
                    scrName = m_corona->screenPool()->connector(viewData.screen);
                } else {
                    scrName = QString();
                }
            }

            view->setName(viewData.name);
            view->positioner()->setNextLocation(nextactivelayoutname, viewData.screensGroup, scrName, viewData.edge, viewData.alignment);
            return;
        } else {
            //! viewMustBeDeleted
            m_latteViews.remove(view->containment());
            view->disconnectSensitiveSignals();
            delete view;
        }
    }

    //! inactiveinmemory -> active/inactiveinmemory [viewscenario]
    //! active -> inactiveinmemory                  [viewscenario]
    auto containment = containmentForId(viewData.id.toUInt());

    if (containment) {
        Layouts::Storage::self()->updateView(this, viewData);

        //! by using pendingContainmentUpdates we make sure that the screen published
        //! through syncContainmentScreen() is the pending one
        if (!m_pendingContainmentUpdates.containsId(viewData.id)) {
            m_pendingContainmentUpdates << viewData;
        } else {
            m_pendingContainmentUpdates[viewData.id] = viewData;
        }

        m_corona->syncContainmentScreen(containment);
    }

    if (!nextactivelayoutname.isEmpty()) {
        m_corona->layoutsManager()->moveView(name(), viewData.id.toUInt(), nextactivelayoutname);
    }

    //! complete update circle and inform the others about the changes
    if (viewMustBeDeleted) {
        Q_EMIT viewEdgeChanged();
        Q_EMIT viewsCountChanged();
    }

    syncLatteViewsToScreens();
}

void GenericLayout::removeView(const Latte::Data::View &viewData)
{
    if (!containsView(viewData.id.toInt())) {
        return;
    }

    if (!isActive()) {
        Layouts::Storage::self()->removeView(file(), viewData);
        return;
    }

    Plasma::Containment *viewcontainment = containmentForId(viewData.id.toUInt());
    destroyContainment(viewcontainment);
}

void GenericLayout::removeViewWithoutDestroyingContainment(const Latte::Data::View &viewData)
{
    if (!containsView(viewData.id.toInt())) {
        return;
    }

    if (!isActive()) {
        Layouts::Storage::self()->removeView(file(), viewData);
        return;
    }

    Plasma::Containment *viewcontainment = containmentForId(viewData.id.toUInt());

    if (viewcontainment) {
        auto *vw = m_latteViews.take(viewcontainment);
        m_containments.removeAll(viewcontainment);

        if (vw) {
            vw->disconnectSensitiveSignals();
            vw->deleteLater();
        }

        Layouts::Storage::self()->removeView(file(), viewData);
    }
}

void GenericLayout::removeOrphanedSubContainment(const int &containmentId)
{
    Data::ViewsTable views = viewsTable();
    QString cidstr = QString::number(containmentId);

    if (views.hasContainmentId(cidstr)) {
        return;
    }

    if (!isActive()) {
        Layouts::Storage::self()->removeContainment(file(), cidstr);
        return;
    }

    Plasma::Containment *orphanedcontainment = containmentForId(cidstr.toUInt());
    destroyContainment(orphanedcontainment);
}

void GenericLayout::destroyContainment(Plasma::Containment *containment)
{
    if (!containment || !m_corona || !contains(containment)) {
        return;
    }

    containment->setImmutability(Plasma::Types::Mutable);
    containment->destroy();
}

QString GenericLayout::storedView(const int &containmentId)
{
    return Layouts::Storage::self()->storedView(this, containmentId);
}

void GenericLayout::importToCorona()
{
    Layouts::Storage::self()->importToCorona(this);
}

Data::ErrorsList GenericLayout::errors() const
{
    return Layouts::Storage::self()->errors(this);
}

Data::WarningsList GenericLayout::warnings() const
{
    return Layouts::Storage::self()->warnings(this);
}

Latte::Data::ViewsTable GenericLayout::viewsTable() const
{
    return Layouts::Storage::self()->views(this);
}

}
}
