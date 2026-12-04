/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid

PlasmoidItem {
    id: root

    // These values mirror the persisted Plasma configuration enum.
    readonly property int pixelsMode: 0
    readonly property int percentageMode: 1
    readonly property int expandingMode: 2

    property QtObject latteBridge: null
    readonly property bool horizontal: Plasmoid.formFactor !== PlasmaCore.Types.Vertical
    readonly property int lengthMode: Plasmoid.configuration.lengthType
    readonly property bool expanding: lengthMode === expandingMode
    readonly property bool canResizeWithWheel: lengthMode === pixelsMode || lengthMode === percentageMode
    readonly property real thickness: latteBridge ? latteBridge.iconSize : Math.max(16, horizontal ? height : width)
    readonly property real spacerLength: lengthMode === pixelsMode ? Math.max(5, Plasmoid.configuration.lengthPixels)
                                         : lengthMode === percentageMode ? thickness * Math.max(10, Plasmoid.configuration.lengthPercentage) / 100
                                         : thickness

    Layout.fillWidth: horizontal && expanding
    Layout.fillHeight: !horizontal && expanding
    Layout.minimumWidth: horizontal ? (expanding ? 5 : spacerLength) : -1
    Layout.minimumHeight: horizontal ? -1 : (expanding ? 5 : spacerLength)
    Layout.preferredWidth: horizontal && !expanding ? spacerLength : -1
    Layout.preferredHeight: !horizontal && !expanding ? spacerLength : -1
    Layout.maximumWidth: horizontal && !expanding ? spacerLength : -1
    Layout.maximumHeight: !horizontal && !expanding ? spacerLength : -1

    function stepLength(direction: int) {
        if (lengthMode === pixelsMode) {
            Plasmoid.configuration.lengthPixels = Math.max(5, Math.min(4096, Plasmoid.configuration.lengthPixels + direction * 10));
        } else if (lengthMode === percentageMode) {
            Plasmoid.configuration.lengthPercentage = Math.max(10, Math.min(1000, Plasmoid.configuration.lengthPercentage + direction * 20));
        }
    }

    function increaseLength() { stepLength(1); }
    function decreaseLength() { stepLength(-1); }

    Plasmoid.icon: "distribute-horizontal-x"
    preferredRepresentation: fullRepresentation
    fullRepresentation: Rectangle {
        implicitWidth: root.horizontal ? root.spacerLength : root.thickness
        implicitHeight: root.horizontal ? root.thickness : root.spacerLength
        visible: !!root.latteBridge && root.latteBridge.inEditMode
        color: "transparent"
        border.color: spacerPalette.highlight
        border.width: 1
        opacity: 0.65

        SystemPalette { id: spacerPalette }
    }
}
