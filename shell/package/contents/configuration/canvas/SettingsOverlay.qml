/*
    SPDX-FileCopyrightText: 2019 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import org.kde.plasma.core as PlasmaCore

import org.kde.latte.core as LatteCore

//import "../../code/ColorizerTools.js" as ColorizerTools

Item{
    id: settingsRoot
    required property var root
    required property var latteView
    required property var plasmoid
    required property var themeExtended
    required property var graphicsSystem
    readonly property var settingsOverlayReference: settingsRoot
    readonly property var hostRootReference: root
    readonly property var latteViewReference: latteView
    readonly property var plasmoidReference: plasmoid
    readonly property bool containsMouse: false /*headerSettings.containsMouse || ruler.containsMouse
                                          || tooltipMouseArea.containsMouse || editBackMouseArea.containsMouse*/
    readonly property int thickness: headerSettings.thickness + spacing * 2
    readonly property int spacing: 4

    property int textShadow: {
        if (textColorIsDark)  {
            return 1;
        } else {
            return 6;
        }
    }

    property string tooltip: ""

    readonly property real textColorBrightness: LatteCore.Tools.colorBrightness(textColor)
    readonly property bool textColorIsDark: textColorBrightness < 127.5

    readonly property color bestContrastedTextColor: {
        if (latteView && latteView.colorizer && latteView.colorizer.textColor !== undefined) {
            return latteView.colorizer.textColor;
        }

        if (themeExtended) {
            return latteView && latteView.colorizer && latteView.colorizer.currentBackgroundBrightness > 127.5 ?
                        themeExtended.lightTheme.textColor :
                        themeExtended.darkTheme.textColor;
        }

        return latteView && latteView.layout ? latteView.layout.textColor : "#D7E3FF";
    }

    readonly property color textColor: bestContrastedTextColor

    // Use the same resolved bounds as the view's input region. Recalculating
    // from configured percentages misses the space taken by adjacent panels.
    readonly property rect panelBounds: latteView ? latteView.absoluteGeometry : Qt.rect(0, 0, 0, 0)
    readonly property rect canvasBounds: latteView && latteView.positioner
                                        ? latteView.positioner.canvasGeometry : Qt.rect(0, 0, 0, 0)

    layer.enabled: graphicsSystem.isAccelerated
    layer.effect: MultiEffect {
        required property var settings
        shadowEnabled: true
        shadowColor: settings.root.appShadowColorSolid
        shadowBlur: Math.min(settings.textShadow / 64.0, 1.0)
        settings: settingsRoot
    }

    Item {
        id: ruler
        readonly property bool horizontal: settingsRoot.root.isHorizontal
        readonly property rect panel: settingsRoot.panelBounds
        readonly property rect canvas: settingsRoot.canvasBounds
        readonly property int edge: settingsRoot.plasmoid ? settingsRoot.plasmoid.location : PlasmaCore.Types.Desktop
        readonly property int depth: 6
        readonly property real axisStart: horizontal ? panel.x - canvas.x : panel.y - canvas.y
        readonly property real axisEnd: axisStart + (horizontal ? panel.width : panel.height)
        readonly property real axisLimit: horizontal ? settingsRoot.width : settingsRoot.height
        readonly property real start: Math.max(0, axisStart)
        readonly property real length: Math.max(0, Math.min(axisLimit, axisEnd) - start)
        readonly property real inwardSide: {
            switch (edge) {
            case PlasmaCore.Types.TopEdge:
                return panel.y + panel.height - canvas.y;
            case PlasmaCore.Types.BottomEdge:
                return panel.y - canvas.y - depth;
            case PlasmaCore.Types.LeftEdge:
                return panel.x + panel.width - canvas.x;
            case PlasmaCore.Types.RightEdge:
                return panel.x - canvas.x - depth;
            default:
                return 0;
            }
        }
        readonly property real crossPosition: Math.max(0, Math.min(inwardSide,
            (horizontal ? settingsRoot.height : settingsRoot.width) - depth))

        // Qt 6.11 qmllint misses entries in this Q_GADGET value-type enum.
        // qmllint disable missing-enum-entry
        visible: !!settingsRoot.latteView && settingsRoot.latteView.type === LatteCore.types.ViewType.PanelView
                 && length >= depth && panel.width > 0 && panel.height > 0
        // qmllint enable missing-enum-entry
        x: horizontal ? start : crossPosition
        y: horizontal ? crossPosition : start
        width: horizontal ? length : depth
        height: horizontal ? depth : length

        Rectangle {
            anchors.centerIn: parent
            width: ruler.horizontal ? ruler.width : 1
            height: ruler.horizontal ? 1 : ruler.height
            color: settingsRoot.textColor
        }

        Repeater {
            model: 2
            delegate: Rectangle {
                required property int index
                x: ruler.horizontal && index === 1 ? ruler.width - width : 0
                y: !ruler.horizontal && index === 1 ? ruler.height - height : 0
                width: ruler.horizontal ? 1 : ruler.width
                height: ruler.horizontal ? ruler.height : 1
                color: settingsRoot.textColor
            }
        }
    }

    HeaderSettings{
        id: headerSettings
        root: settingsOverlayReference.hostRootReference
        latteView: settingsOverlayReference.latteViewReference
        plasmoid: settingsOverlayReference.plasmoidReference
        settingsRoot: settingsOverlayReference
    }
}
