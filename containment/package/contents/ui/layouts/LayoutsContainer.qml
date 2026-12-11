/*
    SPDX-FileCopyrightText: 2016 Smith AR <audoban@openmailbox.org>
    SPDX-FileCopyrightText: 2016 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

import org.kde.plasma.core as PlasmaCore

import org.kde.latte.private.app as LatteApp
import org.kde.latte.core as LatteCore
import org.kde.latte.private.containment as LatteContainment

import "../debugger" as Debugger

Item{
    id: layoutsContainer
    required property var containmentRoot
    readonly property var root: containmentRoot
    required property var latteView
    required property var visibilityManager
    required property var background
    required property var myView
    required property var plasmoid
    required property var metrics
    required property var layouter
    //! WorkAround: Do not use "visible" because when it becomes "false" the contained applets can hide/show their elements.
    //! That approach can create a conflict with Latte Tasks that after showing the view they reshow windows
    //! that were already shown before hiding.
    //! visible: !(latteView && latteView.visibility.isHidden)
    opacity: !(latteView && latteView.visibility.isHidden) ? 1 : 0

    readonly property bool isHidden: root.inStartup || (latteView && latteView.visibility && latteView.visibility.isHidden)

    // Keep the Latte window full-screen while moving the shared item layout
    // away from a same-screen Plasma panel.
    readonly property int externalPanelTopMargin: root.isVertical && effectiveItemsAlignment === LatteCore.types.Top && latteView && latteView.positioner
                                                   ? latteView.positioner.externalPanelTopMargin : 0
    readonly property int externalPanelBottomMargin: root.isVertical && effectiveItemsAlignment === LatteCore.types.Bottom && latteView && latteView.positioner
                                                      ? latteView.positioner.externalPanelBottomMargin : 0
    readonly property int externalPanelLeftMargin: root.isHorizontal && effectiveItemsAlignment === LatteCore.types.Left && latteView && latteView.positioner
                                                   ? latteView.positioner.externalPanelLeftMargin : 0
    readonly property int externalPanelRightMargin: root.isHorizontal && effectiveItemsAlignment === LatteCore.types.Right && latteView && latteView.positioner
                                                    ? latteView.positioner.externalPanelRightMargin : 0
    readonly property int externalPanelLengthMargins: externalPanelTopMargin + externalPanelBottomMargin
                                                     + externalPanelLeftMargin + externalPanelRightMargin

    property int currentSpot: -1000
    property Item autoScrollViewport: null
    property point autoScrollPosition: Qt.point(-1, -1)
    property int autoScrollDirection: 0

    readonly property alias startLayout : _startViewport.layout
    readonly property alias mainLayout: _mainViewport.layout
    readonly property alias endLayout: _endViewport.layout
    readonly property alias _startLayout: _startViewport.layout
    readonly property alias _mainLayout: _mainViewport
    readonly property alias _endLayout: _endViewport.layout
    readonly property alias startViewport: _startViewport
    readonly property alias mainViewport: _mainViewport
    readonly property alias endViewport: _endViewport
    readonly property alias contextMenuIsShown: contextMenuLayer.menuIsShown
    readonly property alias widgetMenu: contextMenuLayer

    signal contentsLengthChanged();

    // VisibilityManager animates x for vertical docks and y for horizontal
    // docks. Keep that coordinate when suspending its binding so Qt does
    // not reset the slide's starting position or overwrite an animated frame.
    Binding {
        target: layoutsContainer
        property: "x"
        when: !visibilityManager.inRelocationAnimation
              && !(root.isVertical && (visibilityManager.inSlidingIn || visibilityManager.inSlidingOut))
        restoreMode: Binding.RestoreNone
        value: {
            if (latteView && root.isHorizontal && root.myView.alignment === LatteCore.types.Justify) {
                if (root.singleRowLayoutEnabled) {
                    return layoutsContainer.externalPanelLeftMargin;
                }

                return ((latteView.width/2) - (root.maxLength/2) + background.offset + layoutsContainer.externalPanelLeftMargin);
            } else {
                if (layoutsContainer.isHidden && root.isVertical) {
                    if (LatteCore.WindowSystem.compositingActive) {
                        return visibilityManager.slidingOutToPos;
                    } else {
                        if ((plasmoid.location===PlasmaCore.Types.LeftEdge)||(plasmoid.location===PlasmaCore.Types.TopEdge)) {
                            return visibilityManager.slidingOutToPos + 1;
                        } else {
                            return visibilityManager.slidingOutToPos - 1;
                        }
                    }
                } else {
                    return 0;
                }
            }
        }
    }

    Binding{
        target: layoutsContainer
        property: "y"
        when: !visibilityManager.inRelocationAnimation
              && !(root.isHorizontal && (visibilityManager.inSlidingIn || visibilityManager.inSlidingOut))
        restoreMode: Binding.RestoreNone
        value: {
            if (latteView && root.isVertical && root.myView.alignment === LatteCore.types.Justify) {
                if (root.singleRowLayoutEnabled) {
                    return layoutsContainer.externalPanelTopMargin;
                }

                return ((latteView.height/2) - (root.maxLength/2) + background.offset + layoutsContainer.externalPanelTopMargin);
            } else {
                if (layoutsContainer.isHidden && root.isHorizontal) {
                    if (LatteCore.WindowSystem.compositingActive) {
                        return visibilityManager.slidingOutToPos;
                    } else {
                        if ((plasmoid.location===PlasmaCore.Types.LeftEdge)||(plasmoid.location===PlasmaCore.Types.TopEdge)) {
                            return visibilityManager.slidingOutToPos + 1;
                        } else {
                            return visibilityManager.slidingOutToPos - 1;
                        }
                    }
                } else {
                    return layoutsContainer.externalPanelTopMargin;
                }
            }
        }
    }

    width: Math.max(0, (root.isHorizontal && root.myView.alignment === LatteCore.types.Justify && !root.singleRowLayoutEnabled ? root.maxLength : parent.width)
                   - externalPanelLeftMargin - externalPanelRightMargin)
    height: root.isVertical
            ? Math.max(0, (root.myView.alignment === LatteCore.types.Justify && !root.singleRowLayoutEnabled ? root.maxLength : parent.height)
                       - externalPanelTopMargin - externalPanelBottomMargin)
            : parent.height
    z:10

    property bool animationSent: false
    property bool shouldCheckHalfs: (plasmoid.configuration.alignment === LatteCore.types.Justify) && (mainLayout.children>1)
    readonly property int effectiveItemsAlignment: root.myView.alignment === LatteCore.types.Justify
                                                  ? normalizedItemsAlignment(root.myView.itemsAlignment)
                                                  : root.myView.alignment

    property int contentsWidth: root.isHorizontal ? _startViewport.visibleLength + _mainViewport.visibleLength + _endViewport.visibleLength :
                                                    Math.max(startLayout.width, mainLayout.width ,endLayout.width)
    property int contentsHeight: root.isVertical ? _startViewport.visibleLength + _mainViewport.visibleLength + _endViewport.visibleLength :
                                                   Math.max(startLayout.height, mainLayout.height, endLayout.height)
    readonly property int modernContentsWidth: root.isHorizontal ? startLayout.implicitWidth + mainLayout.implicitWidth + endLayout.implicitWidth :
                                                                   Math.max(startLayout.implicitWidth, mainLayout.implicitWidth, endLayout.implicitWidth)
    readonly property int modernContentsHeight: root.isVertical ? startLayout.implicitHeight + mainLayout.implicitHeight + endLayout.implicitHeight :
                                                                  Math.max(startLayout.implicitHeight, mainLayout.implicitHeight, endLayout.implicitHeight)

    readonly property int appletsAvailableLength: Math.max(0, root.maxLength - background.totals.paddingsLength
                                                           - externalPanelLengthMargins)

    function allocatedViewportLengths(contents, available) {
        const total = contents.reduce((sum, length) => sum + length, 0);
        if (total <= available) {
            return contents;
        }

        const minimums = contents.map(length => Math.min(length, 3 * metrics.totals.length));
        const minimumTotal = minimums.reduce((sum, length) => sum + length, 0);
        if (minimumTotal >= available) {
            return minimumTotal > 0 ? minimums.map(length => length * available / minimumTotal)
                                    : contents.map(() => 0);
        }

        const remaining = available - minimumTotal;
        const demandTotal = total - minimumTotal;
        return contents.map((length, index) => minimums[index]
                            + (length - minimums[index]) * remaining / demandTotal);
    }

    readonly property var appletViewportAllocations: {
        const widgets = [startLayout.fixedContentLength, mainLayout.fixedContentLength, endLayout.fixedContentLength];
        const tasks = startLayout.preferredTasksLength + mainLayout.preferredTasksLength + endLayout.preferredTasksLength;
        const contents = [tasks, ...widgets];
        if (!root.scrollAppletsEnabled) {
            return contents;
        }
        return allocatedViewportLengths(contents, appletsAvailableLength);
    }
    readonly property var appletWidgetViewportLengths: appletViewportAllocations.slice(1)
    readonly property var appletViewportLengths: [
        _startViewport.contentLength - startLayout.fixedContentLength + appletWidgetViewportLengths[0],
        _mainViewport.contentLength - mainLayout.fixedContentLength + appletWidgetViewportLengths[1],
        _endViewport.contentLength - endLayout.fixedContentLength + appletWidgetViewportLengths[2]
    ]


    readonly property int backgroundShadowTailLength: {
        if (root.myView.alignment === LatteCore.types.Left) {
            return background.shadows.left;
        } else if (root.myView.alignment === LatteCore.types.Right) {
            return background.shadows.right;
        } else if (root.myView.alignment === LatteCore.types.Top) {
            return background.shadows.top;
        } else if (root.myView.alignment === LatteCore.types.Bottom) {
            return background.shadows.bottom;
        }

        //! centered case
        return root.isHorizontal ? background.shadows.left : background.shadows.top;
    }

    readonly property int backgroundShadowHeadLength: {
        if (root.myView.alignment === LatteCore.types.Left) {
            return background.shadows.right;
        } else if (root.myView.alignment === LatteCore.types.Right) {
            return background.shadows.left;
        } else if (root.myView.alignment === LatteCore.types.Top) {
            return background.shadows.bottom;
        } else if (root.myView.alignment === LatteCore.types.Bottom) {
            return background.shadows.top;
        }

        //! centered case
        return root.isHorizontal ? background.shadows.right : background.shadows.bottom;
    }

    readonly property int lengthTailPadding: {
        var minimumPadding = metrics.margin.length;
        var bestMatchingPadding = 0;

        if (root.myView.alignment === LatteCore.types.Left) {
            bestMatchingPadding = Math.max(background.paddings.left, minimumPadding) - minimumPadding;
        } else if (root.myView.alignment === LatteCore.types.Right) {
            bestMatchingPadding = Math.max(background.paddings.right, minimumPadding) - minimumPadding;
        } else if (root.myView.alignment === LatteCore.types.Top) {
            bestMatchingPadding = Math.max(background.paddings.top, minimumPadding) - minimumPadding;
        } else if (root.myView.alignment === LatteCore.types.Bottom) {
            bestMatchingPadding = Math.max(background.paddings.bottom, minimumPadding) - minimumPadding;
        } else if (root.myView.alignment === LatteCore.types.Center) {
            bestMatchingPadding = Math.max(background.paddings.left, minimumPadding) - minimumPadding;
        } else if (root.myView.alignment === LatteCore.types.Justify) {
            var backpadding = root.isHorizontal ? background.paddings.left : background.paddings.top;
            bestMatchingPadding = Math.max(backpadding, minimumPadding) - minimumPadding;
        }

        //shadow is already calculated in Justify mode
        return root.myView.alignment !== LatteCore.types.Justify ? backgroundShadowTailLength + bestMatchingPadding : bestMatchingPadding;
    }

    readonly property int lengthHeadPadding: {
        var minimumPadding = metrics.margin.length;
        var bestMatchingPadding = 0;

        if (root.myView.alignment === LatteCore.types.Left) {
            bestMatchingPadding = Math.max(background.paddings.right, minimumPadding) - minimumPadding;
        } else if (root.myView.alignment === LatteCore.types.Right) {
            bestMatchingPadding = Math.max(background.paddings.left, minimumPadding) - minimumPadding;
        } else if (root.myView.alignment === LatteCore.types.Top) {
            bestMatchingPadding = Math.max(background.paddings.bottom, minimumPadding) - minimumPadding;
        } else if (root.myView.alignment === LatteCore.types.Bottom) {
            bestMatchingPadding = Math.max(background.paddings.top, minimumPadding) - minimumPadding;
        } else if (root.myView.alignment === LatteCore.types.Center) {
            bestMatchingPadding = Math.max(background.paddings.right, minimumPadding) - minimumPadding;
        } else if (root.myView.alignment === LatteCore.types.Justify) {
            var backpadding = root.isHorizontal ? background.paddings.right : background.paddings.bottom;
            bestMatchingPadding = Math.max(backpadding, minimumPadding) - minimumPadding;
        }

        //shadow is already calculated in Justify mode
        return root.myView.alignment !== LatteCore.types.Justify ? backgroundShadowHeadLength + bestMatchingPadding : bestMatchingPadding;
    }

    onContentsWidthChanged: {
        if (root.isHorizontal){
            var firstHalfExited = false;
            var secondHalfExited = false;

            if (shouldCheckHalfs){
                firstHalfExited = ( (_startViewport.visibleLength + _mainViewport.visibleLength/2) >= root.maxLength/2 );
                secondHalfExited = ( (_endViewport.visibleLength + _mainViewport.visibleLength/2) >= root.maxLength/2 );
            }

            if (latteView && ((contentsWidth >= root.maxLength) || firstHalfExited || secondHalfExited)) {
                autosize.updateIconSize();
            }

            if (!animationSent) {
                animationSent = true;
                animations.needLength.addEvent(layoutsContainer);
            }

            contentsLengthChanged();

            delayUpdateMaskArea.start();
        }
    }

    onContentsHeightChanged: {
        if (root.isVertical){
            var firstHalfExited = false;
            var secondHalfExited = false;

            if (shouldCheckHalfs){
                firstHalfExited = ( (_startViewport.visibleLength + _mainViewport.visibleLength/2) >= root.maxLength/2 );
                secondHalfExited = ( (_endViewport.visibleLength + _mainViewport.visibleLength/2) >= root.maxLength/2 );
            }

            if (latteView && ((contentsHeight >= root.maxLength) || firstHalfExited || secondHalfExited)) {
                autosize.updateIconSize();
            }

            if (!animationSent) {
                animationSent = true;
                animations.needLength.removeEvent(layoutsContainer);
            }

            contentsLengthChanged();

            delayUpdateMaskArea.start();
        }
    }

    onXChanged: root.updateEffectsArea();
    onYChanged: root.updateEffectsArea();

    function normalizedItemsAlignment(alignment) {
        if (alignment === LatteCore.types.Center) {
            return alignment;
        }

        if (root.isVertical) {
            return alignment === LatteCore.types.Top || alignment === LatteCore.types.Bottom ? alignment : LatteCore.types.Center;
        }

        return alignment === LatteCore.types.Left || alignment === LatteCore.types.Right ? alignment : LatteCore.types.Center;
    }

    function activateWheelTask(next) {
        environmentActions.activateWheelTask(next);
    }

    function reservedItemAt(viewport, x, y, sourceItem) {
        for (const child of viewport.layout.children) {
            if (!child || child.isHidden) {
                continue;
            }
            const childPoint = child.mapFromItem(sourceItem, x, y);
            const contains = childPoint.x >= 0 && childPoint.x <= child.width
                    && childPoint.y >= 0 && childPoint.y <= child.height;
            if (contains && (child.isSystray || child.indexerIsSupported)) {
                return true;
            }
        }
        return false;
    }

    function scrollWidgetViewport(x, y, deltaX, deltaY, sourceItem) {
        const viewports = [_startViewport, _mainViewport, _endViewport];
        for (const viewport of viewports) {
            const point = viewport.mapFromItem(sourceItem, x, y);
            if (point.x < 0 || point.x > viewport.width || point.y < 0 || point.y > viewport.height) {
                continue;
            }
            if (reservedItemAt(viewport, x, y, sourceItem)) {
                return false;
            }
            return viewport.scrollByWheel(deltaX, deltaY);
        }
        return false;
    }

    function clearAutoScroll() {
        autoScrollDirection = 0;
        autoScrollViewport = null;
    }

    function updateAutoScroll(position) {
        if (!root.autoScrollAppletsEnabled || !root.myView.isShownFully || root.editMode) {
            clearAutoScroll();
            return;
        }

        autoScrollPosition = position;
        const viewports = [_startViewport, _mainViewport, _endViewport];
        for (const viewport of viewports) {
            const point = viewport.mapFromItem(root, position.x, position.y);
            if (point.x < 0 || point.x > viewport.width || point.y < 0 || point.y > viewport.height
                    || reservedItemAt(viewport, position.x, position.y, root)) {
                continue;
            }
            const direction = viewport.directionAtPoint(point);
            if (direction !== 0) {
                autoScrollViewport = viewport;
                autoScrollDirection = direction;
                return;
            }
        }
        clearAutoScroll();
    }

    Connections {
        target: latteView
        function onPointerMoved(position) { updateAutoScroll(position); }
    }

    Connections {
        target: latteView && latteView.visibility ? latteView.visibility : null
        function onContainsMouseChanged() {
            if (!latteView.visibility.containsMouse) {
                clearAutoScroll();
            }
        }
    }

    Connections {
        target: root
        function onAutoScrollAppletsEnabledChanged() { clearAutoScroll(); }
        function onEditModeChanged() { clearAutoScroll(); }
    }

    Timer {
        interval: 180
        repeat: true
        running: layoutsContainer.autoScrollDirection !== 0
        onTriggered: {
            const viewport = layoutsContainer.autoScrollViewport;
            if (!viewport) {
                layoutsContainer.autoScrollDirection = 0;
                return;
            }
            const position = layoutsContainer.autoScrollPosition;
            const point = viewport.mapFromItem(root, position.x, position.y);
            viewport.autoScrollAtPoint(point);
            layoutsContainer.updateAutoScroll(position);
        }
    }

    Component.onDestruction: clearAutoScroll()

    EnvironmentActions {
        id: environmentActions
        active: root.scrollAction !== LatteContainment.types.ScrollNone || root.dragActiveWindowEnabled || root.closeActiveWindowEnabled
        alignment: mainLayout.alignment
    }

    LatteApp.ContextMenuLayer {
        id: contextMenuLayer
        anchors.fill: parent
        view: latteView
        closeActiveWindowEnabled: root.closeActiveWindowEnabled
    }

    AppletsViewport {
        id: _startViewport
        containmentRoot: layoutsContainer.root
        z:20 //render above mainLayout to keep launcher icons clickable during zoom
        maximumLength: appletWidgetViewportLengths[0]
        offset: lengthTailPadding
        alignment: {
            switch(plasmoid.location) {
            case PlasmaCore.Types.BottomEdge: return LatteCore.types.BottomEdgeLeftAlign;
            case PlasmaCore.Types.TopEdge: return LatteCore.types.TopEdgeLeftAlign;
            case PlasmaCore.Types.LeftEdge: return LatteCore.types.LeftEdgeTopAlign;
            case PlasmaCore.Types.RightEdge: return LatteCore.types.RightEdgeTopAlign;
            }

            return LatteCore.types.BottomEdgeLeftAlign;
        }
        layout.beginIndex: 0
    }


    AppletsViewport {
        id: _mainViewport
        containmentRoot: layoutsContainer.root
        z:10 //be on top of start and end layouts
        maximumLength: appletWidgetViewportLengths[1]
        positionAnimationsEnabled: !visibilityManager.inRelocationAnimation && !root.inStartup
        offset: {
            if (!layout.centered) {
                //! it is used for Top/Bottom/Left/Right alignments when they show both background length shadows
                return background.offset + lengthTailPadding;
            }

            if (root.panelJustifyGroupsEnabled) {
                // Clamp the center to the space between the anchored groups.
                // Grid length includes the spacers that the anchors position.
                const available = root.isHorizontal ? layoutsContainer.width : layoutsContainer.height;
                const halfFree = (available - (root.isHorizontal ? width : height)) / 2;
                const minimumOffset = startLayout.length + layoutsContainer.lengthTailPadding - halfFree;
                const maximumOffset = halfFree - endLayout.length - layoutsContainer.lengthHeadPadding;
                return Math.max(minimumOffset, Math.min(0, maximumOffset));
            }

            if (root.myView.alignment === LatteCore.types.Justify && !root.singleRowLayoutEnabled) {
                return layout.inJustifyCenterOffset;
            }

            return background.offset - layout.parabolicOffsetting;
        }

        layout.ignoredLength: _startParabolicSpacer.length + _endParabolicSpacer.length
        layout.startParabolicSpacer: _startParabolicSpacer
        layout.endParabolicSpacer: _endParabolicSpacer
        layout.effectiveItemsAlignment: layoutsContainer.effectiveItemsAlignment
        layout.centered: root.panelJustifyGroupsEnabled || layout.effectiveItemsAlignment === LatteCore.types.Center
        layout.reversed: Qt.application.layoutDirection === Qt.RightToLeft
        layout.parabolicOffsetting: (_startParabolicSpacer.length - _endParabolicSpacer.length) / 2
        layout.beginIndex: 100

        alignment: {
            if (plasmoid.location === PlasmaCore.Types.LeftEdge) {
                if (layout.centered) return LatteCore.types.LeftEdgeCenterAlign;
                if (layout.effectiveItemsAlignment === LatteCore.types.Top) return LatteCore.types.LeftEdgeTopAlign;
                if (layout.effectiveItemsAlignment === LatteCore.types.Bottom) return LatteCore.types.LeftEdgeBottomAlign;
            }

            if (plasmoid.location === PlasmaCore.Types.RightEdge) {
                if (layout.centered) return LatteCore.types.RightEdgeCenterAlign;
                if (layout.effectiveItemsAlignment === LatteCore.types.Top) return LatteCore.types.RightEdgeTopAlign;
                if (layout.effectiveItemsAlignment === LatteCore.types.Bottom) return LatteCore.types.RightEdgeBottomAlign;
            }

            if (plasmoid.location === PlasmaCore.Types.BottomEdge) {
                if (layout.centered) return LatteCore.types.BottomEdgeCenterAlign;

                if ((layout.effectiveItemsAlignment === LatteCore.types.Left && !layout.reversed)
                        || (layout.effectiveItemsAlignment === LatteCore.types.Right && layout.reversed)) {
                    return LatteCore.types.BottomEdgeLeftAlign;
                }

                if ((layout.effectiveItemsAlignment === LatteCore.types.Right && !layout.reversed)
                        || (layout.effectiveItemsAlignment === LatteCore.types.Left && layout.reversed)) {
                    return LatteCore.types.BottomEdgeRightAlign;
                }
            }

            if (plasmoid.location === PlasmaCore.Types.TopEdge) {
                if (layout.centered) return LatteCore.types.TopEdgeCenterAlign;

                if ((layout.effectiveItemsAlignment === LatteCore.types.Left && !layout.reversed)
                        || (layout.effectiveItemsAlignment === LatteCore.types.Right && layout.reversed)) {
                    return LatteCore.types.TopEdgeLeftAlign;
                }

                if ((layout.effectiveItemsAlignment === LatteCore.types.Right && !layout.reversed)
                        || (layout.effectiveItemsAlignment === LatteCore.types.Left && layout.reversed)) {
                    return LatteCore.types.TopEdgeRightAlign;
                }
            }

            return LatteCore.types.BottomEdgeCenterAlign;
        }

        ParabolicEdgeSpacer {
            id: _startParabolicSpacer
            parent: _mainViewport.layout
            index: mainLayout.beginIndex - 1
        }

        ParabolicEdgeSpacer {
            id: _endParabolicSpacer
            parent: _mainViewport.layout
            index: mainLayout.beginIndex + mainLayout.children.length - 2
        }

        Binding{
            target: mainLayout
            property:"inJustifyCenterOffset"
            when: !layouter.appletsInParentChange && layouter.inNormalFillCalculationsState
            value: {
                if (root.myView.alignment !== LatteCore.types.Justify) {
                    return 0;
                }

                if (root.singleRowLayoutEnabled) {
                    return 0;
                }

                var layoutMaxLength = root.maxLength / 2;
                var sideLayoutMaxLength = layoutMaxLength - mainLayout.length/2;
                var sideslength = startLayout.length + endLayout.length;

                if (sideslength > root.maxLength) {
                    return 0;
                }

                if (startLayout.length > sideLayoutMaxLength) {
                    return (startLayout.length - sideLayoutMaxLength);
                } else if (endLayout.length > sideLayoutMaxLength) {
                    return -(endLayout.length - sideLayoutMaxLength);
                }

                return 0;
            }
        }
    }

    AppletsViewport {
        id: _endViewport
        containmentRoot: layoutsContainer.root
        z:20 //render above mainLayout to keep tray icons clickable during zoom
        maximumLength: appletWidgetViewportLengths[2]
        offset: lengthHeadPadding
        alignment: {
            switch(plasmoid.location) {
            case PlasmaCore.Types.BottomEdge: return LatteCore.types.BottomEdgeRightAlign;
            case PlasmaCore.Types.TopEdge: return LatteCore.types.TopEdgeRightAlign;
            case PlasmaCore.Types.LeftEdge: return LatteCore.types.LeftEdgeBottomAlign;
            case PlasmaCore.Types.RightEdge: return LatteCore.types.RightEdgeBottomAlign;
            }

            return LatteCore.types.BottomEdgeLeftAlign;
        }
        layout.beginIndex: 200
    }

    Connections {
        target: metrics
        function onIconSizeAnimationEnded() { delayUpdateMaskArea.start(); }
    }

    //! Debug Elements
    Loader{
        anchors.top: startViewport.top
        anchors.horizontalCenter: startViewport.horizontalCenter
        active: debug.layouterEnabled

        readonly property Item debugLayout: layouter.startLayout

        sourceComponent: Debugger.Tag{
            background.color: "white"
            label.text: tagText
            label.color: "black"
            label.font.pointSize: 13
            readonly property int layoutLength: root.isHorizontal ? debugLayout.grid.width : debugLayout.grid.height

            readonly property string tagText: {
                return "normal:" + debugLayout.shownApplets + " / fill:" + debugLayout.fillApplets + " / reg_len:" + debugLayout.sizeWithNoFillApplets + " / tot_len:"+layoutLength;
            }
        }
    }

    Loader{
        anchors.top: endViewport.top
        anchors.horizontalCenter: endViewport.horizontalCenter
        active: debug.layouterEnabled

        readonly property Item debugLayout: layouter.endLayout

        sourceComponent: Debugger.Tag{
            background.color: "white"
            label.text: tagText
            label.color: "black"
            label.font.pointSize: 13
            readonly property int layoutLength: root.isHorizontal ? debugLayout.grid.width : debugLayout.grid.height

            readonly property string tagText: {
                return "normal:" + debugLayout.shownApplets + " / fill:" + debugLayout.fillApplets + " / reg_len:" + debugLayout.sizeWithNoFillApplets + " / tot_len:"+layoutLength;
            }
        }
    }

    Loader{
        anchors.top: mainViewport.top
        anchors.horizontalCenter: mainViewport.horizontalCenter
        active: debug.layouterEnabled
        z:70

        readonly property Item debugLayout: layouter.mainLayout

        sourceComponent: Debugger.Tag{
            background.color: "white"
            label.text: tagText
            label.color: "black"
            label.font.pointSize: 13
            readonly property int layoutLength: root.isHorizontal ? debugLayout.grid.width : debugLayout.grid.height

            readonly property string tagText: {
                return "normal:" + debugLayout.shownApplets + " / fill:" + debugLayout.fillApplets + " / reg_len:" + debugLayout.sizeWithNoFillApplets + " / tot_len:"+layoutLength;
            }
        }
    }

    Loader{
        anchors.top: mainViewport.top
        anchors.left: parent.left
        active: debug.layouterEnabled

        readonly property Item debugLayout: layoutsContainer

        sourceComponent: Debugger.Tag{
            background.color: "blue"
            label.text: tagText
            label.color: "yellow"
            label.font.pointSize: 13
            label.font.bold: true
            readonly property int layoutLength: root.isHorizontal ? debugLayout.width : debugLayout.height

            readonly property int layoutsLength: {
                if (root.isVertical) {
                    return layouter.startLayout.grid.height + layouter.mainLayout.grid.height + layouter.endLayout.grid.height;
                }

                return layouter.startLayout.grid.width + layouter.mainLayout.grid.width + layouter.endLayout.grid.width;
            }

            readonly property string tagText: {
                return "MAX:" + root.maxLength + " / MIN: " + root.minLength + " TOT:"+layoutLength + " / LAYS:"+ layoutsLength;
            }
        }
    }

    //! This timer is needed in order to update mask area after ContentsWidth/Height and iconSize changes
    Timer{
        id:delayUpdateMaskArea
        repeat:false;
        interval:300;

        onTriggered: {
            if (layoutsContainer.animationSent) {
                animations.needLength.removeEvent(layoutsContainer);
                layoutsContainer.animationSent = false;
            }

            visibilityManager.updateMaskArea();

            if (debug.timersEnabled) {
                console.log("LayoutsContainer timer: delayUpdateMaskArea called...");
            }
        }
    }
}
