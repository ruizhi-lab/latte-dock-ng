/*
    SPDX-FileCopyrightText: 2026 Latte Dock NG contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import org.kde.taskmanager as TaskManager
import org.kde.latte.components as LatteComponents

Column {
    id: switcher

    required property var windowsTracker
    required property int buttonSize
    required property bool editing

    spacing: 2

    TaskManager.VirtualDesktopInfo {
        id: desktops
    }

    Repeater {
        model: desktops.desktopIds

        delegate: LatteComponents.Button {
            required property int index
            required property var modelData

            width: switcher.width
            height: switcher.buttonSize
            text: Number(index + 1).toLocaleString(Qt.locale(), 'f', 0)
            tooltip: desktops.desktopNames[index] || ""
            Accessible.name: tooltip || text
            enabled: !switcher.editing && switcher.windowsTracker !== null
            highlighted: modelData === desktops.currentDesktop
            onClicked: switcher.windowsTracker.activateVirtualDesktop(String(modelData))
        }
    }
}
