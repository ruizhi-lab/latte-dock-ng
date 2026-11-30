/*
    SPDX-FileCopyrightText: 2019 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "persistentmenu.h"

namespace Latte {
namespace Settings {
namespace Layout {
namespace Delegate {

PersistentMenu::PersistentMenu(QWidget *parent)
  : QMenu(parent)
{
}

void PersistentMenu::setVisible(bool visible)
{
    // The close that QMenu starts for the release is stopped in closeEvent(). A direct hide()
    // during the release is refused here too.
    if (!visible && m_keepOpenForRelease) {
        return;
    }

    QMenu::setVisible(visible);
}

void
PersistentMenu::closeEvent(QCloseEvent *e)
{
    // Qt can hide the native popup after its close event is accepted, even if setVisible(false)
    // was refused. Ignore the close event to keep the popup open during an item release.
    if (m_keepOpenForRelease) {
        e->ignore();
        return;
    }

    QMenu::closeEvent(e);
}

int PersistentMenu::masterIndex() const
{
    return m_masterIndex;
}

void PersistentMenu::setMasterIndex(const int &index)
{
    if (m_masterIndex == index) {
        return;
    }

    m_masterIndex = index;
    Q_EMIT masterIndexChanged(index);
}

void PersistentMenu::mouseReleaseEvent(QMouseEvent *e)
{
    // QMenu::mouseReleaseEvent() closes the popup and then triggers the item, as on a normal menu.
    // This menu stays open after a click on an item, so the close of this release is vetoed
    // (closeEvent(), and setVisible() for a direct hide). The veto covers this call only: OK,
    // Cancel and a click outside the menu are not affected, and the flag cannot outlive the
    // release even when QMenu does not close the popup at all.
    // Failure mode without the veto: the popup closes at once, the editor commits without OK,
    // and the checked state is lost.
    const QAction *action = actionAt(e->pos());
    m_keepOpenForRelease = (action != nullptr);

    QMenu::mouseReleaseEvent(e);

    m_keepOpenForRelease = false;
}

}
}
}
}
