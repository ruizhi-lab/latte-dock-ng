/*
    SPDX-FileCopyrightText: 2018 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "screenedgeghostwindow.h"

// local
#include "../view.h"
#include "../positioner.h"

// Qt
#include <QDebug>
#include <QSurfaceFormat>
#include <QQuickView>
#include <QTimer>

// KDE
#include <KWayland/Client/plasmashell.h>
#include <KWayland/Client/surface.h>
#include <KWindowSystem>

namespace Latte {
namespace ViewPart {

ScreenEdgeGhostWindow::ScreenEdgeGhostWindow(Latte::View *view, QScreen *targetScreen) :
    SubWindow(view, QStringLiteral("Screen Ghost Window")),
    m_targetScreen(targetScreen)
{
    if (m_debugMode) {
        m_showColor = QColor("purple");
        m_hideColor = QColor("blue");
    } else {
        m_showColor = QColor(Qt::transparent);
        m_hideColor = QColor(Qt::transparent);

        m_showColor.setAlpha(0);
        m_hideColor.setAlpha(1);
    }

    setColor(m_showColor);

    connect(m_latteView->positioner(), &Latte::ViewPart::Positioner::slideOffsetChanged, this, &ScreenEdgeGhostWindow::updateGeometry);

    if (m_targetScreen) {
        setScreen(m_targetScreen);
        connect(m_latteView, &QQuickView::screenChanged, this, [this]() {
            if (m_targetScreen) {
                setScreen(m_targetScreen);
            }
        });
        connect(m_targetScreen, &QScreen::geometryChanged, this, &ScreenEdgeGhostWindow::updateGeometry);
    }

    //! this timer is used in order to avoid fast enter/exit signals during first
    //! appearing after edge activation
    m_delayedMouseTimer.setSingleShot(true);
    m_delayedMouseTimer.setInterval(50);
    connect(&m_delayedMouseTimer, &QTimer::timeout, this, [this]() {
        if (m_delayedContainsMouse) {
            setContainsMouse(true);
        } else {
            setContainsMouse(false);
        }
    });

    updateGeometry();
    hideWithMask();
}

ScreenEdgeGhostWindow::~ScreenEdgeGhostWindow()
{
}

QString ScreenEdgeGhostWindow::validTitlePrefix() const
{
    if (m_targetScreen) {
        return QStringLiteral("#subghostedge#") + m_targetScreen->name() + QStringLiteral("#");
    }

    return QStringLiteral("#subghostedge#");
}

void ScreenEdgeGhostWindow::updateGeometry()
{
    if (m_latteView->positioner()->slideOffset() != 0) {
        return;
    }

    const QRect screenGeometry = m_targetScreen ? m_targetScreen->geometry() : m_latteView->screenGeometry();
    QRect newGeometry = m_latteView->absoluteGeometry();

    if (m_targetScreen) {
        if (m_latteView->formFactor() == Plasma::Types::Horizontal) {
            if (m_latteView->alignment() == Latte::Types::Left) {
                newGeometry.moveLeft(screenGeometry.left());
            } else if (m_latteView->alignment() == Latte::Types::Right) {
                newGeometry.moveRight(screenGeometry.right());
            } else {
                newGeometry.moveCenter(QPoint(screenGeometry.center().x(), newGeometry.center().y()));
            }
        } else {
            if (m_latteView->alignment() == Latte::Types::Top) {
                newGeometry.moveTop(screenGeometry.top());
            } else if (m_latteView->alignment() == Latte::Types::Bottom) {
                newGeometry.moveBottom(screenGeometry.bottom());
            } else {
                newGeometry.moveCenter(QPoint(newGeometry.center().x(), screenGeometry.center().y()));
            }
        }
    }

    m_thickness = 6;

    int length{30};
    int lengthDifference{0};

    if (m_latteView->formFactor() == Plasma::Types::Horizontal) {
        //! set minimum length to be 25% of screen width
        length = qMax(screenGeometry.width() / 4, qMin(m_latteView->absoluteGeometry().width(), screenGeometry.width() - 1));
        lengthDifference = qMax(0, length - m_latteView->absoluteGeometry().width()) / 2;
    } else {
        //! set minimum length to be 25% of screen height
        length = qMax(screenGeometry.height() / 4, qMin(m_latteView->absoluteGeometry().height(), screenGeometry.height() - 1));
        lengthDifference = qMax(0, length - m_latteView->absoluteGeometry().height()) / 2;
    }

    if (m_latteView->formFactor() == Plasma::Types::Horizontal) {
        int leftF = qMax(screenGeometry.left(), newGeometry.left() - lengthDifference);
        int rightF = qMax(screenGeometry.left(), qMin(screenGeometry.right(), newGeometry.right() + lengthDifference));
        newGeometry.setLeft(leftF);
        newGeometry.setRight(rightF);
    } else {
        int topF = qMax(screenGeometry.top(), newGeometry.top() - lengthDifference);
        int bottomF = qMax(screenGeometry.top(), qMin(screenGeometry.bottom(), newGeometry.bottom() + lengthDifference));
        newGeometry.setTop(topF);
        newGeometry.setBottom(bottomF);
    }

    if (m_latteView->location() == Plasma::Types::BottomEdge) {
        newGeometry.moveTop(screenGeometry.bottom() - m_thickness);
    } else if (m_latteView->location() == Plasma::Types::TopEdge) {
        newGeometry.moveTop(screenGeometry.top());
    } else if (m_latteView->location() == Plasma::Types::LeftEdge) {
        newGeometry.moveLeft(screenGeometry.left());
    } else if (m_latteView->location() == Plasma::Types::RightEdge) {
        newGeometry.moveLeft(screenGeometry.right() - m_thickness);
    }

    if (m_latteView->formFactor() == Plasma::Types::Horizontal) {
        newGeometry.setHeight(m_thickness + 1);
    } else {
        newGeometry.setWidth(m_thickness + 1);
    }

    m_calculatedGeometry = newGeometry;
    Q_EMIT calculatedGeometryChanged();
}

bool ScreenEdgeGhostWindow::containsMouse() const
{
    return m_containsMouse;
}

QScreen *ScreenEdgeGhostWindow::targetScreen() const
{
    return m_targetScreen;
}

void ScreenEdgeGhostWindow::setContainsMouse(bool contains)
{
    if (m_containsMouse == contains) {
        return;
    }

    m_containsMouse = contains;
    Q_EMIT containsMouseChanged(contains);
}

bool ScreenEdgeGhostWindow::event(QEvent *e)
{
    if (e->type() == QEvent::DragEnter || e->type() == QEvent::DragMove) {
        if (!m_containsMouse) {
            m_delayedContainsMouse = false;
            m_delayedMouseTimer.stop();
            setContainsMouse(true);
            Q_EMIT dragEntered();
        }
    } else if (e->type() == QEvent::Enter) {
        m_delayedContainsMouse = true;

        if (!m_delayedMouseTimer.isActive()) {
            m_delayedMouseTimer.start();
        }
    } else if (e->type() == QEvent::Leave || e->type() == QEvent::DragLeave) {
        m_delayedContainsMouse = false;

        if (!m_delayedMouseTimer.isActive()) {
            m_delayedMouseTimer.start();
        }
    }

    return SubWindow::event(e);
}

}
}
