/*
    SPDX-FileCopyrightText: 2016 Smith AR <audoban@openmailbox.org>
    SPDX-FileCopyrightText: 2016 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import org.kde.plasma.core as PlasmaCore

ListView {
    id: footer

    required property var taskHost
    required property var taskModel
    required property var viewport

    readonly property real slotLength: footer.taskHost.appletAbilities.metrics.totals.length
    readonly property real slotThickness: footer.taskHost.appletAbilities.metrics.totals.thickness
    readonly property real contentThickness: (footer.taskHost.appletAbilities.parabolic.isHovered
                                             || footer.taskHost.appletAbilities.animations.hasThicknessAnimation)
                                            ? footer.taskHost.appletAbilities.metrics.mask.thickness.zoomedForItems
                                            : footer.taskHost.appletAbilities.metrics.mask.thickness.normalForItems

    visible: count > 0
    orientation: footer.taskHost.vertical ? ListView.Vertical : ListView.Horizontal
    interactive: false
    clip: false
    z: 1
    width: footer.taskHost.vertical ? contentThickness : contentWidth
    height: footer.taskHost.vertical ? contentHeight : contentThickness
    model: footer.taskHost.minimizedWindows?.orderedWindows ?? null

    moveDisplaced: Transition {
        NumberAnimation {
            properties: "x,y"
            duration: footer.taskHost.appletAbilities.animations.speedFactor.current * footer.taskHost.appletAbilities.animations.duration.large
            easing.type: Easing.Linear
        }
    }

    header: Item {
        z: 20
        x: footer.taskHost.vertical && footer.taskHost.location === PlasmaCore.Types.RightEdge ? footer.width - width : 0
        y: !footer.taskHost.vertical && footer.taskHost.location === PlasmaCore.Types.BottomEdge ? footer.height - height : 0
        width: !footer.visible ? 0 : footer.taskHost.vertical ? footer.slotThickness : Math.max(8, footer.slotLength / 4)
        height: !footer.visible ? 0 : footer.taskHost.vertical ? Math.max(8, footer.slotLength / 4) : footer.slotThickness
        Rectangle {
            anchors.centerIn: parent
            width: footer.taskHost.vertical ? footer.taskHost.appletAbilities.metrics.iconSize / 2 : 1
            height: footer.taskHost.vertical ? 1 : footer.taskHost.appletAbilities.metrics.iconSize / 2
            color: footer.taskHost.theme.textColor
            opacity: 0.35
        }
    }

    delegate: MinimizedWindowItem {
        taskHost: footer.taskHost
        taskModel: footer.taskModel
        viewport: footer.viewport
    }
}
