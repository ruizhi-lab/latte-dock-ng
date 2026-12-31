/*
    SPDX-FileCopyrightText: 2020 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.plasma.core as PlasmaCore
import org.kde.kirigami as Kirigami

import org.kde.latte.private.app as LatteApp
import org.kde.latte.core as LatteCore
import org.kde.latte.private.containment as LatteContainment

import "canvas" as CanvasComponent

Loader {
    id: configurationLoader

    // Inputs published by C++ (SubConfigView::setRootInput(), see
    // app/view/settings/subconfigview.h); they replace the context properties
    // of the same names. Every window root declares the same six, or
    // setInitialProperties() fails for the missing one; this tree only reads
    // latteView, plasmoid and themeExtended. They are nullable and notify,
    // because the window is re-pointed at another dock (setParentView()).
    property QtObject latteView
    property QtObject plasmoid
    property QtObject viewConfig
    property QtObject universalSettings
    property QtObject layoutsManager
    property QtObject themeExtended

    // The inputs are C++ objects without a registered QML type, so qmllint only
    // sees QtObject here; their members are resolved at runtime.
    // qmllint disable missing-property
    active: plasmoid && plasmoid.configuration && latteView
    // qmllint enable missing-property

    sourceComponent: Item{
        id: root
        // Read from the Loader explicitly: a property that reads its own name
        // would bind to itself instead of this root input.
        property var latteView: configurationLoader.latteView
        property var plasmoid: configurationLoader.plasmoid
        property var themeExtended: configurationLoader.themeExtended
        readonly property var canvasRootReference: root
        readonly property var latteViewReference: latteView
        readonly property var plasmoidReference: plasmoid
        readonly property var themeExtendedReference: themeExtended
        readonly property var graphicsSystemReference: graphicsSystem
        readonly property var theme: Kirigami.Theme
        readonly property var units: Kirigami.Units
        readonly property bool isVertical: plasmoid.formFactor === PlasmaCore.Types.Vertical
        readonly property bool isHorizontal: !isVertical

        property int animationSpeed: LatteCore.WindowSystem.compositingActive ? 500 : 0
        property int panelAlignment: plasmoid.configuration.alignment

        property real offset: {
            if (root.isHorizontal) {
                return width * (plasmoid.configuration.offset/100);
            } else {
                return height * (plasmoid.configuration.offset/100)
            }
        }

        property string appChosenShadowColor: {
            if (plasmoid.configuration.shadowColorType === LatteContainment.types.ThemeColorShadow) {
                var strC = String(theme.textColor);
                return strC.indexOf("#") === 0 ? strC.substr(1) : strC;
            } else if (plasmoid.configuration.shadowColorType === LatteContainment.types.UserColorShadow) {
                return plasmoid.configuration.shadowColor;
            }

            // default shadow color
            return "080808";
        }

        property string appShadowColorSolid: "#" + appChosenShadowColor

        //// BEGIN OF Behaviors
        Behavior on offset {
            NumberAnimation {
                id: offsetAnimation
                duration: animationSpeed
                easing.type: Easing.OutCubic
            }
        }
        //// END OF Behaviors

        Item {
            id: graphicsSystem
            readonly property bool isAccelerated: (GraphicsInfo.api !== GraphicsInfo.Software)
                                                  && (GraphicsInfo.api !== GraphicsInfo.Unknown)
        }

        // Keep the edited view visible even when the compositor stacks the
        // canvas above it after a Dock/Panel change.
        Item {
            id: blueprint
            anchors.fill: parent
            readonly property rect panel: root.latteView.absoluteGeometry
            readonly property rect canvas: root.latteView.positioner.canvasGeometry
            readonly property real cutLeft: Math.max(0, Math.min(width, panel.x - canvas.x))
            readonly property real cutRight: Math.max(cutLeft, Math.min(width, panel.x + panel.width - canvas.x))
            readonly property real cutTop: Math.max(0, Math.min(height, panel.y - canvas.y))
            readonly property real cutBottom: Math.max(cutTop, Math.min(height, panel.y + panel.height - canvas.y))

            opacity: root.latteView.blueprintEditing
                     ? 1 : Math.max(0, Math.min(1, root.plasmoid.configuration.editBackgroundOpacity))

            Repeater {
                model: [Qt.rect(0, 0, blueprint.width, blueprint.cutTop),
                        Qt.rect(0, blueprint.cutBottom, blueprint.width, blueprint.height - blueprint.cutBottom),
                        Qt.rect(0, blueprint.cutTop, blueprint.cutLeft, blueprint.cutBottom - blueprint.cutTop),
                        Qt.rect(blueprint.cutRight, blueprint.cutTop, blueprint.width - blueprint.cutRight, blueprint.cutBottom - blueprint.cutTop)]
                delegate: Item {
                    id: tileRegion
                    required property rect modelData
                    x: modelData.x
                    y: modelData.y
                    width: modelData.width
                    height: modelData.height
                    clip: true
                    visible: width > 0 && height > 0

                    Image {
                        x: -tileRegion.x
                        y: -tileRegion.y
                        width: blueprint.width
                        height: blueprint.height
                        fillMode: Image.Tile
                        source: root.latteView.blueprintTexture
                    }
                }
            }
        }

        LatteApp.ContextMenuLayer {
            id: contextMenuLayer
            anchors.fill: parent
            view: latteView
        }

        CanvasComponent.BlueprintLengthControls {
            id: ruler
            readonly property rect panel: root.latteView.absoluteGeometry
            readonly property rect canvas: root.latteView.positioner.canvasGeometry
            readonly property int edge: root.plasmoid.location
            readonly property bool vertical: root.isVertical
            // Keep the vertical ruler between the Stick buttons so the narrow
            // side band never stacks overlapping controls on top of each other.
            readonly property real bandStart: vertical ? (settingsOverlay.topOccupied + 8) : 0 // qmllint disable unqualified
            readonly property real bandLength: vertical ? Math.max(0, root.height - settingsOverlay.topOccupied - settingsOverlay.bottomOccupied - 16) : root.width // qmllint disable unqualified
            readonly property real span: (vertical ? bandLength : root.width) * configuration.maxLength / 100
            readonly property real displayedSpan: Math.min(vertical ? bandLength : root.width, Math.max(implicitWidth, span))
            readonly property real center: vertical ? (bandStart + bandLength / 2) : (panel.x + panel.width / 2 - canvas.x)
            readonly property real lead: Math.max(bandStart, Math.min((vertical ? bandLength : root.width) - displayedSpan, center - displayedSpan / 2))
            readonly property real cross: edge === PlasmaCore.Types.TopEdge || edge === PlasmaCore.Types.LeftEdge
                                          ? (vertical ? root.width : root.height) - height - 4 : 4
            readonly property rect inputRect: visible
                                             ? Qt.rect(vertical ? cross : lead, vertical ? lead : cross,
                                                       vertical ? height : width, vertical ? width : height)
                                             : Qt.rect(0, 0, 0, 0)

            configuration: root.plasmoid.configuration
            view: root.latteView
            width: displayedSpan
            height: implicitHeight
            x: vertical ? cross + (height - width) / 2 : lead
            y: vertical ? lead + (width - height) / 2 : cross
            rotation: vertical ? (edge === PlasmaCore.Types.LeftEdge ? 90 : -90) : 0
            visible: panel.width > 0 && panel.height > 0 && displayedSpan > 0
            z: 1

            onInputRectChanged: configurationLoader.viewConfig.setRulerInputRect(inputRect)
            Component.onCompleted: configurationLoader.viewConfig.setRulerInputRect(inputRect)
        }

        //! Settings Overlay
        CanvasComponent.SettingsOverlay {
            id: settingsOverlay
            // Qualify outer inputs explicitly: SettingsOverlay declares its own
            // latteViewReference/plasmoidReference aliases which would shadow
            // unqualified names here and create self-referencing bindings.
            root: canvasRootReference
            latteView: canvasRootReference.latteView // qmllint disable unqualified
            plasmoid: canvasRootReference.plasmoid // qmllint disable unqualified
            themeExtended: canvasRootReference.themeExtended
            graphicsSystem: graphicsSystemReference
            crossCenter: ruler.cross + ruler.height / 2 // qmllint disable unqualified
            anchors.fill: parent
        }
    }
}
