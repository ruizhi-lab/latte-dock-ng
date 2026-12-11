/*
    SPDX-FileCopyrightText: 2016 Smith AR <audoban@openmailbox.org>
    SPDX-FileCopyrightText: 2016 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import org.kde.plasma.core as PlasmaCore

ListView {
    id: minimizedSection

    required property var taskHost
    required property var taskModel
    required property var viewport

    readonly property real slotLength: minimizedSection.taskHost.appletAbilities.metrics.totals.length
    readonly property real slotThickness: minimizedSection.taskHost.appletAbilities.metrics.totals.thickness
    readonly property real contentThickness: (minimizedSection.taskHost.appletAbilities.parabolic.isHovered
                                             || minimizedSection.taskHost.appletAbilities.animations.hasThicknessAnimation)
                                            ? minimizedSection.taskHost.appletAbilities.metrics.mask.thickness.zoomedForItems
                                            : minimizedSection.taskHost.appletAbilities.metrics.mask.thickness.normalForItems

    visible: count > 0
    orientation: minimizedSection.taskHost.vertical ? ListView.Vertical : ListView.Horizontal
    interactive: false
    clip: false
    z: 1
    width: minimizedSection.taskHost.vertical ? contentThickness : contentWidth
    height: minimizedSection.taskHost.vertical ? contentHeight : contentThickness
    model: minimizedSection.taskHost.minimizedWindows?.orderedWindows ?? null

    moveDisplaced: Transition {
        NumberAnimation {
            properties: "x,y"
            duration: minimizedSection.taskHost.appletAbilities.animations.speedFactor.current * minimizedSection.taskHost.appletAbilities.animations.duration.large
            easing.type: Easing.Linear
        }
    }

    header: Item {
        z: 20
        x: minimizedSection.taskHost.vertical && minimizedSection.taskHost.location === PlasmaCore.Types.RightEdge ? minimizedSection.width - width : 0
        y: !minimizedSection.taskHost.vertical && minimizedSection.taskHost.location === PlasmaCore.Types.BottomEdge ? minimizedSection.height - height : 0
        width: !minimizedSection.visible ? 0 : minimizedSection.taskHost.vertical ? minimizedSection.slotThickness : Math.max(8, minimizedSection.slotLength / 4)
        height: !minimizedSection.visible ? 0 : minimizedSection.taskHost.vertical ? Math.max(8, minimizedSection.slotLength / 4) : minimizedSection.slotThickness
        Rectangle {
            anchors.centerIn: parent
            width: minimizedSection.taskHost.vertical ? minimizedSection.taskHost.appletAbilities.metrics.iconSize / 2 : 1
            height: minimizedSection.taskHost.vertical ? 1 : minimizedSection.taskHost.appletAbilities.metrics.iconSize / 2
            color: minimizedSection.taskHost.theme.textColor
            opacity: 0.35
        }
    }

    delegate: MinimizedWindowItem {
        taskHost: minimizedSection.taskHost
        taskModel: minimizedSection.taskModel
        viewport: minimizedSection.viewport
    }
}
