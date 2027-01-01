/*
    SPDX-FileCopyrightText: 2020 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <latte_debug.h>
#include "subwindow.h"

// local
#include "../../apptypes.h"
#include "../view.h"
#include "../visibilitymanager.h"

// Qt
#include <QBackingStore>
#include <QColor>
#include <QDebug>
#include <QExposeEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QSurfaceFormat>
#include <QWindow>
#include <QTimer>

// KDE
#include <KWayland/Client/plasmashell.h>
#include <KWayland/Client/surface.h>

namespace Latte {
namespace ViewPart {

SubWindow::SubWindow(Latte::View *view, QString debugType) :
    m_latteView(view)
{
    m_corona = qobject_cast<Latte::Corona *>(view->corona());

    m_debugMode = (qApp->arguments().contains(QStringLiteral("-d")) && qApp->arguments().contains(QStringLiteral("--kwinedges")));
    m_debugType = debugType;

    m_showColor = QColor(Qt::transparent);
    m_hideColor = QColor(Qt::transparent);

    setTitle(validTitle());
    QSurfaceFormat fmt = format();
    fmt.setAlphaBufferSize(8);
    setFormat(fmt);
    m_backingStore = std::make_unique<QBackingStore>(this);

    setFlags(Qt::FramelessWindowHint
             | Qt::WindowStaysOnTopHint
             | Qt::NoDropShadowWindowHint
             | Qt::WindowDoesNotAcceptFocus);

    m_fixGeometryTimer.setSingleShot(true);
    m_fixGeometryTimer.setInterval(500);
    connect(&m_fixGeometryTimer, &QTimer::timeout, this, &SubWindow::fixGeometry);

    connect(this, &QWindow::xChanged, this, &SubWindow::startGeometryTimer);
    connect(this, &QWindow::yChanged, this, &SubWindow::startGeometryTimer);
    connect(this, &QWindow::widthChanged, this, &SubWindow::startGeometryTimer);
    connect(this, &QWindow::heightChanged, this, &SubWindow::startGeometryTimer);

    connect(this, &SubWindow::calculatedGeometryChanged, this, &SubWindow::fixGeometry);

    connect(m_latteView, &Latte::View::absoluteGeometryChanged, this, &SubWindow::updateGeometry);
    connect(m_latteView, &Latte::View::screenGeometryChanged, this, &SubWindow::updateGeometry);
    connect(m_latteView, &Latte::View::locationChanged, this, &SubWindow::updateGeometry);
    connect(m_latteView, &QWindow::screenChanged, this, [this]() {
        setScreen(m_latteView->screen());
        updateGeometry();
    });

    setupWaylandIntegration();

    connect(this, &QWindow::windowTitleChanged, this, &SubWindow::updateWaylandId);
    connect(m_corona->wm(), &WindowSystem::AbstractWindowInterface::latteWindowAdded, this, &SubWindow::updateWaylandId);

    setScreen(m_latteView->screen());
    show();
    hideWithMask();
}

SubWindow::~SubWindow()
{
    m_inDelete = true;

    if (!m_trackedWindowId.isNull()) {
        m_corona->wm()->unregisterIgnoredWindow(m_trackedWindowId);
    }

    m_latteView = nullptr;

    // clear mode
    m_visibleHackTimer1.stop();
    m_visibleHackTimer2.stop();

    for (auto &c : connectionsHack) {
        disconnect(c);
    }

    m_backingStore.reset();

    if (m_shellSurface) {
        delete m_shellSurface;
    }
}

int SubWindow::location()
{
    return (int)m_latteView->location();
}

int SubWindow::thickness() const
{
    return m_thickness;
}

QString SubWindow::validTitlePrefix() const
{
    return QStringLiteral("#subwindow#");
}

QString SubWindow::validTitle() const
{
    return QString(validTitlePrefix() + QString::number(m_latteView->containment()->id()));
}

Latte::View *SubWindow::parentView()
{
    return m_latteView;
}

Latte::WindowSystem::WindowId SubWindow::trackedWindowId()
{
    if (m_trackedWindowId.isEmpty()) {
        updateWaylandId();
    }

    return m_trackedWindowId;
}

KWayland::Client::PlasmaShellSurface *SubWindow::surface()
{
    return m_shellSurface;
}

void SubWindow::fixGeometry()
{
    if (!m_calculatedGeometry.isEmpty()
        && (m_calculatedGeometry.x() != x() || m_calculatedGeometry.y() != y()
            || m_calculatedGeometry.width() != width() || m_calculatedGeometry.height() != height())) {
        setMinimumSize(m_calculatedGeometry.size());
        setMaximumSize(m_calculatedGeometry.size());
        resize(m_calculatedGeometry.size());
        setPosition(m_calculatedGeometry.x(), m_calculatedGeometry.y());

        if (m_shellSurface) {
            m_shellSurface->setPosition(m_calculatedGeometry.topLeft());
        }

        renderMaskFrame();
    }
}

void SubWindow::updateWaylandId()
{
    Latte::WindowSystem::WindowId newId = m_corona->wm()->winIdFor(App::preferredWaylandAppId(), validTitle());

    if (m_trackedWindowId != newId) {
        if (!m_trackedWindowId.isNull()) {
            m_corona->wm()->unregisterIgnoredWindow(m_trackedWindowId);
        }

        m_trackedWindowId = newId;
        m_corona->wm()->registerIgnoredWindow(m_trackedWindowId);
    }
}

void SubWindow::startGeometryTimer()
{
    m_fixGeometryTimer.start();
}

void SubWindow::setupWaylandIntegration()
{
    if (m_shellSurface || !m_latteView || !m_latteView->containment()) {
        // already setup
        return;
    }

    if (m_corona) {
        using namespace KWayland::Client;

        PlasmaShell *interface = m_corona->waylandCoronaInterface();

        if (!interface) {
            return;
        }

        Surface *s = Surface::fromWindow(this);

        if (!s) {
            return;
        }

        qCDebug(latteView) << "wayland screen edge ghost window surface was created...";
        m_shellSurface = interface->createSurface(s, this);
        m_corona->wm()->setViewExtraFlags(m_shellSurface);

        m_shellSurface->setPanelTakesFocus(false);
    }
}

bool SubWindow::event(QEvent *e)
{
    if (e->type() == QEvent::Show) {
        m_corona->wm()->setViewExtraFlags(this);
    }

    return QWindow::event(e);
}

void SubWindow::paintEvent(QPaintEvent *)
{
    renderMaskFrame();
}

void SubWindow::exposeEvent(QExposeEvent *)
{
    if (isExposed()) {
        renderMaskFrame();
    }
}

void SubWindow::renderMaskFrame()
{
    //! Commit a transparent frame with QBackingStore so mask and geometry updates
    //! reach wl_surface without a QQuickView scene graph or GL context.
    if (!m_backingStore || size().isEmpty()) {
        return;
    }

    m_backingStore->resize(size());
    const QRegion region(QRect(QPoint(0, 0), size()));
    m_backingStore->beginPaint(region);
    QPainter painter(m_backingStore->paintDevice());
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.fillRect(region.boundingRect(), m_debugMode ? m_showColor : QColor(Qt::transparent));
    painter.end();
    m_backingStore->endPaint();
    m_backingStore->flush(region);
}

void SubWindow::hideWithMask()
{
    if (m_debugMode) {
        qCDebug(latteView) << m_debugType + QLatin1String(" :: MASK HIDE...");
    }

    setMask(VisibilityManager::ISHIDDENMASK);
    renderMaskFrame();
}

void SubWindow::showWithMask()
{
    if (m_debugMode) {
        qCDebug(latteView) << m_debugType + QLatin1String(" :: MASK SHOW...");
    }

    setMask(QRegion());
    renderMaskFrame();
}

}
}
