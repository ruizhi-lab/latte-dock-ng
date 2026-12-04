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

    readonly property alias startLayout : _startLayout
    readonly property alias mainLayout: _mainLayout
    readonly property alias endLayout: _endLayout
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
    property bool shouldCheckHalfs: (plasmoid.configuration.alignment === LatteCore.types.Justify) && (_mainLayout.children>1)
    readonly property int effectiveItemsAlignment: root.myView.alignment === LatteCore.types.Justify
                                                  ? normalizedItemsAlignment(root.myView.itemsAlignment)
                                                  : root.myView.alignment

    property int contentsWidth: root.isHorizontal ? _startLayout.width + _mainLayout.width + _endLayout.width :
                                                    Math.max(_startLayout.width, _mainLayout.width ,_endLayout.width)
    property int contentsHeight: root.isVertical ? _startLayout.height + _mainLayout.height + _endLayout.height :
                                                   Math.max(_startLayout.height, _mainLayout.height, _endLayout.height)
    readonly property int modernContentsWidth: root.isHorizontal ? _startLayout.implicitWidth + _mainLayout.implicitWidth + _endLayout.implicitWidth :
                                                                   Math.max(_startLayout.implicitWidth, _mainLayout.implicitWidth, _endLayout.implicitWidth)
    readonly property int modernContentsHeight: root.isVertical ? _startLayout.implicitHeight + _mainLayout.implicitHeight + _endLayout.implicitHeight :
                                                                  Math.max(_startLayout.implicitHeight, _mainLayout.implicitHeight, _endLayout.implicitHeight)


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
                firstHalfExited = ( (_startLayout.width + _mainLayout.width/2) >= root.maxLength/2 );
                secondHalfExited = ( (_endLayout.width + _mainLayout.width/2) >= root.maxLength/2 );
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
                firstHalfExited = ( (_startLayout.height + _mainLayout.height/2) >= root.maxLength/2 );
                secondHalfExited = ( (_endLayout.height + _mainLayout.height/2) >= root.maxLength/2 );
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

    EnvironmentActions {
        id: environmentActions
        active: root.scrollAction !== LatteContainment.types.ScrollNone || root.dragActiveWindowEnabled || root.closeActiveWindowEnabled
        alignment: _mainLayout.alignment
    }

    LatteApp.ContextMenuLayer {
        id: contextMenuLayer
        anchors.fill: parent
        view: latteView
        closeActiveWindowEnabled: root.closeActiveWindowEnabled
    }

    AppletsContainer {
        id: _startLayout
        z:20 //render above mainLayout to keep launcher icons clickable during zoom
        beginIndex: 0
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
    }


    AppletsContainer {
        id: _mainLayout
        z:10 //be on top of start and end layouts
        beginIndex: 100
        offset: {
            if (!centered) {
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
                return inJustifyCenterOffset;
            }

            return background.offset - parabolicOffsetting;
        }

        ignoredLength: startParabolicSpacer.length + endParabolicSpacer.length

        readonly property alias startParabolicSpacer: _startParabolicSpacer
        readonly property alias endParabolicSpacer: _endParabolicSpacer

        readonly property int effectiveItemsAlignment: layoutsContainer.effectiveItemsAlignment
        readonly property bool centered: root.panelJustifyGroupsEnabled || effectiveItemsAlignment === LatteCore.types.Center
        readonly property bool reversed: Qt.application.layoutDirection === Qt.RightToLeft
        readonly property real parabolicOffsetting: (startParabolicSpacer.length - endParabolicSpacer.length) / 2
        property int inJustifyCenterOffset: 0

        alignment: {
            if (plasmoid.location === PlasmaCore.Types.LeftEdge) {
                if (centered) return LatteCore.types.LeftEdgeCenterAlign;
                if (effectiveItemsAlignment === LatteCore.types.Top) return LatteCore.types.LeftEdgeTopAlign;
                if (effectiveItemsAlignment === LatteCore.types.Bottom) return LatteCore.types.LeftEdgeBottomAlign;
            }

            if (plasmoid.location === PlasmaCore.Types.RightEdge) {
                if (centered) return LatteCore.types.RightEdgeCenterAlign;
                if (effectiveItemsAlignment === LatteCore.types.Top) return LatteCore.types.RightEdgeTopAlign;
                if (effectiveItemsAlignment === LatteCore.types.Bottom) return LatteCore.types.RightEdgeBottomAlign;
            }

            if (plasmoid.location === PlasmaCore.Types.BottomEdge) {
                if (centered) return LatteCore.types.BottomEdgeCenterAlign;

                if ((effectiveItemsAlignment === LatteCore.types.Left && !reversed)
                        || (effectiveItemsAlignment === LatteCore.types.Right && reversed)) {
                    return LatteCore.types.BottomEdgeLeftAlign;
                }

                if ((effectiveItemsAlignment === LatteCore.types.Right && !reversed)
                        || (effectiveItemsAlignment === LatteCore.types.Left && reversed)) {
                    return LatteCore.types.BottomEdgeRightAlign;
                }
            }

            if (plasmoid.location === PlasmaCore.Types.TopEdge) {
                if (centered) return LatteCore.types.TopEdgeCenterAlign;

                if ((effectiveItemsAlignment === LatteCore.types.Left && !reversed)
                        || (effectiveItemsAlignment === LatteCore.types.Right && reversed)) {
                    return LatteCore.types.TopEdgeLeftAlign;
                }

                if ((effectiveItemsAlignment === LatteCore.types.Right && !reversed)
                        || (effectiveItemsAlignment === LatteCore.types.Left && reversed)) {
                    return LatteCore.types.TopEdgeRightAlign;
                }
            }

            return LatteCore.types.BottomEdgeCenterAlign;
        }

        transitions: Transition {
            enabled: !visibilityManager.inRelocationAnimation && !root.inStartup
            AnchorAnimation {
                duration: 0.8 * animations.duration.proposed
                easing.type: Easing.OutCubic
            }
        }

        ParabolicEdgeSpacer {
            id: _startParabolicSpacer
            index: mainLayout.beginIndex - 1
        }

        ParabolicEdgeSpacer {
            id: _endParabolicSpacer
            index: mainLayout.beginIndex + mainLayout.children.length - 2
        }

        Binding{
            target: _mainLayout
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

    AppletsContainer {
        id: _endLayout
        z:20 //render above mainLayout to keep tray icons clickable during zoom
        beginIndex: 200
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
    }

    Connections {
        target: metrics
        function onIconSizeAnimationEnded() { delayUpdateMaskArea.start(); }
    }

    //! Debug Elements
    Loader{
        anchors.top: startLayout.top
        anchors.horizontalCenter: startLayout.horizontalCenter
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
        anchors.top: endLayout.top
        anchors.horizontalCenter: endLayout.horizontalCenter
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
        anchors.top: mainLayout.top
        anchors.horizontalCenter: mainLayout.horizontalCenter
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
        anchors.top: mainLayout.top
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
