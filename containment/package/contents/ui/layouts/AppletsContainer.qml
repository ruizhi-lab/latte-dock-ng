/*
    SPDX-FileCopyrightText: 2019 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

import org.kde.latte.core as LatteCore

Grid {
    id: appletsContainer
    required property var containmentRoot
    readonly property var root: containmentRoot

    // Keep the layout single-row/single-column while giving Grid enough capacity
    // during transient edge/form-factor changes before children are fully settled.
    columns: 99999
    columnSpacing: 0
    flow: root.isHorizontal ? Grid.LeftToRight : Grid.TopToBottom
    rows: 99999
    rowSpacing: 0
    horizontalItemAlignment: alignment === LatteCore.types.RightEdgeCenterAlign
                             || alignment === LatteCore.types.RightEdgeTopAlign
                             || alignment === LatteCore.types.RightEdgeBottomAlign
                             ? Grid.AlignRight
                             : (alignment === LatteCore.types.LeftEdgeCenterAlign
                                || alignment === LatteCore.types.LeftEdgeTopAlign
                                || alignment === LatteCore.types.LeftEdgeBottomAlign
                                ? Grid.AlignLeft : Grid.AlignHCenter)
    verticalItemAlignment: alignment === LatteCore.types.TopEdgeCenterAlign
                           || alignment === LatteCore.types.TopEdgeLeftAlign
                           || alignment === LatteCore.types.TopEdgeRightAlign
                           ? Grid.AlignTop
                           : (alignment === LatteCore.types.LeftEdgeCenterAlign
                              || alignment === LatteCore.types.LeftEdgeTopAlign
                              || alignment === LatteCore.types.LeftEdgeBottomAlign
                              || alignment === LatteCore.types.RightEdgeCenterAlign
                              || alignment === LatteCore.types.RightEdgeTopAlign
                              || alignment === LatteCore.types.RightEdgeBottomAlign
                              ? Grid.AlignVCenter : Grid.AlignBottom)

    opacity: 1

    readonly property real contentLength: root.isHorizontal ? width - ignoredLength : height - ignoredLength
    readonly property real fixedContentLength: {
        let space = 0;
        for (const child of children) {
            if (child && (child.isPlaceHolder || (!child.isAutoFillApplet && !child.isHidden && !child.isParabolicEdgeSpacer))) {
                space += child.isInternalViewSplitter ? root.maxJustifySplitterSize
                                                      : (root.isHorizontal ? child.width : child.height);
            }
        }
        return space;
    }
    readonly property real preferredTasksLength: {
        let space = 0;
        for (const child of children) {
            if (child && child.isAutoFillApplet && !child.isHidden && child.indexerIsSupported
                    && child.applet && child.applet.hasOwnProperty("scrollingEnabled") && child.applet.scrollingEnabled) {
                const preferred = child.appletPreferredLength >= 0 ? child.appletPreferredLength
                                                                   : (root.isHorizontal ? child.width : child.height);
                space += Math.max(0, preferred);
            }
        }
        return space;
    }
    readonly property real length: visibleLength >= 0 ? Math.max(0, visibleLength - ignoredLength) : contentLength
    property real visibleLength: -1
    property real fixedViewportLength: -1
    property real ignoredLength: 0

    property int alignment: LatteCore.types.BottomEdgeCenterAlign
    property int beginIndex: 0
    property int offset: 0

    property ParabolicEdgeSpacer startParabolicSpacer: null
    property ParabolicEdgeSpacer endParabolicSpacer: null
    property int effectiveItemsAlignment: LatteCore.types.Center
    property bool centered: false
    property bool reversed: false
    property real parabolicOffsetting: 0
    property int inJustifyCenterOffset: 0
}
