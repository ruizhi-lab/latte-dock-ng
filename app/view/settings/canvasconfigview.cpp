/*
    SPDX-FileCopyrightText: 2018 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "canvasconfigview.h"

// local
#include "primaryconfigview.h"
#include "../panelshadows_p.h"
#include "../view.h"
#include "../../lattecorona.h"
#include "../../wm/abstractwindowinterface.h"
#include "../../wm/waylandinterface.h"

// Qt
#include <QQuickItem>
#include <QScreen>

#include <KWayland/Client/plasmashell.h>
#include <KWayland/Client/plasmawindowmanagement.h>

// Plasma

namespace Latte {
namespace ViewPart {

CanvasConfigView::CanvasConfigView(Latte::View *view, PrimaryConfigView *parent)
    : SubConfigView(view, QStringLiteral("#canvasconfigview#"), false, false),
      m_parent(parent)
{
    setResizeMode(QQuickView::SizeRootObjectToView);

    setFlags(flags() | Qt::WindowDoesNotAcceptFocus);
    setRulerInputRect({});

    m_positionVerifyTimer.setSingleShot(true);
    m_positionVerifyTimer.setInterval(120);
    connect(&m_positionVerifyTimer, &QTimer::timeout, this, &CanvasConfigView::verifyPositionWithCompositor);

    setParentView(view);
    init();
}

void CanvasConfigView::init()
{
    SubConfigView::init();

    QByteArray tempFilePath = "canvasconfigurationui";

    updateEnabledBorders();

    // Canvas configuration creates its header and ruler immediately.
    // loadRootSource() provides the view before the root is created so
    // required child dependencies are valid during component construction.
    auto source = QUrl::fromLocalFile(m_latteView->containment()->corona()->kPackage().filePath(tempFilePath));
    loadRootSource(source);
    syncGeometry();

    if (m_parent) {
        m_parent->requestActivate();
    }
}

QRect CanvasConfigView::geometryWhenVisible() const
{
    return m_geometryWhenVisible;
}

void CanvasConfigView::initParentView(Latte::View *view)
{
    SubConfigView::initParentView(view);

    updateEnabledBorders();
    syncGeometry();
}

void CanvasConfigView::syncGeometry()
{
    if (!m_latteView || !m_latteView->layout() || !m_latteView->containment() || !m_parent || !rootObject()) {
        return;
    }

    updateEnabledBorders();

    auto geometry = m_latteView->positioner()->canvasGeometry();

    // Guard against 0x0 surfaces which abort the Wayland connection.
    if (geometry.width() <= 0 || geometry.height() <= 0) {
        return;
    }

    if (m_geometryWhenVisible != geometry) {
        m_positionNudgeAttempts = 0;
        m_positionNudgeStepTwo = false;
        m_compositorWindow.clear();
    }

    // Wayland can constrain the initial size before the surface enters its
    // target output. Retry once the output is known even when the requested
    // geometry has stayed the same.
    if (m_geometryWhenVisible == geometry && size() == geometry.size()) {
        m_positionVerifyTimer.start();
        return;
    }

    m_geometryWhenVisible = geometry;

    setPosition(geometry.topLeft());

    if (m_shellSurface) {
        m_shellSurface->setPosition(geometry.topLeft());
    }

    setMaximumSize(geometry.size());
    setMinimumSize(geometry.size());
    resize(geometry.size());

    m_positionVerifyTimer.start();

    //! after placement request to activate the main config window in order to avoid
    //! rare cases of closing settings window from secondaryConfigView->focusOutEvent
    if (m_parent) {
        m_parent->requestActivate();
    }
}

void CanvasConfigView::verifyPositionWithCompositor()
{
    if (!isVisible() || !m_shellSurface || !m_corona || m_geometryWhenVisible.isEmpty()) {
        return;
    }

    if (!m_compositorWindow) {
        auto *wm = qobject_cast<WindowSystem::WaylandInterface *>(m_corona->wm());
        if (wm) {
            m_compositorWindow = wm->plasmaWindowForTitle(validTitle());
        }
    }

    const QPoint target = m_geometryWhenVisible.topLeft();

    if (m_positionNudgeStepTwo) {
        m_positionNudgeStepTwo = false;
        m_shellSurface->setPosition(target);
        update();
        m_positionVerifyTimer.start(100);
        return;
    }

    if (m_compositorWindow && m_compositorWindow->isValid()) {
        const QRect actual = m_compositorWindow->geometry();
        if (actual.isValid() && actual.width() > 0 && actual.height() > 0
            && qAbs(actual.x() - target.x()) <= 1 && qAbs(actual.y() - target.y()) <= 1) {
            m_positionNudgeAttempts = 0;
            return;
        }
    }

    if (m_positionNudgeAttempts >= 8) {
        m_positionNudgeAttempts = 0;
        return;
    }

    ++m_positionNudgeAttempts;
    m_positionNudgeStepTwo = true;
    m_shellSurface->setPosition(target + QPoint(1, 0));
    update();
    m_positionVerifyTimer.start(60);
}

void CanvasConfigView::setRulerInputRect(const QRectF &rect)
{
    // On Wayland the window mask sets the surface input region. The canvas
    // still paints in full and the containment receives events outside the
    // ruler. A nonempty region outside the surface requests zero input.
    const QRect ruler = rect.toAlignedRect().intersected(QRect(QPoint(), size()));
    setMask(QRegion(ruler.isEmpty() ? QRect(-1, -1, 1, 1) : ruler));
}

bool CanvasConfigView::event(QEvent *e)
{
    bool result = SubConfigView::event(e);

    switch (e->type()) {
        case QEvent::Enter:
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
            if (m_parent) {
                m_parent->requestActivate();
            }

            break;

        default:
            break;
    }

    return result;
}

void CanvasConfigView::showEvent(QShowEvent *ev)
{
    if (m_shellSurface) {
        //! under wayland it needs to be set again after its hiding
        m_shellSurface->setPosition(m_geometryWhenVisible.topLeft());
    }

    SubConfigView::showEvent(ev);

    if (!m_latteView) {
        return;
    }

    syncGeometry();

    //! show Canvas on top of all other panels/docks and show
    //! its parent view on top afterwards
    applyShellSurfaceFlags();

    QTimer::singleShot(100, this, [this]() {
        //! delay execution in order to take influence after last Canvas on top call
        if (m_parent) {
            m_parent->requestActivate();
        }
    });

    m_screenSyncTimer.start();
    QTimer::singleShot(400, this, &CanvasConfigView::syncGeometry);

    Q_EMIT showSignal();
}

void CanvasConfigView::focusOutEvent(QFocusEvent *ev)
{
    Q_UNUSED(ev);

    if (!m_latteView) {
        return;
    }

    const auto *focusWindow = qGuiApp->focusWindow();

    if (focusWindow && (focusWindow->flags().testFlag(Qt::Popup)
                        || focusWindow->flags().testFlag(Qt::ToolTip))) {
        return;
    }

    const auto parent = qobject_cast<PrimaryConfigView *>(m_parent);

    if (!parent->hasFocus()) {
        parent->hideConfigWindow();
    }
}

void CanvasConfigView::hideConfigWindow()
{
    if (m_shellSurface) {
        //! Avoid races where input events arrive after the surface starts teardown.
        close();
    } else {
        hide();
    }
}

//!BEGIN borders
void CanvasConfigView::updateEnabledBorders()
{
    if (!this->screen()) {
        return;
    }

    KSvg::FrameSvg::EnabledBorders borders = KSvg::FrameSvg::TopBorder;

    switch (m_latteView->location()) {
        case Plasma::Types::TopEdge:
            borders = KSvg::FrameSvg::BottomBorder;
            break;

        case Plasma::Types::LeftEdge:
            borders = KSvg::FrameSvg::RightBorder;
            break;

        case Plasma::Types::RightEdge:
            borders = KSvg::FrameSvg::LeftBorder;
            break;

        case Plasma::Types::BottomEdge:
            borders = KSvg::FrameSvg::TopBorder;
            break;

        default:
            break;
    }

    if (m_enabledBorders != borders) {
        m_enabledBorders = borders;
        m_corona->dialogShadows()->addWindow(this, m_enabledBorders);

        Q_EMIT enabledBordersChanged();
    }
}

//!END borders

}
}
