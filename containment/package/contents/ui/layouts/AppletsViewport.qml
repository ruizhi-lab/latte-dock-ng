/*
    SPDX-FileCopyrightText: 2026 Latte Dock NG contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

import org.kde.latte.core as LatteCore

Item {
    id: appletsViewport

    required property var containmentRoot
    readonly property var root: containmentRoot
    readonly property alias layout: grid
    readonly property alias flickable: viewport
    readonly property real contentLength: grid.contentLength

    property int alignment: LatteCore.types.BottomEdgeCenterAlign
    property real maximumLength: 0
    property real offset: 0
    property bool positionAnimationsEnabled: false
    property int pendingWheelDelta: 0

    readonly property real allocatedFixedLength: appletsViewport.root.scrollAppletsEnabled
                                                 ? Math.max(0, Math.min(maximumLength, grid.fixedContentLength))
                                                 : grid.fixedContentLength
    //! Preferred demand before the task viewport gets its own allocation.
    readonly property real requiredLength: grid.fixedContentLength + grid.preferredTasksLength
    //! Position the full grid, including parabolic edge spacers, and clip only
    //! the widget length that exceeds its share. Tasks scroll inside their own viewport.
    readonly property real visibleLength: (appletsViewport.root.isHorizontal ? grid.width : grid.height)
                                          - contentsExtraSpace
    readonly property real thickness: appletsViewport.root.isHorizontal ? grid.height : grid.width
    readonly property bool contentsExceed: contentsExtraSpace > 0
    readonly property real contentsExtraSpace: {
        const excess = Math.min(contentLength, grid.fixedContentLength - allocatedFixedLength);
        return excess >= 1 ? excess : 0;
    }
    readonly property real scrollFirstPos: 0
    readonly property real scrollLastPos: contentsExtraSpace
    readonly property real currentPos: appletsViewport.root.isHorizontal ? viewport.contentX : viewport.contentY
    readonly property bool animationsFinished: !horizontalAnimation.running && !verticalAnimation.running

    width: appletsViewport.root.isHorizontal ? visibleLength : thickness
    height: appletsViewport.root.isVertical ? visibleLength : thickness

    readonly property real availableSpace: appletsViewport.root.isHorizontal ? parent.width - width
                                                                              : parent.height - height
    property real positionAlongEdge: offset

    x: appletsViewport.root.isHorizontal ? positionAlongEdge
                                         : (alignment === LatteCore.types.RightEdgeCenterAlign
                                            || alignment === LatteCore.types.RightEdgeTopAlign
                                            || alignment === LatteCore.types.RightEdgeBottomAlign
                                            ? parent.width - width : 0)
    y: appletsViewport.root.isVertical ? positionAlongEdge
                                       : (alignment === LatteCore.types.TopEdgeCenterAlign
                                          || alignment === LatteCore.types.TopEdgeLeftAlign
                                          || alignment === LatteCore.types.TopEdgeRightAlign
                                          ? 0 : parent.height - height)

    state: {
        if (appletsViewport.root.isHorizontal) {
            if (alignment === LatteCore.types.BottomEdgeRightAlign
                    || alignment === LatteCore.types.TopEdgeRightAlign) {
                return "end";
            }
            if (alignment === LatteCore.types.BottomEdgeCenterAlign
                    || alignment === LatteCore.types.TopEdgeCenterAlign) {
                return "center";
            }
        } else {
            if (alignment === LatteCore.types.LeftEdgeBottomAlign
                    || alignment === LatteCore.types.RightEdgeBottomAlign) {
                return "end";
            }
            if (alignment === LatteCore.types.LeftEdgeCenterAlign
                    || alignment === LatteCore.types.RightEdgeCenterAlign) {
                return "center";
            }
        }
        return "";
    }

    states: [
        State {
            name: "center"
            PropertyChanges {
                appletsViewport.positionAlongEdge: appletsViewport.availableSpace / 2 + appletsViewport.offset
            }
        },
        State {
            name: "end"
            PropertyChanges {
                appletsViewport.positionAlongEdge: appletsViewport.availableSpace - appletsViewport.offset
            }
        }
    ]

    //! Zoom can change the length and offset every frame. Only changes of
    //! alignment should animate the viewport's position.
    transitions: Transition {
        enabled: appletsViewport.positionAnimationsEnabled
        NumberAnimation {
            properties: "positionAlongEdge"
            duration: 0.8 * appletsViewport.root.animations.duration.proposed
            easing.type: Easing.OutCubic
        }
    }

    function increasePos() {
        increasePosWithStep(appletsViewport.root.metrics.totals.length * 3.5);
    }

    function decreasePos() {
        decreasePosWithStep(appletsViewport.root.metrics.totals.length * 3.5);
    }

    function increasePosWithStep(step) {
        if (appletsViewport.root.isHorizontal) {
            viewport.contentX = Math.min(scrollLastPos, viewport.contentX + step);
        } else {
            viewport.contentY = Math.min(scrollLastPos, viewport.contentY + step);
        }
    }

    function decreasePosWithStep(step) {
        if (appletsViewport.root.isHorizontal) {
            viewport.contentX = Math.max(scrollFirstPos, viewport.contentX - step);
        } else {
            viewport.contentY = Math.max(scrollFirstPos, viewport.contentY - step);
        }
    }

    function scrollByWheel(deltaX, deltaY) {
        if (!contentsExceed || appletsViewport.root.manualScrollAppletsType === 0) {
            return false;
        }

        const verticalWheel = Math.abs(deltaY) >= Math.abs(deltaX);
        if (appletsViewport.root.manualScrollAppletsType === 1 && verticalWheel !== appletsViewport.root.isVertical) {
            return false;
        }

        const delta = verticalWheel ? deltaY : deltaX;
        if (delta === 0) {
            return false;
        }
        if (!wheelDelayer.running) {
            if (pendingWheelDelta * delta < 0) {
                pendingWheelDelta = 0;
            }
            pendingWheelDelta += delta;
            wheelGestureTimeout.restart();
            if (Math.abs(pendingWheelDelta) <= 96) {
                return true;
            }
            if (pendingWheelDelta > 0) {
                decreasePos();
            } else {
                increasePos();
            }
            wheelGestureTimeout.stop();
            pendingWheelDelta = 0;
            wheelDelayer.start();
        }
        return true;
    }

    function directionAtPoint(point) {
        if (!contentsExceed) {
            return 0;
        }
        const length = appletsViewport.root.isVertical ? height : width;
        const position = appletsViewport.root.isVertical ? point.y : point.x;
        const trigger = Math.min(appletsViewport.root.metrics.iconSize + appletsViewport.root.metrics.totals.lengthEdge,
                                 length / 3);
        if (position < trigger && currentPos > scrollFirstPos) {
            return -1;
        }
        if (position > length - trigger && currentPos < scrollLastPos) {
            return 1;
        }
        return 0;
    }

    function autoScrollAtPoint(point) {
        const direction = directionAtPoint(point);
        if (!animationsFinished || direction === 0) {
            return;
        }
        if (direction < 0) {
            decreasePosWithStep(appletsViewport.root.metrics.totals.length);
        } else {
            increasePosWithStep(appletsViewport.root.metrics.totals.length);
        }
    }

    onContentsExtraSpaceChanged: {
        if (appletsViewport.root.isHorizontal) {
            viewport.contentX = Math.max(scrollFirstPos, Math.min(scrollLastPos, viewport.contentX));
        } else {
            viewport.contentY = Math.max(scrollFirstPos, Math.min(scrollLastPos, viewport.contentY));
        }
    }

    Connections {
        target: appletsViewport.root
        function onIsHorizontalChanged() {
            viewport.contentX = 0;
            viewport.contentY = 0;
        }
    }

    Flickable {
        id: viewport
        anchors.fill: parent
        clip: appletsViewport.contentsExceed
        flickableDirection: appletsViewport.root.isVertical ? Flickable.VerticalFlick : Flickable.HorizontalFlick
        interactive: false
        contentWidth: grid.width
        contentHeight: grid.height

        AppletsContainer {
            id: grid
            containmentRoot: appletsViewport.root
            visibleLength: appletsViewport.visibleLength
            fixedViewportLength: appletsViewport.allocatedFixedLength
            alignment: appletsViewport.alignment
            offset: 0
        }

        Behavior on contentX {
            NumberAnimation {
                id: horizontalAnimation
                duration: appletsViewport.root.animations.speedFactor.current * 4.1 * appletsViewport.root.animations.duration.large
                easing.type: Easing.OutQuad
            }
        }
        Behavior on contentY {
            NumberAnimation {
                id: verticalAnimation
                duration: appletsViewport.root.animations.speedFactor.current * 4.1 * appletsViewport.root.animations.duration.large
                easing.type: Easing.OutQuad
            }
        }
    }

    Rectangle {
        visible: appletsViewport.contentsExceed
        x: 0
        y: 0
        z: 2
        width: appletsViewport.root.isHorizontal ? appletsViewport.gradientLength : appletsViewport.thickness
        height: appletsViewport.root.isVertical ? appletsViewport.gradientLength : appletsViewport.thickness
        opacity: 0.4
        gradient: Gradient {
            orientation: appletsViewport.root.isHorizontal ? Gradient.Horizontal : Gradient.Vertical
            GradientStop { position: 0.0; color: appletsViewport.currentPos > appletsViewport.scrollFirstPos ? appletsViewport.root.myView.itemShadow.shadowSolidColor : "transparent" }
            GradientStop { position: 1.0; color: "transparent" }
        }
    }

    Rectangle {
        visible: appletsViewport.contentsExceed
        x: appletsViewport.root.isHorizontal ? appletsViewport.width - width : 0
        y: appletsViewport.root.isVertical ? appletsViewport.height - height : 0
        z: 2
        width: appletsViewport.root.isHorizontal ? appletsViewport.gradientLength : appletsViewport.thickness
        height: appletsViewport.root.isVertical ? appletsViewport.gradientLength : appletsViewport.thickness
        opacity: 0.4
        gradient: Gradient {
            orientation: appletsViewport.root.isHorizontal ? Gradient.Horizontal : Gradient.Vertical
            GradientStop { position: 0.0; color: "transparent" }
            GradientStop { position: 1.0; color: appletsViewport.currentPos < appletsViewport.scrollLastPos ? appletsViewport.root.myView.itemShadow.shadowSolidColor : "transparent" }
        }
    }

    readonly property real gradientLength: appletsViewport.root.metrics.iconSize / 3

    Timer {
        id: wheelDelayer
        interval: 400
        repeat: false
    }

    Timer {
        id: wheelGestureTimeout
        interval: wheelDelayer.interval
        onTriggered: appletsViewport.pendingWheelDelta = 0
    }
}
