/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Controls as QtControls
import QtQuick.Layouts

import org.kde.plasma.components as PlasmaComponents
import org.kde.latte.core as LatteCore

Item {
    id: controls

    required property var configuration
    required property var view

    implicitWidth: buttons.implicitWidth
    implicitHeight: buttons.implicitHeight
    readonly property color rulerColor: view && view.blueprintEditing ? "#e3ecff" : rulerPalette.windowText

    SystemPalette { id: rulerPalette }

    function stepLength(steps: int) {
        const config = configuration;
        const oldMaximum = config.maxLength;
        const fixed = oldMaximum === config.minLength;
        const floor = oldMaximum < 30 ? 1 : 30;
        const maximum = Math.max(floor, fixed ? floor : config.minLength,
                                 Math.min(100, oldMaximum + 6 * steps));
        if (maximum === oldMaximum) {
            return;
        }

        const centered = config.alignment === LatteCore.types.Center || config.alignment === LatteCore.types.Justify;
        config.offset = LatteCore.Tools.boundedViewOffset(maximum, config.offset, centered);
        if (fixed && maximum < oldMaximum) {
            config.minLength = maximum;
        }
        config.maxLength = maximum;
        if (fixed && maximum > oldMaximum) {
            config.minLength = maximum;
        }
    }

    RowLayout {
        id: buttons
        anchors.fill: parent

        PlasmaComponents.ToolButton {
            objectName: "decreaseLength"
            icon.name: "go-previous"
            icon.color: controls.rulerColor
            text: i18n("Decrease Length")
            display: QtControls.AbstractButton.IconOnly
            onClicked: controls.stepLength(-1)
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredWidth: 12
            Layout.preferredHeight: 2
            color: controls.rulerColor
        }

        ColumnLayout {
            spacing: 0

            PlasmaComponents.Label {
                Layout.alignment: Qt.AlignHCenter
                color: controls.rulerColor
                text: i18n("Maximum Length") + " "
                      + i18nc("number in percentage, e.g. 85 %", "%1 %", controls.configuration.maxLength)
            }

            PlasmaComponents.ToolButton {
                objectName: "blueprintPencil"
                Layout.alignment: Qt.AlignHCenter
                icon.name: "document-edit"
                icon.color: controls.rulerColor
                text: i18n("Rearrange and configure your widgets")
                display: QtControls.AbstractButton.IconOnly
                Accessible.name: text
                checkable: true
                checked: controls.view ? controls.view.blueprintEditing : false
                onToggled: {
                    if (controls.view) {
                        controls.view.blueprintEditing = checked;
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredWidth: 12
            Layout.preferredHeight: 2
            color: controls.rulerColor
        }

        PlasmaComponents.ToolButton {
            objectName: "increaseLength"
            icon.name: "go-next"
            icon.color: controls.rulerColor
            text: i18n("Increase Length")
            display: QtControls.AbstractButton.IconOnly
            onClicked: controls.stepLength(1)
        }
    }

    // The companion accepts wheel input. The full canvas remains transparent
    // for input so that applet reorder and the right-click menu keep working.
    WheelHandler {
        id: wheelArea
        target: null
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        orientation: Qt.Vertical
        property real pendingDelta: 0

        onWheel: event => {
            if (event.phase === Qt.ScrollBegin) {
                pendingDelta = 0;
            }
            const delta = event.angleDelta.y !== 0 ? event.angleDelta.y : event.pixelDelta.y * 3;
            event.accepted = delta !== 0;
            if (delta !== 0) {
                pendingDelta += delta;
                const steps = Math.trunc(pendingDelta / 120);
                if (steps !== 0) {
                    pendingDelta -= steps * 120;
                    controls.stepLength(steps);
                }
                resetWheelDelta.restart();
            }
            if (event.phase === Qt.ScrollEnd) {
                pendingDelta = 0;
            }
        }
    }

    Timer {
        id: resetWheelDelta
        interval: 350
        onTriggered: wheelArea.pendingDelta = 0
    }
}
