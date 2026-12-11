/*
    SPDX-FileCopyrightText: 2016 Smith AR <audoban@openmailbox.org>
    SPDX-FileCopyrightText: 2016 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import org.kde.plasma.core as PlasmaCore

ListView {
    id: section

    required property var taskHost
    required property var taskModel
    required property var viewport

    readonly property real slotLength: section.taskHost.appletAbilities.metrics.totals.length
    readonly property real slotThickness: section.taskHost.appletAbilities.metrics.totals.thickness
    readonly property real contentThickness: (section.taskHost.appletAbilities.parabolic.isHovered
                                             || section.taskHost.appletAbilities.animations.hasThicknessAnimation)
                                            ? section.taskHost.appletAbilities.metrics.mask.thickness.zoomedForItems
                                            : section.taskHost.appletAbilities.metrics.mask.thickness.normalForItems

    visible: count > 0
    orientation: section.taskHost.vertical ? ListView.Vertical : ListView.Horizontal
    interactive: false
    clip: false
    z: 1
    width: section.taskHost.vertical ? contentThickness : contentWidth
    height: section.taskHost.vertical ? contentHeight : contentThickness
    model: section.taskHost.minimizedWindows?.orderedWindows ?? null

    moveDisplaced: Transition {
        NumberAnimation {
            properties: "x,y"
            duration: section.taskHost.appletAbilities.animations.speedFactor.current * section.taskHost.appletAbilities.animations.duration.large
            easing.type: Easing.Linear
        }
    }

    header: Item {
        z: 20
        x: section.taskHost.vertical && section.taskHost.location === PlasmaCore.Types.RightEdge ? section.width - width : 0
        y: !section.taskHost.vertical && section.taskHost.location === PlasmaCore.Types.BottomEdge ? section.height - height : 0
        width: !section.visible ? 0 : section.taskHost.vertical ? section.slotThickness : Math.max(8, section.slotLength / 4)
        height: !section.visible ? 0 : section.taskHost.vertical ? Math.max(8, section.slotLength / 4) : section.slotThickness
        Rectangle {
            anchors.centerIn: parent
            width: section.taskHost.vertical ? section.taskHost.appletAbilities.metrics.iconSize / 2 : 1
            height: section.taskHost.vertical ? 1 : section.taskHost.appletAbilities.metrics.iconSize / 2
            color: section.taskHost.theme.textColor
            opacity: 0.35
        }
    }

    delegate: MinimizedWindowItem {
        taskHost: section.taskHost
        taskModel: section.taskModel
        viewport: section.viewport
    }
}
