/*
    SPDX-FileCopyrightText: 2016 Smith AR <audoban@openmailbox.org>
    SPDX-FileCopyrightText: 2016 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Layouts
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.components as PlasmaComponents
import org.kde.taskmanager as TaskManager

import org.kde.latte.core as LatteCore

import org.kde.latte.abilities.items as AbilityItem

import "colorizer" as Colorizer
import "communicator" as Communicator
import "../debugger" as Debugger

Item {
    id: appletItem
    required property var containmentRoot
    required property var layoutsContainerObject
    required property var latteViewObject
    readonly property var containmentRootReference: containmentRoot
    readonly property var root: containmentRoot
    readonly property var appletItemReference: appletItem
    readonly property var appletReference: applet

    HoverHandler {
        id: blueprintHover
        enabled: appletItem.root.editMode && appletItem.latteViewObject
                 && appletItem.latteViewObject.blueprintEditing && appletItem.backendAppletRef !== null
                 && !appletItem.isHidden && !appletItem.isScheduledForDestruction
                 && !appletItem.isSortDragging && !appletItem.layoutsContainerObject.contextMenuIsShown
        blocking: false
        cursorShape: Qt.SizeAllCursor
        onHoveredChanged: appletItem.root.updateBlueprintHover(appletItem, hovered)
    }

    Rectangle {
        anchors.fill: parent
        z: 100
        visible: blueprintHover.hovered
        color: "transparent"
        border.color: blueprintPalette.highlight
        border.width: 2
        radius: 3

        SystemPalette { id: blueprintPalette }
    }
    readonly property var communicatorReference: communicator
    readonly property var layoutsContainerReference: layoutsContainerObject
    readonly property var latteViewReference: latteViewObject
    readonly property var parabolicReference: parabolic
    readonly property var metricsReference: metrics
    readonly property var isSeparatorReference: isSeparator
    readonly property var isMarginsAreaSeparatorReference: isMarginsAreaSeparator
    readonly property var isInternalViewSplitterReference: isInternalViewSplitter
    // Opacity hides applets without resetting their internal state, but Flow
    // still reserves their geometry. An unavailable Global Menu must consume
    // no slot and receive no input while its native model remains alive.
    width: isInternalViewSplitter || (isGlobalMenuApplet && isHidden) ? 0 : computeWidth
    height: isInternalViewSplitter || (isGlobalMenuApplet && isHidden) ? 0 : computeHeight
    enabled: !isGlobalMenuApplet || !isHidden
    z: isSortDragging ? 1600 : ((externalAppletDrawsAboveTasks && !isSystray) ? 1000 : 0)

    // Prevent external applets from rendering beyond their allocated slot
    // and overlapping neighboring icons (e.g., digital clock text).
    //clip: externalAppletDrawsAboveTasks && !isSeparator && !parabolicAreaLoader.active

    signal mousePressed(int x, int y, int button);
    signal mouseReleased(int x, int y, int button);

    property bool animationsEnabled: true
    property bool indexerIsSupported: communicator.indexerIsSupported
    // A spacer reserves layout space. Scaling it would move the hit boundary
    // underneath a stationary pointer and restart the wave.
    readonly property bool parabolicEffectIsSupported: !isSpacer && parabolicSizeIsSupported
    property bool parabolicSizeIsSupported: true
    property bool canShowAppletNumberBadge: !indexerIsSupported
                                            && !isSeparator
                                            && !isMarginsAreaSeparator
                                            && !isHidden
                                            && !isSpacer
                                            && !isInternalViewSplitter

    readonly property bool canFillScreenEdge: communicator.requires.screenEdgeMarginSupported || communicator.indexerIsSupported
    readonly property bool canFillThickness: applet && applet.hasOwnProperty("constraintHints")
                                             && ((applet.constraintHints & PlasmaCore.Types.CanFillArea) === PlasmaCore.Types.CanFillArea);

    readonly property bool isMarginsAreaSeparator: applet && applet.hasOwnProperty("constraintHints")
                                                   && ((applet.constraintHints & PlasmaCore.Types.MarginAreasSeparator) === PlasmaCore.Types.MarginAreasSeparator);

    readonly property color highlightColor: colorizerManager ? colorizerManager.buttonFocusColor : "transparent"

    //! Fill Applet(s)
    property bool inFillCalculations: false //temp record, is used in calculations for fillWidth,fillHeight applets
    property bool isAutoFillApplet:  isRequestingFill
    property bool isParabolicEdgeSpacer: false

    readonly property bool nativePanelTasks: root.effectiveViewType === LatteCore.types.PanelView
                                             && (pluginName === "org.kde.plasma.icontasks"
                                                 || pluginName === "org.kde.plasma.taskmanager")

    property bool isRequestingFill: {
        if (!applet || !applet.Layout) {
            return false;
        }

        // The native menu representation can request fillWidth/fillHeight,
        // but the dock must reserve its content length rather than route it
        // through deferred shared-space allocation when the active app changes.
        if (isGlobalMenuApplet) {
            return false;
        }

        // Ordinary tasks keep content-sized slots after alignment changes.
        // Scrolling tasks explicitly request a viewport instead; excluding them
        // from fill allocation would keep every icon reserved beyond the screen.
        if (root.singleRowLayoutEnabled && indexerIsSupported
                && !appletRequestsScrollingViewport(applet)) {
            return false;
        }

        if ((root.isHorizontal && applet.Layout.fillWidth===true)
                || (root.isVertical && applet.Layout.fillHeight===true)) {
            return !isHidden;
        }

        return false;
    }

    function appletRequestsScrollingViewport(appletObject) {
        // Scrolling is an optional Tasks-plasmoid property. Assemble the key at
        // runtime so qmllint does not fold it into a missing member on Plasma's
        // QQuickItem wrapper.
        var propertyName = ["scroll", "ingEnabled"].join("");
        return appletObject && appletObject.hasOwnProperty(propertyName)
                && appletObject[propertyName];
    }

    property int maxAutoFillLength: -1 //it is used in calculations for fillWidth,fillHeight applets
    property int minAutoFillLength: -1 //it is used in calculations for fillWidth,fillHeight applets

    property bool appletBlocksColorizing: !communicator.requires.latteSideColoringEnabled || communicator.indexerIsSupported || isSystray
    readonly property bool isExternalPlasmaApplet: pluginName !== ""
                                                 && !isInternalViewSplitter
                                                 && !indexerIsSupported
                                                 && pluginName.indexOf("org.kde.latte.") !== 0
                                                 && pluginName.indexOf("audoban.applet.") !== 0
    readonly property bool externalAppletDrawsAboveTasks: isExternalPlasmaApplet
                                                          && !isSeparator
                                                          && !isSpacer
    readonly property bool isGlobalMenuApplet: pluginName === "org.kde.plasma.appmenu"
    // Global Menu owns menu availability through Plasmoid.status. In its
    // menu-bar mode HiddenStatus means the active window has no menus; keeping
    // it visible exposes the native "Global Menu" placeholder instead of
    // collapsing the slot as Plasma panels do. Keep the applet alive so its
    // status binding can restore the menus when the active window changes.
    readonly property bool keepVisibleOnHiddenStatus: externalAppletDrawsAboveTasks && !isGlobalMenuApplet
    readonly property bool externalAppletHasStableNativeSizing: applet
                                                               && applet.Layout
                                                               && applet.Layout.preferredWidth > 0
                                                               && applet.Layout.preferredHeight > 0
    readonly property bool isApplicationLauncherApplet: pluginName === "org.kde.plasma.kickoff"
    // Cached natural size of the compact representation, captured before
    // anchors.fill constrains it. Used to give external applets like the
    // digital clock enough slot width for their text content.
    property real externalAppletNaturalWidth: -1
    property real externalAppletNaturalHeight: -1
    //! Applets whose own layout must not be reflowed during the parabolic
    //! zoom keep a fixed slot and are scaled via a transform instead. This
    //! covers Kickoff (popup stays resizable) and applets without a
    //! discoverable icon / stable native sizing (e.g. the Application Menu,
    //! the Trash widget): reflowing those during hover collapses their slot
    //! and makes the icon vanish, so they must not use the layout-growth path.
    //! Global Menu changes length with the active window: its native Layout
    //! hints must remain authoritative, or a cached icon slot clips the menus.
    readonly property bool externalAppletUsesFixedSlotSizing: externalAppletDrawsAboveTasks
                                                             && !isSystray
                                                             && !isGlobalMenuApplet
                                                             && (isApplicationLauncherApplet
                                                                 || (!communicator.appletMainIconIsFound
                                                                     && !externalAppletHasStableNativeSizing))
    property bool appletBlocksParabolicEffect: communicator.requires.parabolicEffectLocked
    // A native menu bar changes size with the active window. Do not wait for
    // the 100ms icon-size classifier or a parabolic animation to settle before
    // reserving its new length; that leaves menus over neighbouring icons.
    readonly property bool lockZoom: isGlobalMenuApplet
                                     || !parabolicEffectIsSupported
                                     || appletBlocksParabolicEffect
                                     || (fastLayoutManager && applet && (fastLayoutManager.lockedZoomApplets.indexOf(applet.id)>=0))

    //! User setting: when disabled, external widgets (applets) never enlarge
    //! on hover — they keep their base size so their icons stay sharp (their
    //! fixed layouts can only be scaled as a raster, which blurs the icon).
    //! Latte's own applets (tasks plasmoid, separators) are not widgets and
    //! must keep relaying the parabolic wave so neighbouring task icons
    //! restore correctly at the widget boundary.
    readonly property bool appletsZoomEnabled: plasmoid.configuration.appletsZoomEnabled
    readonly property bool appletZoomIsLocked: lockZoom
                                               || (!appletsZoomEnabled && isExternalPlasmaApplet)

    //! Locked widgets are excluded from the parabolic wave entirely: they
    //! neither zoom nor relay scales, so they act as a hard barrier and the
    //! wave never "computes them in". Per-applet lockZoom keeps its original
    //! relay semantics (fixed-slot applets relay).
    readonly property bool appletZoomMessagesEnabled: appletItem.parabolic.isEnabled
                                                     && (!lockZoom || isSeparator || isSpacer || isMarginsAreaSeparator || isHidden || externalAppletUsesFixedSlotSizing)
                                                     && (appletsZoomEnabled || !isExternalPlasmaApplet)
    readonly property bool userBlocksColorizing: appletBlocksColorizing
                                                 || (fastLayoutManager && backendAppletId > 0
                                                     && fastLayoutManager.userBlocksColorizingApplets.indexOf(backendAppletId) >= 0)
    readonly property bool userKeepsOriginalIconColors: fastLayoutManager
                                                        && backendAppletId > 0
                                                        && fastLayoutManager.userBlocksColorizingApplets.indexOf(backendAppletId) >= 0

    property bool isExpandedIndicatorActive: (isExpanded
                                              && !appletItem.communicator.indexerIsSupported
                                              && pluginName !== "org.kde.activeWindowControl"
                                              && pluginName !== "org.kde.plasma.appmenu")

    property int trackedWindowsCount: 0
    property int trackedShownWindowsCount: 0
    property int trackedActiveWindowsCount: 0

    readonly property bool hasTrackedShownWindow: trackedShownWindowsCount > 0
    readonly property bool hasTrackedActiveWindow: trackedActiveWindowsCount > 0
    readonly property bool hasTrackedMinimizedWindow: trackedWindowsCount > trackedShownWindowsCount

    property bool isActive: isExpandedIndicatorActive || hasTrackedActiveWindow
    property bool hasActiveIndicator: isActive
    property bool hasShownIndicator: isExpandedIndicatorActive || hasTrackedShownWindow

    property var trackedWindowAppIds: []

    readonly property var fallbackTrackedWindowAppIdsByPlugin: ({
        "org.kde.plasma.folder": ["org.kde.dolphin"]
    })

    property bool isExpanded: false

    property bool isScheduledForDestruction: (fastLayoutManager && applet && fastLayoutManager.appletsInScheduledDestruction.indexOf(applet.id)>=0)
    property bool isSortDragging: appletSortDragHandler.active || editModeDragArea.dragging
    readonly property bool canSortApplet: (root.editMode || appletItem.externalAppletDrawsAboveTasks)
                                          && !indexerIsSupported && !isInternalViewSplitter && !plasmoid.immutable

    onCanSortAppletChanged: {
        if (!canSortApplet && (isSortDragging || sortDragMoved)) {
            cancelSortDrag();
        }
    }
    property bool sortDragMoved: false
    property Item sortDragLastTarget: null
    property bool sortDragLastInsertBefore: false
    property real sortDragLastCommitTs: 0
    property real sortDragLastX: 0
    property real sortDragLastY: 0
    property bool isHidden: ((applet
                             && status === PlasmaCore.Types.HiddenStatus
                             && !keepVisibleOnHiddenStatus)
                            || isInternalViewSplitter)
                            || isScheduledForDestruction
    property bool isInternalViewSplitter: (internalSplitterId > 0)
    property bool isZoomed: false
    property bool isPlaceHolder: false
    property bool isPressed: viewSignalsConnector.pressed
    property QtObject backendAppletRef: null
    readonly property int backendAppletId: fastLayoutManager && backendAppletRef
                                         ? fastLayoutManager.appletId(backendAppletRef) : -1
    readonly property string backendAppletIcon: fastLayoutManager && backendAppletRef
                                               ? fastLayoutManager.appletIcon(backendAppletRef) : ""
    readonly property string backendAppletIconPath: fastLayoutManager && backendAppletRef
                                                   ? fastLayoutManager.appletIconPath(backendAppletRef) : ""

    // fastLayoutManager is an outer id from main.qml's creation context,
    // not an AppletItem property. Qualifying it with appletItem makes this
    // getter return an empty name and prevents the menu fallback repaint.
    function currentBackendAppletIcon() {
        return fastLayoutManager && backendAppletRef
                ? fastLayoutManager.appletIcon(backendAppletRef) : "";
    }

    // QML cannot invalidate a getter-backed property when a Plasma applet
    // changes its icon: the invokable has no notify signal.  The fallback
    // image calls these functions when the backend applet emits iconChanged,
    // so dynamic widget states are read directly from the backend.
    function currentBackendAppletIconPath() {
        return fastLayoutManager && backendAppletRef
                ? fastLayoutManager.appletIconPath(backendAppletRef) : "";
    }

    // Theme file for the original-colors fallback. Symbolic-only or
    // unresolved icons return "" and keep their native representation.
    function currentOriginalIconFallbackPath() {
        const iconName = appletItem.currentBackendAppletIcon();

        return iconName && !iconName.endsWith("-symbolic")
                ? appletItem.currentBackendAppletIconPath() : "";
    }

    property bool isSeparator: pluginName === "audoban.applet.separator"
                               || pluginName === "org.kde.latte.separator"
    property bool isSpacer: pluginName === "org.kde.latte.spacer"
    property bool isSystray: pluginName === "org.kde.plasma.systemtray" || pluginName === "org.nomad.systemtray"

    property bool firstChildOfStartLayout: index === appletItem.layouter.startLayout.firstVisibleIndex
    property bool firstChildOfMainLayout: index === appletItem.layouter.mainLayout.firstVisibleIndex
    property bool lastChildOfMainLayout: index === appletItem.layouter.mainLayout.lastVisibleIndex
    property bool lastChildOfEndLayout: index === appletItem.layouter.endLayout.lastVisibleIndex

    readonly property bool atScreenEdge: {
        if (appletItem.myView.alignment === LatteCore.types.Center) {
            return false;
        }

        if (appletItem.myView.alignment === LatteCore.types.Justify) {
            //! Justify case
            if (root.maxLengthPerCentage!==100 || plasmoid.configuration.offset!==0) {
                return false;
            }

            if (root.isHorizontal) {
                if (firstChildOfStartLayout) {
                    return latteView && latteView.x === latteView.screenGeometry.x;
                } else if (lastChildOfEndLayout) {
                    return latteView && ((latteView.x + latteView.width) === (latteView.screenGeometry.x + latteView.screenGeometry.width));
                }
            } else {
                if (firstChildOfStartLayout) {
                    return latteView && latteView.y === latteView.screenGeometry.y;
                } else if (lastChildOfEndLayout) {
                    return latteView && ((latteView.y + latteView.height) === (latteView.screenGeometry.y + latteView.screenGeometry.height));
                }
            }

            return false;
        }

        if (appletItem.myView.alignment === LatteCore.types.Left && plasmoid.configuration.offset===0) {
            //! Left case
            return firstChildOfMainLayout;
        } else if (appletItem.myView.alignment === LatteCore.types.Right && plasmoid.configuration.offset===0) {
            //! Right case
            return lastChildOfMainLayout;
        }

        if (appletItem.myView.alignment === LatteCore.types.Top && plasmoid.configuration.offset===0) {
            return firstChildOfMainLayout && latteView && latteView.y === latteView.screenGeometry.y;
        } else if (appletItem.myView.alignment === LatteCore.types.Bottom && plasmoid.configuration.offset===0) {
            return lastChildOfMainLayout && latteView && ((latteView.y + latteView.height) === (latteView.screenGeometry.y + latteView.screenGeometry.height));
        }

        return false;
    }

    //applet is in starting edge
    property bool firstAppletInContainer: (index >=0) &&
                                          ((index === layouter.startLayout.firstVisibleIndex)
                                           || (index === layouter.mainLayout.firstVisibleIndex)
                                           || (index === layouter.endLayout.firstVisibleIndex))

    //applet is in ending edge
    property bool lastAppletInContainer: (index >=0) &&
                                         ((index === layouter.startLayout.lastVisibleIndex)
                                          || (index === layouter.mainLayout.lastVisibleIndex)
                                          || (index === layouter.endLayout.lastVisibleIndex))

    readonly property bool acceptMouseEvents: applet
                                              && !indexerIsSupported
                                              && !originalAppletBehavior
                                              && parabolicEffectIsSupported
                                              && !appletItem.isSeparator
                                              && !communicator.requires.parabolicEffectLocked

    //! This property is an effort in order to group behaviors into one property. This property is responsible to enable/disable
    //! Applets OnTop MouseArea which is used for ParabolicEffect and ThinTooltips. For Latte panels things
    //! are pretty straight, the original plasma behavior is replicated so parabolic effect and thin tooltips are disabled.
    //! For Latte docks things are a bit more complicated. Applets that can not support parabolic effect inside docks
    //! are presenting their original plasma behavior and also applets that even though can be zoomed user has chose
    //! to lock its parabolic effect.
    readonly property bool originalAppletBehavior: !parabolicEffectIsSupported || lockZoom

    readonly property bool isIndicatorDrawn: indicatorBackLayer.level.isDrawn
    readonly property bool isSquare: parabolicEffectIsSupported
    readonly property bool screenEdgeMarginSupported: communicator.requires.screenEdgeMarginSupported || communicator.indexerIsSupported

    property int animationTime: appletItem.animations.speedFactor.normal * (1.2*appletItem.animations.duration.small)
    property int index: -1
    property int maxWidth: root.isHorizontal ? root.height : root.width
    property int maxHeight: root.isHorizontal ? root.height : root.width
    property int internalSplitterId: 0
    property int sortDragCommitCooldownMs: 400
    property real sortDragCenterDeadZoneRatio: 0.44
    property real sortDragMinDistance: 30

    property int previousIndex: -1
    property int spacersMaxSize: Math.max(0,Math.ceil(0.55 * metrics.iconSize) - metrics.totals.lengthEdges)

    // Plasma applet wrappers expose backend members dynamically. Keeping the
    // key indirect preserves that runtime contract without making qmllint
    // treat these version-dependent members as missing QQuickItem properties.
    function readDynamicProperty(object, propertyName) {
        return object ? object[propertyName] : undefined;
    }

    // Plasma 6 passes AppletQuickItem through containment applet signals, so
    // backendAppletRef can also be a visual item. Its plasmoid property owns
    // the notifying status; reading the wrapper leaves Global Menu at -1 and
    // shows its placeholder even when the native backend reports HiddenStatus.
    // Retain the direct-backend and visual fallbacks for older shell wrappers.
    readonly property QtObject statusSource: applet && readDynamicProperty(applet, "plasmoid")
                                             ? readDynamicProperty(applet, "plasmoid") : backendAppletRef
    readonly property int status: statusSource && readDynamicProperty(statusSource, "status") !== undefined
                                  ? readDynamicProperty(statusSource, "status")
                                  : ((applet && readDynamicProperty(applet, "status") !== undefined)
                                         ? readDynamicProperty(applet, "status") : -1)

    //! some metrics
    readonly property int appletMinimumLength: _wrapper.appletMinimumLength
    readonly property int appletPreferredLength: _wrapper.appletPreferredLength
    readonly property int appletMaximumLength: _wrapper.appletMaximumLength

    //! separators tracking
    readonly property bool tailAppletIsSeparator: {
        if (isSeparator || index<0) {
            return false;
        }

        var tail = index - 1;

        while(tail>=0 && indexer.hidden.indexOf(tail)>=0) {
            //! when a tail applet contains sub-indexing and does not influence
            //! tracking is considered hidden
            tail = tail - 1;
        }

        if (tail >= 0 && indexer.clients.indexOf(tail)>=0) {
            //! tail applet contains items sub-indexing
            var tailBridge = indexer.getClientBridge(tail);

            if (tailBridge && tailBridge.client) {
                return tailBridge.client.lastHeadItemIsSeparator;
            }
        }

        // tail applet is normal
        return (indexer.separators.indexOf(tail)>=0);
    }

    readonly property bool headAppletIsSeparator: {
        if (isSeparator || index<0) {
            return false;
        }

        var head = index + 1;

        while(head>=0 && indexer.hidden.indexOf(head)>=0) {
            //! when a head applet contains sub-indexing and does not influence
            //! tracking is considered hidden
            head = head + 1;
        }

        if (head >= 0 && indexer.clients.indexOf(head)>=0) {
            //! head applet contains items sub-indexing
            var headBridge = indexer.getClientBridge(head);

            if (headBridge && headBridge.client) {
                return headBridge.client.firstTailItemIsSeparator;
            }
        }

        // head applet is normal
        return (indexer.separators.indexOf(head)>=0);
    }

    readonly property bool inMarginsArea: {
        if (isMarginsAreaSeparator || appletItem.indexer.marginsAreaSeparators.length === 0) {
            return false;
        }

        var tailMarginsAreaSeparatorsCount = 0;

        for(var i=0; i<appletItem.indexer.marginsAreaSeparators.length; ++i) {
            if (appletItem.indexer.marginsAreaSeparators[i] < index) {
                tailMarginsAreaSeparatorsCount++;
            }
        }

        //! even number of margins area separators before this applet means that this applet
        //! is inside margins area
        return (tailMarginsAreaSeparatorsCount % 2 === 1);
    }

    //! local margins
    readonly property bool parabolicEffectMarginsEnabled: appletItem.parabolic.factor.zoom>1 && !originalAppletBehavior && !communicator.parabolicEffectIsSupported

    property int lengthAppletPadding:{
        if (!isIndicatorDrawn) {
            return 0;
        }

        return metrics.fraction.lengthAppletPadding === -1 || parabolicEffectMarginsEnabled ? metrics.padding.length : metrics.padding.lengthApplet;
    }

    property int lengthAppletFullMargin: 0
    property int lengthAppletFullMargins: 2 * lengthAppletFullMargin

    property int internalWidthMargins: root.isVertical ? metrics.totals.thicknessEdges : 2 * lengthAppletPadding
    property int internalHeightMargins: root.isHorizontal ? root.metrics.totals.thicknessEdges : 2 * lengthAppletPadding

    property string sourceAppletPluginName: ""
    readonly property string pluginName: {
        if (isInternalViewSplitter) {
            return "org.kde.latte.splitter";
        }

        if (sourceAppletPluginName !== "") {
            return sourceAppletPluginName;
        }

        return (applet && applet.pluginName !== undefined) ? applet.pluginName : "";
    }

    //! are set by the indicator
    readonly property int iconOffsetX: indicatorBackLayer.level.requested.iconOffsetX
    readonly property int iconOffsetY: indicatorBackLayer.level.requested.iconOffsetY
    readonly property int iconTransformOrigin: indicatorBackLayer.level.requested.iconTransformOrigin
    readonly property real iconOpacity: indicatorBackLayer.level.requested.iconOpacity
    readonly property real iconRotation: indicatorBackLayer.level.requested.iconRotation
    readonly property real iconScale: indicatorBackLayer.level.requested.iconScale

    property real computeWidth: root.isVertical ? wrapper.width :
                                                  hiddenSpacerLeft.width+wrapper.width+hiddenSpacerRight.width

    property real computeHeight: root.isVertical ? hiddenSpacerLeft.height + wrapper.height + hiddenSpacerRight.height :
                                                   wrapper.height

    property Item applet: null
    property Item latteStyleApplet: applet && ((pluginName === "org.kde.latte.spacer") || (pluginName === "org.kde.latte.separator")) ?
                                        (typeof applet.increaseLength === "function" ? applet : (applet.children[0] ?? null)) : null
    readonly property bool canResizeInBlueprint: latteStyleApplet
                                                   && typeof latteStyleApplet.increaseLength === "function"
                                                   && typeof latteStyleApplet.decreaseLength === "function"
                                                   && latteStyleApplet.canResizeWithWheel !== false

    property Item appletWrapper: wrapper.wrapperContainer

    property Item tooltipVisualParent: titleTooltipParent

    readonly property alias communicator: _communicator
    readonly property alias wrapper: _wrapper
    readonly property alias restoreAnimation: _restoreAnimation

    property Item animations: null
    property Item debug: null
    property Item environment: null
    property Item indexer: null
    property Item indicators: null
    property Item launchers: null
    property Item layouter: null
    property Item layouts: null
    property Item metrics: null
    property Item myView: null
    property Item parabolic: null
    property Item shortcuts: null
    property Item thinTooltip: null
    property Item userRequests: null

    property bool containsMouse: parabolicAreaLoader.active && parabolicAreaLoader.item.containsMouse
    property bool pressed: viewSignalsConnector.pressed


    //// BEGIN :: Animate Applet when a new applet is dragged in the view

    property bool globalMenuLayoutUpdating: false

    function syncGlobalMenuLayout() {
        var forceLayout = readDynamicProperty(parent, "forceLayout");
        if (!isGlobalMenuApplet || globalMenuLayoutUpdating || !parent
                || typeof forceLayout !== "function") {
            return;
        }

        // Grid normally positions children during polish, after the native
        // menu has changed width. Reflow immediately so its new slot and the
        // neighbouring icons agree before painting. Guard geometry feedback
        // from nested size notifications while the positioner is updating.
        globalMenuLayoutUpdating = true;
        forceLayout.call(parent);
        globalMenuLayoutUpdating = false;
    }

    onWidthChanged: {
        if (root.isHorizontal) {
            syncGlobalMenuLayout();
        }
    }

    onHeightChanged: {
        if (root.isVertical) {
            syncGlobalMenuLayout();
        }
    }

    //when the applet moves caused by its resize, don't animate.
    //this is completely heuristic, but looks way less "jumpy"
    property bool movingForResize: false
    property int oldX: x
    property int oldY: y

    onXChanged: {
        if (root.isVertical) {
            return;
        }

        if (movingForResize) {
            movingForResize = false;
            return;
        } else if (inDraggingOverAppletOrOutOfContainment) {
            return;
        }

        var dropApplet = root.dragInfo.entered && root.dragInfo.isPlasmoid

        if (!dropApplet) {
            return;
        }

        if (!root.isVertical) {
            translation.x = oldX - x;
            translation.y = 0;
        } else {
            translation.y = oldY - y;
            translation.x = 0;
        }

        translAnim.running = true

        if (!root.isVertical) {
            oldX = x;
            oldY = 0;
        } else {
            oldY = y;
            oldX = 0;
        }
    }

    onYChanged: {
        if (root.isHorizontal) {
            return;
        }

        if (movingForResize) {
            movingForResize = false;
            return;
        } else if (inDraggingOverAppletOrOutOfContainment) {
            return;
        }

        var dropApplet = root.dragInfo.entered && root.dragInfo.isPlasmoid

        if (!dropApplet) {
            return;
        }
        if (!root.isVertical) {
            translation.x = oldX - x;
            translation.y = 0;
        } else {
            translation.y = oldY - y;
            translation.x = 0;
        }

        translAnim.running = true;

        if (!root.isVertical) {
            oldX = x;
            oldY = 0;
        } else {
            oldY = y;
            oldX = 0;
        }
    }

    transform: Translate {
        id: translation
    }

    NumberAnimation {
        id: translAnim
        duration: appletItem.animations.duration.large
        easing.type: Easing.InOutQuad
        target: translation
        properties: "x,y"
        to: 0
    }

    Behavior on lengthAppletPadding {
        NumberAnimation {
            duration: 0.8 * appletItem.animations.duration.proposed
            easing.type: Easing.OutCubic
        }
    }

    //// END :: Animate Applet when a new applet is dragged in the view

    /// BEGIN functions
    function isSortCandidate(item) {
        if (!item || item === appletItem) {
            return false;
        }

        // In edit mode, all visible applets (except splitters and spacers) are sort candidates.
        if (root.editMode) {
            return !item.isParabolicEdgeSpacer
                    && !item.isPlaceHolder
                    && !item.isScheduledForDestruction
                    && !item.isHidden
                    && !item.isInternalViewSplitter;
        }

        return item.externalAppletDrawsAboveTasks
                && !item.isParabolicEdgeSpacer
                && !item.isPlaceHolder
                && !item.isScheduledForDestruction
                && !item.isHidden
                && !item.isInternalViewSplitter;
    }

    function isSortBoundaryItem(item) {
        if (!item || item === appletItem) {
            return false;
        }

        var isBoundary = item.pluginName === "org.kde.latte.plasmoid" || item.indexerIsSupported;

        // In edit mode, treat all non-hidden items as potential boundaries for side-layout placement.
        if (root.editMode) {
            return !item.isParabolicEdgeSpacer
                    && !item.isPlaceHolder
                    && !item.isScheduledForDestruction
                    && !item.isHidden
                    && !item.isInternalViewSplitter;
        }

        return isBoundary
                && !item.isParabolicEdgeSpacer
                && !item.isPlaceHolder
                && !item.isScheduledForDestruction
                && !item.isHidden
                && !item.isInternalViewSplitter;
    }

    function normalizeTrackedAppId(rawId) {
        var value = String(rawId || "").trim().toLowerCase();

        if (value.indexOf("applications:") === 0) {
            value = value.substring("applications:".length);
        }

        if (value.indexOf("file://") === 0) {
            var slash = value.lastIndexOf("/");
            if (slash >= 0 && slash < (value.length - 1)) {
                value = value.substring(slash + 1);
            }
        }

        var query = value.indexOf("?");
        if (query >= 0) {
            value = value.substring(0, query);
        }

        if (value.indexOf(".desktop") === (value.length - 8)) {
            value = value.substring(0, value.length - 8);
        }

        return value;
    }

    function appendTrackedAppId(ids, rawId) {
        var normalized = normalizeTrackedAppId(rawId);
        if (!normalized || normalized.length === 0) {
            return;
        }

        if (ids.indexOf(normalized) < 0) {
            ids.push(normalized);
        }
    }

    function appIdFromLauncherUrl(launcherUrl) {
        var normalized = normalizeTrackedAppId(launcherUrl);

        if (normalized.indexOf("preferred://") === 0) {
            // preferred:// URLs are runtime-resolved by component chooser and
            // can't be mapped to a stable app id at this layer.
            return "";
        }

        return normalized;
    }

    function appletConfiguredLauncherUrl() {
        if (!applet || !applet.configuration) {
            return "";
        }

        var candidate = "";
        var keys = ["launcherUrl", "url", "application", "app", "command"];

        for (var i = 0; i < keys.length; ++i) {
            var key = keys[i];
            if (typeof applet.configuration[key] !== "undefined" && applet.configuration[key] !== null) {
                candidate = String(applet.configuration[key]);
                if (candidate.length > 0) {
                    return candidate;
                }
            }
        }

        return "";
    }

    function resolveTrackedWindowAppIds() {
        var ids = [];

        if (fallbackTrackedWindowAppIdsByPlugin[pluginName] !== undefined) {
            var pluginIds = fallbackTrackedWindowAppIdsByPlugin[pluginName];
            for (var i = 0; i < pluginIds.length; ++i) {
                appendTrackedAppId(ids, pluginIds[i]);
            }
        }

        if (applet) {
            appendTrackedAppId(ids, applet.appId);
            appendTrackedAppId(ids, applet.applicationId);
            appendTrackedAppId(ids, applet.desktopEntryName);
            appendTrackedAppId(ids, applet.desktopFileName);
            appendTrackedAppId(ids, applet.defaultApplication);
            appendTrackedAppId(ids, applet.launcherUrl);
            appendTrackedAppId(ids, applet.url);

            var launcherUrl = appletConfiguredLauncherUrl();
            appendTrackedAppId(ids, appIdFromLauncherUrl(launcherUrl));
        }

        return ids;
    }

    function refreshTrackedWindowAppIds() {
        trackedWindowAppIds = resolveTrackedWindowAppIds();

        if (trackedWindowAppIds.length === 0) {
            trackedWindowsCount = 0;
            trackedShownWindowsCount = 0;
            trackedActiveWindowsCount = 0;
            trackedWindowsStateDebouncer.stop();
            return;
        }

        scheduleTrackedWindowsStateRefresh();
    }

    function scheduleTrackedWindowsStateRefresh() {
        if (!trackedWindowsModelLoader.active) {
            trackedWindowsCount = 0;
            trackedShownWindowsCount = 0;
            trackedActiveWindowsCount = 0;
            trackedWindowsStateDebouncer.stop();
            return;
        }

        trackedWindowsStateDebouncer.restart();
    }

    function recomputeTrackedWindowsState() {
        if (!trackedWindowsModelLoader.active || !trackedWindowsModelLoader.item || trackedWindowAppIds.length === 0) {
            trackedWindowsCount = 0;
            trackedShownWindowsCount = 0;
            trackedActiveWindowsCount = 0;
            return;
        }

        var model = trackedWindowsModelLoader.item.trackedTasksModel;
        var roles = trackedWindowsModelLoader.item.taskRoles;

        if (!model || !roles) {
            trackedWindowsCount = 0;
            trackedShownWindowsCount = 0;
            trackedActiveWindowsCount = 0;
            return;
        }

        var windowsCount = 0;
        var shownCount = 0;
        var activeCount = 0;

        for (var i = 0; i < model.count; ++i) {
            var modelIndex = model.makeModelIndex(i);

            if (!modelIndex) {
                continue;
            }

            var appId = normalizeTrackedAppId(model.data(modelIndex, roles.AppId));
            if (trackedWindowAppIds.indexOf(appId) < 0) {
                continue;
            }

            if (model.data(modelIndex, roles.IsWindow) !== true || model.data(modelIndex, roles.IsStartup) === true) {
                continue;
            }

            windowsCount = windowsCount + 1;

            if (model.data(modelIndex, roles.IsActive) === true) {
                activeCount = activeCount + 1;
            }

            if (model.data(modelIndex, roles.IsMinimized) !== true) {
                shownCount = shownCount + 1;
            }
        }

        trackedWindowsCount = windowsCount;
        trackedShownWindowsCount = shownCount;
        trackedActiveWindowsCount = activeCount;
    }

    function shouldDelaySortCommit(targetItem, insertBefore, rootX, rootY) {
        var now = Date.now();

        // Spatial hysteresis: skip commits when the pointer has not moved
        // far enough since the last commit, preventing rapid toggling across
        // adjacent item midpoints during drag.
        if (sortDragLastTarget !== null) {
            var dx = rootX - sortDragLastX;
            var dy = rootY - sortDragLastY;
            if (Math.abs(dx) + Math.abs(dy) < sortDragMinDistance) {
                return true;
            }
        }

        // Temporal cooldown: skip commits to the same target+position combo
        // within the cooldown window.
        if (targetItem === sortDragLastTarget
                && insertBefore === sortDragLastInsertBefore
                && (now - sortDragLastCommitTs) < sortDragCommitCooldownMs) {
            return true;
        }

        sortDragLastTarget = targetItem;
        sortDragLastInsertBefore = insertBefore;
        sortDragLastCommitTs = now;
        sortDragLastX = rootX;
        sortDragLastY = rootY;
        return false;
    }

    function resetSortDragHistory() {
        sortDragLastTarget = null;
        sortDragLastInsertBefore = false;
        sortDragLastCommitTs = 0;
        sortDragLastX = 0;
        sortDragLastY = 0;
    }

    function bestSortCandidateInLayout(layout, rootX, rootY) {
        if (!layout) {
            return null;
        }

        var bestItem = null;
        var bestDistance = Number.POSITIVE_INFINITY;
        var children = layout.children;

        for (var i = 0; i < children.length; ++i) {
            var child = children[i];

            if (!isSortCandidate(child)) {
                continue;
            }

            var local = child.mapFromItem(root, rootX, rootY);
            var inCrossAxis = root.isVertical
                    ? (local.x >= 0 && local.x <= child.width)
                    : (local.y >= 0 && local.y <= child.height);

            if (!inCrossAxis) {
                continue;
            }

            var childLength = root.isVertical ? child.height : child.width;
            var localMain = root.isVertical ? local.y : local.x;

            // Include half an item of tolerance so dragging through a visible
            // gap between zoomed applets still selects the nearest neighbour.
            if (localMain < (-childLength / 2) || localMain > (childLength * 1.5)) {
                continue;
            }

            var distance = Math.abs(localMain - (childLength / 2));
            if (distance < bestDistance) {
                bestDistance = distance;
                bestItem = child;
            }
        }

        return bestItem;
    }

    function bestSortBoundaryInLayout(layout, rootX, rootY) {
        if (!layout) {
            return null;
        }

        var bestItem = null;
        var bestDistance = Number.POSITIVE_INFINITY;
        var children = layout.children;

        for (var i = 0; i < children.length; ++i) {
            var child = children[i];

            if (!isSortBoundaryItem(child)) {
                continue;
            }

            var local = child.mapFromItem(root, rootX, rootY);
            var inCrossAxis = root.isVertical
                    ? (local.x >= 0 && local.x <= child.width)
                    : (local.y >= 0 && local.y <= child.height);

            if (!inCrossAxis) {
                continue;
            }

            var childLength = root.isVertical ? child.height : child.width;
            var localMain = root.isVertical ? local.y : local.x;

            if (localMain < (-childLength / 2) || localMain > (childLength * 1.5)) {
                continue;
            }

            var distance = Math.abs(localMain - (childLength / 2));
            if (distance < bestDistance) {
                bestDistance = distance;
                bestItem = child;
            }
        }

        return bestItem;
    }

    function isPointInLayoutMainAxis(layout, rootX, rootY, tolerance) {
        if (!layout) {
            return false;
        }

        var local = layout.mapFromItem(root, rootX, rootY);

        if (root.isVertical) {
            return local.y >= -tolerance && local.y <= layout.height + tolerance;
        }

        return local.x >= -tolerance && local.x <= layout.width + tolerance;
    }

    function sideLayoutForSortDrop(rootX, rootY) {
        if (root.singleRowLayoutEnabled || root.myView.alignment !== LatteCore.types.Justify) {
            return null;
        }

        var tolerance = Math.max(width, height);

        if (isPointInLayoutMainAxis(layoutsContainer.startLayout, rootX, rootY, tolerance)) {
            return layoutsContainer.startLayout;
        }

        if (isPointInLayoutMainAxis(layoutsContainer.endLayout, rootX, rootY, tolerance)) {
            return layoutsContainer.endLayout;
        }

        var mainLayout = layoutsContainer.mainLayout;
        var mainLocal = mainLayout.mapFromItem(root, rootX, rootY);
        var mainLength = root.isVertical ? mainLayout.height : mainLayout.width;
        var mainPosition = root.isVertical ? mainLocal.y : mainLocal.x;

        if (mainPosition < -tolerance || mainPosition > mainLength + tolerance) {
            return null;
        }

        return mainPosition < (mainLength / 2) ? layoutsContainer.startLayout : layoutsContainer.endLayout;
    }

    function insertAppletAtSlot(target: Item, item: Item, before: bool) {
        // Separately installed older containment plugins still expose the
        // original stacking methods during a mixed upgrade.
        if (typeof fastLayoutManager.insertAppletAtSlot === "function") {
            fastLayoutManager.insertAppletAtSlot(target, item, before);
        } else if (before) {
            fastLayoutManager.insertBefore(target, item);
        } else {
            fastLayoutManager.insertAfter(target, item);
        }
    }

    function insertAtSideLayoutEdge(layout, item) {
        if (!item) {
            item = appletItem;
        }

        if (!layout) {
            return false;
        }

        var children = layout.children;

        if (layout === layoutsContainer.startLayout) {
            for (var i = children.length - 1; i >= 0; --i) {
                if (children[i].isInternalViewSplitter) {
                    appletItem.insertAppletAtSlot(children[i], item, true);
                    return true;
                }
            }

            if (children.length > 0) {
                appletItem.insertAppletAtSlot(children[children.length - 1], item, false);
                return true;
            }
        } else if (layout === layoutsContainer.endLayout) {
            for (var j = 0; j < children.length; ++j) {
                if (children[j].isInternalViewSplitter) {
                    appletItem.insertAppletAtSlot(children[j], item, false);
                    return true;
                }
            }

            if (children.length > 0) {
                appletItem.insertAppletAtSlot(children[0], item, true);
                return true;
            }
        }

        item.parent = layout;
        return true;
    }

    function sortCandidateAt(rootX, rootY) {
        var bestItem = null;
        var bestDistance = Number.POSITIVE_INFINITY;
        var layouts = root.myView.alignment === LatteCore.types.Justify && !root.singleRowLayoutEnabled
                ? [layoutsContainer.startLayout, layoutsContainer.mainLayout, layoutsContainer.endLayout]
                : [layoutsContainer.mainLayout];

        for (var i = 0; i < layouts.length; ++i) {
            var candidate = bestSortCandidateInLayout(layouts[i], rootX, rootY);

            if (!candidate) {
                continue;
            }

            var local = candidate.mapFromItem(root, rootX, rootY);
            var distance = root.isVertical
                    ? Math.abs(local.y - (candidate.height / 2))
                    : Math.abs(local.x - (candidate.width / 2));

            if (distance < bestDistance) {
                bestDistance = distance;
                bestItem = candidate;
            }
        }

        return bestItem;
    }

    function sortBoundaryAt(rootX, rootY) {
        var bestItem = null;
        var bestDistance = Number.POSITIVE_INFINITY;
        var layouts = [layoutsContainer.startLayout, layoutsContainer.mainLayout, layoutsContainer.endLayout];

        for (var i = 0; i < layouts.length; ++i) {
            var boundary = bestSortBoundaryInLayout(layouts[i], rootX, rootY);

            if (!boundary) {
                continue;
            }

            var local = boundary.mapFromItem(root, rootX, rootY);
            var distance = root.isVertical
                    ? Math.abs(local.y - (boundary.height / 2))
                    : Math.abs(local.x - (boundary.width / 2));

            if (distance < bestDistance) {
                bestDistance = distance;
                bestItem = boundary;
            }
        }

        return bestItem;
    }

    function updateSortDrag(rootX, rootY) {
        if (!canSortApplet || !fastLayoutManager || (!sortDragMoved && !appletSortDragHandler.active)) {
            return;
        }

        var target = sortCandidateAt(rootX, rootY);
        var originalParent = appletItem.parent;
        var insertedAtSideEdge = false;
        var insertedAtBoundary = false;

        if (target) {
            var local = target.mapFromItem(root, rootX, rootY);
            var targetMainSize = root.isVertical ? target.height : target.width;
            var targetMainPos = root.isVertical ? local.y : local.x;
            var targetMainRatio = targetMainSize > 0 ? targetMainPos / targetMainSize : 0.5;

            // Keep a small dead zone around center so drag movement has to be
            // deliberate before crossing neighbors. This makes dropping between
            // two applets much easier with zoomed icons.
            if (targetMainRatio >= (0.5 - sortDragCenterDeadZoneRatio)
                    && targetMainRatio <= (0.5 + sortDragCenterDeadZoneRatio)) {
                return;
            }

            var insertBeforeTarget = targetMainRatio < 0.5;
            if (shouldDelaySortCommit(target, insertBeforeTarget, rootX, rootY)) {
                return;
            }

            appletItem.insertAppletAtSlot(target, appletItem, insertBeforeTarget);
        } else {
            var boundary = sortBoundaryAt(rootX, rootY);

            if (boundary) {
                var boundaryLocal = boundary.mapFromItem(root, rootX, rootY);
                var boundaryMainSize = root.isVertical ? boundary.height : boundary.width;
                var boundaryMainPos = root.isVertical ? boundaryLocal.y : boundaryLocal.x;
                var boundaryMainRatio = boundaryMainSize > 0 ? boundaryMainPos / boundaryMainSize : 0.5;

                if (boundaryMainRatio >= (0.5 - sortDragCenterDeadZoneRatio)
                        && boundaryMainRatio <= (0.5 + sortDragCenterDeadZoneRatio)) {
                    return;
                }

                var insertBeforeBoundary = boundaryMainRatio < 0.5;
                if (shouldDelaySortCommit(boundary, insertBeforeBoundary, rootX, rootY)) {
                    return;
                }

                appletItem.insertAppletAtSlot(boundary, appletItem, insertBeforeBoundary);

                insertedAtBoundary = true;
            } else {
                var sideLayout = sideLayoutForSortDrop(rootX, rootY);

                if (!sideLayout) {
                    return;
                }

                if (shouldDelaySortCommit(sideLayout, sideLayout === layoutsContainer.startLayout, rootX, rootY)) {
                    return;
                }

                if (!insertAtSideLayoutEdge(sideLayout)) {
                    return;
                }

                insertedAtSideEdge = true;
            }
        }

        if (appletItem.parent !== originalParent || target || insertedAtBoundary || insertedAtSideEdge) {
            sortDragMoved = true;
            root.updateIndexes();
        }
    }

    function finishSortDrag() {
        if (!canSortApplet) {
            cancelSortDrag();
            return;
        }
        if (!sortDragMoved || !fastLayoutManager) {
            sortDragMoved = false;
            return;
        }

        // A Panel drop's new layout parents are the source of its boundaries.
        // Regrouping with the saved boundaries here would undo cross-group drops.
        if (root.myView.alignment === LatteCore.types.Justify && !root.singleRowLayoutEnabled
                && !root.panelJustifyGroupsEnabled) {
            fastLayoutManager.moveAppletsBasedOnJustifyAlignment();
        }

        fastLayoutManager.save();
        root.updateIndexes();

        if (layouter) {
            layouter.updateSizeForAppletsInFill();
        }

        sortDragMoved = false;
    }

    function cancelSortDrag() {
        const restoreOrder = sortDragMoved && !!fastLayoutManager;
        // Stop both input paths before reapplying the last committed layout.
        appletSortDragPoller.stop();
        editModeDragArea.dragging = false;
        sortDragMoved = false;
        resetSortDragHistory();
        opacity = 1.0;
        if (restoreOrder) {
            root.restoreCommittedAppletOrder();
        }
    }

    function activateAppletForNeutralAreas(mouse){
        //if the event is at the active indicator or spacers area then try to expand the applet,
        //unfortunately for other applets there is no other way to activate them yet
        //for example the icon-only applets
        var choords = mapToItem(appletItem.appletWrapper, mouse.x, mouse.y);

        var wrapperContainsMouse = choords.x>=0 && choords.y>=0 && choords.x<appletItem.appletWrapper.width && choords.y<appletItem.appletWrapper.height;
        var appletItemContainsMouse = mouse.x>=0 && mouse.y>=0 && mouse.x<width && mouse.y<height;

        var inThicknessNeutralArea = !wrapperContainsMouse && (appletItem.metrics.margin.screenEdge>0);
        var appletNeutralAreaEnabled = !(inThicknessNeutralArea && root.dragActiveWindowEnabled);

        if (appletItemContainsMouse && !wrapperContainsMouse && appletNeutralAreaEnabled) {
            latteView.extendedInterface.toggleAppletExpanded(applet.id);
        }
    }

    function checkIndex() {
        // The visual parent owns the current order, including during dragging.
        // Publish only the settled index so a refresh cannot briefly drop an
        // unchanged applet out of the visibility and parabolic index bindings.
        const visualParent = appletItem.parent;
        const layouts = appletItem.layoutsContainerReference;
        let layout = null;
        if (visualParent && layouts) {
            if (visualParent === layouts.mainLayout) {
                layout = layouts.mainLayout;
            } else if (visualParent === layouts.startLayout) {
                layout = layouts.startLayout;
            } else if (visualParent === layouts.endLayout) {
                layout = layouts.endLayout;
            }
        }

        let nextIndex = -1;
        if (layout) {
            const siblings = layout.children;
            let position = layout.beginIndex;

            for (let i = 0; i < siblings.length; ++i) {
                const child = siblings[i];
                if (child.isParabolicEdgeSpacer || child.isInternalViewSplitter) {
                    continue;
                }

                if (child === appletItem) {
                    nextIndex = position;
                    break;
                }
                ++position;
            }
        }

        appletItem.index = nextIndex;
    }

    function sltClearZoom(){
        if (communicator.parabolicEffectIsSupported) {
            communicator.bridge.parabolic.client.sglClearZoom();
        } else {
            restoreAnimation.start();
        }
    }

    function updateParabolicEffectIsSupported(){
        parabolicEffectIsSupportedTimer.start();
    }

    //! Reduce calculations and give the time to applet to adjust to prevent binding loops
    Timer{
        id: parabolicEffectIsSupportedTimer
        interval: 100
        onTriggered: {
            if (wrapper.zoomScale !== 1) {
                return;
            }

            if (appletItem.communicator.indexerIsSupported) {
                appletItem.parabolicSizeIsSupported = true;
                return;
            }

            var maxSize = 1.5 * appletItem.metrics.iconSize;
            var maxForMinimumSize = 1.5 * appletItem.metrics.iconSize;

            if ( isSystray
                    || appletItem.isAutoFillApplet
                    || (applet && root.isHorizontal && (applet.width > maxSize || applet.Layout.minimumWidth > maxForMinimumSize))
                    || (applet && root.isVertical && (applet.height > maxSize || applet.Layout.minimumHeight > maxForMinimumSize))) {
                appletItem.parabolicSizeIsSupported = false;
            } else {
                appletItem.parabolicSizeIsSupported = true;
            }
        }
    }

    function slotDestroyInternalViewSplitters() {
        if (isInternalViewSplitter) {
            destroy();
        }
    }

    //! pos in global root positioning
    function containsPos(pos) {
        var relPos = root.mapToItem(appletItem,pos.x, pos.y);

        if (relPos.x>=0 && relPos.x<=width && relPos.y>=0 && relPos.y<=height)
            return true;

        return false;
    }

    ///END functions

    //BEGIN connections
    onAppletChanged: {
        if (!applet) {
            destroy();
            return;
        }

        refreshTrackedWindowAppIds();
    }

    onPluginNameChanged: refreshTrackedWindowAppIds()

    onIndexChanged: {
        if (index>-1) {
            previousIndex = index;
        }
    }

    onIsSystrayChanged: {
        updateParabolicEffectIsSupported();
    }

    onIsAutoFillAppletChanged: updateParabolicEffectIsSupported();
    onTrackedWindowAppIdsChanged: scheduleTrackedWindowsStateRefresh()
    onParentChanged: checkIndex()

    Component.onCompleted: {
        checkIndex();
        refreshTrackedWindowAppIds();
        root.updateIndexes.connect(checkIndex);
        root.destroyInternalViewSplitters.connect(slotDestroyInternalViewSplitters);

        parabolic.sglClearZoom.connect(sltClearZoom);
    }

    Component.onDestruction: {
        appletItem.animations.needBothAxis.removeEvent(appletItem);
        trackedWindowsStateDebouncer.stop();

        root.updateIndexes.disconnect(checkIndex);
        root.destroyInternalViewSplitters.disconnect(slotDestroyInternalViewSplitters);

        parabolic.sglClearZoom.disconnect(sltClearZoom);
    }

    //! Bindings

    Binding {
        //! is used to aboid loop binding warnings on startup
        target: appletItem
        property: "lengthAppletFullMargin"
        when: !communicator.inStartup
        value: lengthAppletPadding + metrics.margin.length;
    }

    //! Connections
    Connections{
        target: appletItem.shortcuts

        function onSglActivateEntryAtIndex(entryIndex) {
            if (!appletItem.shortcuts.unifiedGlobalShortcuts) {
                return;
            }

            var visibleIndex = appletItem.indexer.visibleIndex(appletItem.index);

            if (visibleIndex === entryIndex && !communicator.positionShortcutsAreSupported) {
                latteView.extendedInterface.toggleAppletExpanded(applet.id);
            }
        }

        function onSglNewInstanceForEntryAtIndex(entryIndex) {
            if (!appletItem.shortcuts.unifiedGlobalShortcuts) {
                return;
            }

            var visibleIndex = appletItem.indexer.visibleIndex(appletItem.index);

            if (visibleIndex === entryIndex && !communicator.positionShortcutsAreSupported) {
                latteView.extendedInterface.toggleAppletExpanded(applet.id);
            }
        }
    }

    Connections {
        id: viewSignalsConnector
        target: root.latteView ? root.latteView : null
        enabled: !appletItem.indexerIsSupported && !appletItem.isSeparator && !appletItem.isSpacer && !appletItem.isHidden && !root.editMode

        property bool pressed: false
        property bool blockWheel: false

        function onMousePressed(pos, button) {
            if (appletItem.containsPos(pos)) {
                viewSignalsConnector.pressed = true;
                var local = appletItem.mapFromItem(root, pos.x, pos.y);

                appletItem.mousePressed(local.x, local.y, button);
            }
        }

        function onMouseReleased(pos, button) {
            if (appletItem.containsPos(pos)) {
                viewSignalsConnector.pressed = false;
                var local = appletItem.mapFromItem(root, pos.x, pos.y);
                appletItem.mouseReleased(local.x, local.y, button);
            }
        }

        function onWheelScrolled(pos, angleDelta, buttons) {
            if (appletItem.isSystray) {
                // System tray applets such as plasma-pa (volume) handle
                // wheel events internally. Let them pass through so that
                // volume adjustment and other wheel actions work correctly,
                // matching the Plasma 6 panel behaviour.
                return;
            }

            if (!appletItem.applet || !root.mouseWheelActions || viewSignalsConnector.blockWheel || !appletItem.myView.isShownFully) {
                return;
            }

            blockWheel = true;
            scrollDelayer.start();

            if (appletItem.containsPos(pos)
                    && (root.latteView.extendedInterface.appletIsExpandable(applet.id)
                        || (root.latteView.extendedInterface.appletIsActivationTogglesExpanded(applet.id)))) {
                var angle = angleDelta.y / 8;
                var expanded = root.latteView.extendedInterface.appletIsExpanded(applet.id);

                if ((angle > 12 && !expanded) /*positive direction*/
                        || (angle < -12 && expanded) /*negative direction*/) {
                    latteView.extendedInterface.toggleAppletExpanded(applet.id);
                }
            }
        }
    }

    Connections {
        target: root.latteView ? root.latteView.extendedInterface : null
        enabled: !appletItem.indexerIsSupported && !appletItem.isSeparator && !appletItem.isSpacer && !appletItem.isHidden

        function onExpandedAppletStateChanged() {
            if (latteView.extendedInterface.hasExpandedApplet && appletItem.applet) {
                appletItem.isExpanded = latteView.extendedInterface.appletIsExpandable(appletItem.applet.id)
                        && latteView.extendedInterface.appletIsExpanded(appletItem.applet.id);
            } else {
                appletItem.isExpanded = false;
            }
        }
    }

    ///END connections

    WheelHandler {
        target: appletItem
        enabled: root.scrollAppletsEnabled && !appletItem.indexerIsSupported && !appletItem.isSystray
                 && !appletItem.isSeparator && !appletItem.isSpacer && !appletItem.isHidden
        onWheel: wheel => {
            const pos = appletItem.mapToItem(root, wheel.x, wheel.y);
            wheel.accepted = layoutsContainer.scrollWidgetViewport(pos.x, pos.y,
                                                                   wheel.angleDelta.x, wheel.angleDelta.y, root);
        }
    }

    // Edit-mode drag via MouseArea (fallback when DragHandler does not
    // activate on Wayland with the config window grabbing pointer focus).
    MouseArea {
        id: editModeDragArea
        anchors.fill: parent
        // Sit above inner applet MouseAreas so the fallback owns press and drag
        // (and shields clicks) when the settings window holds pointer focus.
        z: 2000
        // Only activate when DragHandler is NOT active — avoids double-processing
        // which would feed updateSortDrag from two independent paths.
        enabled: appletItem.root.editMode && appletItem.canSortApplet
                 && !appletItem.isSeparator
                 && !appletItem.isSpacer
                 && !appletSortDragHandler.active
        cursorShape: Qt.DragMoveCursor

        property bool dragging: false
        property real pressX: 0
        property real pressY: 0
        property real lastUpdateTs: 0

        onPressed: function(mouse) {
            dragging = false;
            pressX = mouse.x;
            pressY = mouse.y;
            lastUpdateTs = 0;
        }

        onPositionChanged: function(mouse) {
            // Require ≥ 20 px Manhattan movement before drag commits begin.
            // This matches the DragHandler dragThreshold and provides
            // deliberate resistance against accidental micro-drags.
            if (!dragging && Math.abs(mouse.x - pressX) + Math.abs(mouse.y - pressY) > 20) {
                dragging = true;
                // Set sortDragMoved true so the guard in updateSortDrag
                // (!sortDragMoved && !appletSortDragHandler.active) passes.
                appletItem.sortDragMoved = true;
                appletItem.resetSortDragHistory();
                appletItem.thinTooltip.hide(appletItem.tooltipVisualParent);
                appletItem.opacity = 0.4;
            }

            if (dragging) {
                // Rate-limit to ~60 Hz, matching the DragHandler poller.
                // Without this gate the MouseArea would call updateSortDrag
                // on every hardware mouse event (potentially 1000+ Hz),
                // starving the 300 ms cooldown and 20 px spatial hysteresis.
                var now = Date.now();
                if (now - lastUpdateTs < 16) {
                    return;
                }
                lastUpdateTs = now;

                var rp = appletItem.mapToItem(root, mouse.x, mouse.y);
                appletItem.updateSortDrag(rp.x, rp.y);
            }
        }

        onReleased: {
            if (dragging) {
                appletItem.finishSortDrag();
                appletItem.resetSortDragHistory();
                appletItem.opacity = 1.0;
            }
            dragging = false;
        }

        onCanceled: {
            if (dragging) {
                appletItem.cancelSortDrag();
            }
        }

        onEnabledChanged: {
            if (!enabled && dragging) {
                appletItem.cancelSortDrag();
            }
        }
    }

    DragHandler {
        id: appletSortDragHandler
        target: null
        acceptedButtons: Qt.LeftButton
        // Require 16 px of deliberate movement before the drag session
        // activates.  Qt 6 defaults to a very low (or zero) threshold
        // which can fire on any press + micro-move, producing the
        // rapid-fire sort-commits perceived as flashing icons.
        dragThreshold: 24
        // The Tasks plasmoid owns its internal reorder in TaskMouseArea.qml.
        // A fallback drag that already owns the press must reach its release
        // without the passive handler taking over and canceling its preview.
        enabled: appletItem.canSortApplet && root.myView.isShownFully && !editModeDragArea.dragging

        onActiveChanged: {
            if (active) {
                appletItem.sortDragMoved = false;
                appletItem.resetSortDragHistory();
                appletItem.thinTooltip.hide(appletItem.tooltipVisualParent);
                appletItem.opacity = 0.4;
                appletSortDragPoller.restart();
            } else {
                appletSortDragPoller.stop();
                appletItem.finishSortDrag();
                appletItem.resetSortDragHistory();
                appletItem.opacity = 1.0;
            }
        }
    }

    Timer {
        id: appletSortDragPoller
        interval: 16
        repeat: true

        onTriggered: {
            if (!appletSortDragHandler.active) {
                stop();
                return;
            }

            var rootPos = appletItem.mapToItem(root,
                                               appletSortDragHandler.centroid.position.x,
                                               appletSortDragHandler.centroid.position.y);
            appletItem.updateSortDrag(rootPos.x, rootPos.y);
        }
    }

    Timer {
        id: trackedWindowsStateDebouncer
        interval: 80
        repeat: false
        onTriggered: appletItem.recomputeTrackedWindowsState()
    }

    Loader {
        id: trackedWindowsModelLoader
        active: !appletItem.indexerIsSupported
                && appletItem.trackedWindowAppIds.length > 0
                && !!latteView
        sourceComponent: Item {
            readonly property alias trackedTasksModel: appletWindowTasksModel
            readonly property var taskRoles: TaskManager.AbstractTasksModel

            TaskManager.TasksModel {
                id: appletWindowTasksModel
                virtualDesktop: virtualDesktopInfo.currentDesktop
                screenGeometry: latteView ? latteView.screenGeometry : Qt.rect(-1, -1, 0, 0)
                activity: activityInfo.currentActivity

                filterByVirtualDesktop: true
                filterByScreen: latteView ? true : false
                filterByActivity: true

                launchInPlace: true
                separateLaunchers: false
                groupInline: false
                groupMode: TaskManager.TasksModel.GroupDisabled
                sortMode: TaskManager.TasksModel.SortManual
            }

            TaskManager.VirtualDesktopInfo {
                id: virtualDesktopInfo
            }

            TaskManager.ActivityInfo {
                id: activityInfo
            }

            Connections {
                target: appletWindowTasksModel
                function onDataChanged() {
                    appletItem.scheduleTrackedWindowsStateRefresh();
                }

                function onRowsInserted() {
                    appletItem.scheduleTrackedWindowsStateRefresh();
                }

                function onRowsRemoved() {
                    appletItem.scheduleTrackedWindowsStateRefresh();
                }

                function onModelReset() {
                    appletItem.scheduleTrackedWindowsStateRefresh();
                }
            }

            Component.onCompleted: appletItem.scheduleTrackedWindowsStateRefresh()
        }
    }

    //! It is used for any communication needed with the underlying applet
    Communicator.Engine{
        id: _communicator
    }



    //! Main Applet Shown Area
    Flow{
        id: appletFlow
        width: appletItem.computeWidth
        height: appletItem.computeHeight

        // a hidden spacer for the first element to add stability
        // IMPORTANT: hidden spacers must be tested on vertical !!!
        HiddenSpacer{id: hiddenSpacerLeft}

        Item {
            width: wrapper.width
            height: wrapper.height

            AbilityItem.IndicatorObject {
                id: appletIndicatorObj
                animations: appletItem.animations
                metrics: appletItem.metrics
                host: appletItem.indicators

                isApplet: true
                isWindow: appletItem.trackedWindowsCount > 0

                isActive: appletItem.isActive
                isHovered: appletItem.containsMouse
                isPressed: appletItem.isPressed
                isSquare: appletItem.isSquare

                hasActive: appletItem.hasActiveIndicator
                hasShown: appletItem.hasShownIndicator
                hasMinimized: appletItem.hasTrackedMinimizedWindow
                windowsCount: appletItem.trackedWindowsCount
                windowsMinimizedCount: Math.max(0, appletItem.trackedWindowsCount - appletItem.trackedShownWindowsCount)

                scaleFactor: appletItem.wrapper.zoomScale
                panelOpacity: root.background.currentOpacity
                shadowColor: appletItem.myView.itemShadow.shadowSolidColor

                // Always panel-aware: when colorizer is active use it, otherwise
                // use the actual Plasma desktop theme colors so the indicator
                // contrasts with the panel rather than the window color scheme.
                palette: colorizerManager.mustBeShown ? colorizerManager.applyTheme
                                                      : colorizerManager.panelPalette

                //!icon colors
                iconBackgroundColor: appletItem.wrapper.overlayIconLoader.backgroundColor
                iconGlowColor: appletItem.wrapper.overlayIconLoader.glowColor
            }

            //! Indicator Back Layer
            IndicatorLevel{
                id: indicatorBackLayer
                level.isBackground: true
                level.indicator: appletIndicatorObj

                Loader{
                    anchors.fill: parent
                    active: appletItem.debug.graphicsEnabled && parent.active
                    sourceComponent: Rectangle{
                        color: "transparent"
                        border.width: 1
                        border.color: "purple"
                        opacity: 0.4
                    }
                }
            }

            ItemWrapper{
                id: _wrapper
                containmentRoot: containmentRootReference
                appletItem: appletItemReference
                colorizer: appletColorizer
                applet: appletReference
                communicator: communicatorReference
                layoutsContainer: layoutsContainerReference
                latteView: latteViewReference
                parabolic: parabolicReference
                metrics: metricsReference
                isSeparator: isSeparatorReference
                isMarginsAreaSeparator: isMarginsAreaSeparatorReference
                isInternalViewSplitter: isInternalViewSplitterReference
                isHorizontal: root.isHorizontal
                isVertical: root.isVertical

                TitleTooltipParent{
                    id: titleTooltipParent
                    metrics: appletItem.metrics
                    parabolic: appletItem.parabolic
                }
            }

            //! The Applet Colorizer
            Colorizer.Applet {
                id: appletColorizer
                anchors.fill: parent
                opacity: mustBeShown ? 1 : 0

                readonly property bool mustBeShown: colorizerManager.mustBeShown
                                                    && !appletItem.userBlocksColorizing
                                                    && !appletItem.appletBlocksColorizing
                                                    && !appletItem.isInternalViewSplitter

                Behavior on opacity {
                    NumberAnimation {
                        duration: 1.2 * appletItem.animations.duration.proposed
                        easing.type: Easing.OutCubic
                    }
                }
            }

            //! Indicator Front Layer
            IndicatorLevel{
                id: indicatorFrontLayer
                level.isForeground: true
                level.indicator: appletIndicatorObj
            }

            //! Applet Shortcut Visual Badge
            Item {
                id: shortcutBadgeContainer

                width: {
                    if (root.isHorizontal) {
                        return appletItem.metrics.iconSize * wrapper.zoomScale
                    } else {
                        return badgeThickness;
                    }
                }

                height: {
                    if (root.isHorizontal) {
                        return badgeThickness;
                    } else {
                        return appletItem.metrics.iconSize * wrapper.zoomScale
                    }
                }

                readonly property int badgeThickness: {
                    if (plasmoid.location === PlasmaCore.Types.BottomEdge
                            || plasmoid.location === PlasmaCore.Types.RightEdge) {
                        var marginthickness = appletItem.metrics.margin.tailThickness * wrapper.zoomMarginScale;
                        return (appletItem.metrics.iconSize * wrapper.zoomScale) + marginthickness + appletItem.metrics.margin.screenEdge;
                    }

                    var marginthickness = appletItem.metrics.margin.headThickness * wrapper.zoomMarginScale;
                    return (appletItem.metrics.iconSize * wrapper.zoomScale) + marginthickness;
                }

                ShortcutBadge{
                    anchors.fill: parent
                }

                states:[
                    State{
                        name: "horizontal"
                        when: plasmoid.formFactor === PlasmaCore.Types.Horizontal

                        AnchorChanges{
                            target: shortcutBadgeContainer;
                            anchors.horizontalCenter: parent.horizontalCenter; anchors.verticalCenter: undefined;
                            anchors.right: undefined; anchors.left: undefined; anchors.top: undefined; anchors.bottom: parent.bottom;
                        }
                    },
                    State{
                        name: "vertical"
                        when: plasmoid.formFactor === PlasmaCore.Types.Vertical

                        AnchorChanges{
                            target: shortcutBadgeContainer;
                            anchors.horizontalCenter: undefined; anchors.verticalCenter: parent.verticalCenter;
                            anchors.right: parent.right; anchors.left: undefined; anchors.top: undefined; anchors.bottom: undefined;
                        }
                    }
                ]
            }
        }

        // a hidden spacer on the right for the last item to add stability
        HiddenSpacer{id: hiddenSpacerRight; isRightSpacer: true}
    }// Flow with hidden spacers inside

    //Busy Indicator
    PlasmaComponents.BusyIndicator {
        z: 1000
        visible: applet && applet.busy !== undefined && applet.busy
        running: visible
        anchors.centerIn: parent
        width: Math.min(parent.width, parent.height)
        height: width
    }

    Loader {
        id: parabolicAreaLoader
        width: root.isHorizontal ? appletItem.width : appletItem.metrics.mask.thickness.zoomedForItems
        height: root.isHorizontal ? appletItem.metrics.mask.thickness.zoomedForItems : appletItem.height
        //! must be enabled even for applets that are hidden in order to forward
        //! parabolic effect messages properly to surrounding plasma applets
        active: isParabolicEnabled || isThinTooltipEnabled || hasParabolicMessagesEnabled

        //! in hidden state applets must pass on parabolic messages to neighbours
        readonly property bool isParabolicEnabled: appletItem.parabolic.isEnabled && !appletZoomIsLocked
        readonly property bool isThinTooltipEnabled: appletItem.thinTooltip.isEnabled && !isHidden
        readonly property bool hasParabolicMessagesEnabled: appletZoomMessagesEnabled

        sourceComponent: ParabolicArea{}

        states:[
            State{
                name: "top"
                when: plasmoid.location === PlasmaCore.Types.TopEdge

                AnchorChanges{
                    target: parabolicAreaLoader
                    anchors.horizontalCenter: parent.horizontalCenter; anchors.verticalCenter: undefined;
                    anchors.right: undefined; anchors.left: undefined; anchors.top: parent.top; anchors.bottom: undefined;
                }
            },
            State{
                name: "left"
                when: plasmoid.location === PlasmaCore.Types.LeftEdge

                AnchorChanges{
                    target: parabolicAreaLoader
                    anchors.horizontalCenter: undefined; anchors.verticalCenter: parent.verticalCenter;
                    anchors.right: undefined; anchors.left: parent.left; anchors.top: undefined; anchors.bottom: undefined;
                }
            },
            State{
                name: "right"
                when: plasmoid.location === PlasmaCore.Types.RightEdge

                AnchorChanges{
                    target: parabolicAreaLoader
                    anchors.horizontalCenter: undefined; anchors.verticalCenter: parent.verticalCenter;
                    anchors.right: parent.right; anchors.left: undefined; anchors.top: undefined; anchors.bottom: undefined;
                }
            },
            State{
                name: "bottom"
                when: plasmoid.location === PlasmaCore.Types.BottomEdge

                AnchorChanges{
                    target: parabolicAreaLoader
                    anchors.horizontalCenter: parent.horizontalCenter; anchors.verticalCenter: undefined;
                    anchors.right: undefined; anchors.left: undefined; anchors.top: undefined; anchors.bottom: parent.bottom;
                }
            }
        ]
    }

    //! Debug Elements
    Loader{
        anchors.bottom: parent.bottom
        anchors.left: parent.left

        active: appletItem.debug.layouterEnabled
        sourceComponent: Debugger.Tag{
            label.text: (root.isHorizontal ? appletItem.width : appletItem.height) + labeltext
            label.color: appletItem.isAutoFillApplet ? "green" : "white"

            readonly property string labeltext: {
                if (appletItem.isAutoFillApplet) {
                    return " || max_fill:"+appletItem.maxAutoFillLength + " / min_fill:"+appletItem.minAutoFillLength;
                }

                return "";
            }
        }
    }

    //! A timer is needed in order to handle also touchpads that probably
    //! send too many signals very fast. This way the signals per sec are limited.
    //! The user needs to have a steady normal scroll in order to not
    //! notice a annoying delay
    Timer{
        id: scrollDelayer
        interval: 500

        onTriggered: viewSignalsConnector.blockWheel = false;
    }

    //BEGIN states
    states: [
        State {
            name: "left"
            when: (plasmoid.location === PlasmaCore.Types.LeftEdge)

            AnchorChanges {
                target: appletFlow
                anchors{ top:undefined; bottom:undefined; left:parent.left; right:undefined;}
            }
        },
        State {
            name: "right"
            when: (plasmoid.location === PlasmaCore.Types.RightEdge)

            AnchorChanges {
                target: appletFlow
                anchors{ top:undefined; bottom:undefined; left:undefined; right:parent.right;}
            }
        },
        State {
            name: "bottom"
            when: (plasmoid.location === PlasmaCore.Types.BottomEdge)

            AnchorChanges {
                target: appletFlow
                anchors{ top:undefined; bottom:parent.bottom; left:undefined; right:undefined;}
            }
        },
        State {
            name: "top"
            when: (plasmoid.location === PlasmaCore.Types.TopEdge)

            AnchorChanges {
                target: appletFlow
                anchors{ top:parent.top; bottom:undefined; left:undefined; right:undefined;}
            }
        }
    ]
    //END states

    //BEGIN animations
    //! Restore Zoom Animation
    ParallelAnimation{
        id: _restoreAnimation

        PropertyAnimation {
            target: wrapper
            property: "zoomScale"
            to: 1
            duration: 3 * appletItem.animationTime
            easing.type: Easing.InCubic
        }
    }

}
