/*
    SPDX-FileCopyrightText: 2016 Smith AR <audoban@openmailbox.org>
    SPDX-FileCopyrightText: 2016 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Controls as QtControls
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.private.mpris as Mpris

import org.kde.latte.core as LatteCore
import org.kde.latte.private.tasks as LatteTasks

import org.kde.latte.abilities.items as AbilityItem

import "animations" as TaskAnimations

AbilityItem.BasicItem {
    id: taskItem
    visible: false
    objectName: "TaskItem"

    isHidden: !visible || isForcedHidden || !occupiesLayoutSlot
    // Completion can reveal a new row before the entrance animation sets
    // its initial zoom. Publish its slot only after that setup, so ListView
    // cannot first add a full-width slot and then collapse it.
    property bool initialTaskGeometryReady: false
    property bool waitingForLauncherPosition: tasksExtendedManager.launcherPositionIsPending(launcherUrl)
    // Keep the original delegate and group identity for wheel actions and
    // launcher moves. Only its ordinary layout slot follows the section.
    readonly property int movedWindowCount: {
        const section = root.minimizedWindows;
        const ids = model.WinIdList;
        return section && ids ? ids.filter(id => section.includesWindow([id])).length : 0;
    }
    readonly property bool movedToMinimizedSection: movedWindowCount > 0 && !hasShown
            && !root.minimizedWindows.hasLauncher(launcherUrl, launcherUrlWithIcon)
    clip: movedToMinimizedSection
    enabled: !movedToMinimizedSection
    occupiesLayoutSlot: !movedToMinimizedSection && taskItem.initialTaskGeometryReady && !waitingForLauncherPosition && !waitingForTaskRowReplacement && !checkingTaskRowReplacement

    // Keep the last settled separator gap until removal can determine whether
    // a replacement owns this slot. Ordinary removals release it when they start.
    keepSeparatorSpacingOnRemoval: previousModelIndex >= 0
                                   && (!inRemoveStage || taskRowReplacementSuccessor !== null)

    isHiddenSpacerForcedShow: taskItem.inAttentionBuiltinAnimation
    isHiddenSpacerAnimated: showWindowAnimation.running
                            || root.inActivityChange
                            || taskItem.inRemoveStage
                            || (taskItem.containsMouse && inAttentionBuiltinAnimation && taskItem.parabolicItem.zoom!==taskItem.abilities.parabolic.factor.zoom)

    isMonochromaticForcedContentItem: plasmoid.configuration.forceMonochromaticIcons
    monochromizedItem: taskIcon.monochromizedItem

    // modelLauncherUrl is set twice for new entries (insert then async
    // reposition via launchersToBeMovedTimer), resetting to empty midway.
    // launcherUrl retains the previous non-empty value across the reset.
    // Brand-new launcher-type delegates with no URL yet default to true
    // (thin) — if this turns out to be a regular task, the next binding
    // evaluation (same frame) sets it to the correct value with no visible
    // glitch.
    //
    // A window with no launcher identity (an app that ships no .desktop
    // file) must NEVER fall back to the thin separator placeholder: its
    // modelLauncherUrl stays empty for the whole lifetime of the task, so
    // the default would turn the window into a phantom separator that
    // cannot be removed (removeLauncher("") is a no-op).
    property bool _sepUrlReceived: false

    isSeparator: {
        var url = modelLauncherUrl;
        if (url === "") {
            if (_sepUrlReceived) {
                return taskItem.abilities.launchers.isSeparator(launcherUrl);
            }

            // No URL yet and never had one: keep the thin placeholder only
            // for launcher-type entries (async launcher resolution); a
            // window or startup item without launcher identity is a real
            // task and must render as such.
            return !isWindow && !isStartup;
        }
        _sepUrlReceived = true;
        return taskItem.abilities.launchers.isSeparator(url);
    }

    // Use itemIndex (always current) instead of lastValidIndex (stale after
    // drag reorder). Keep the pinned group's trailing separator visible
    // even with no unpinned windows. Fall back to lastValidIndex on removal.
    isSeparatorHidden: isSeparator
                       && !taskItem.abilities.launchers.isTrailingSeparator(taskItem.launcherUrl)
                       && ((itemIndex >= 0 ? itemIndex : lastValidIndex) > taskItem.abilities.indexer.lastVisibleItemIndex)
    isSeparatorInRealLength: isSeparator && root.dragSource

    containsMouse: taskMouseArea.containsMouse || parabolicAreaContainsMouse
    readonly property bool visualContainsMouse: hasParabolicTrackingArea
                                                ? (parabolicAreaDirectContainsMouse || parabolicAreaIsCurrent)
                                                : taskMouseArea.containsMouse
    readonly property string taskTooltipText: {
        // Keep tooltips focused on application identity (app name), not window title.
        // This matches dock-style behavior and avoids noisy dynamic titles.
        if (model && model.AppName) {
            const appNameText = String(model.AppName).trim();
            if (appNameText.length > 0) {
                return appNameText;
            }
        }

        if (!isWindow && model && model.display) {
            const displayText = String(model.display).trim();
            if (displayText.length > 0) {
                return displayText;
            }
        }

        if (launcherName && launcherName.length > 0) {
            return launcherName;
        }

        return "";
    }

    // Task tooltip contract:
    //  * Keep thinTooltipText empty so tasks do not also drive Latte's shared
    //    thin-tooltip dialog. The local ToolTip below follows this delegate as
    //    parabolic animation moves it; regular applets still use the dialog.
    //  * Inside Latte, abilities.thinTooltip.isEnabled is the authoritative
    //    titleTooltips state. The task plasmoid's configuration object can be
    //    undefined or stale across screen/view instances. Standalone Plasma
    //    has no Latte ability host, so it always retains the local fallback.
    //  * Use visualContainsMouse because the parabolic event area owns hover
    //    tracking. Keep preview, separator and empty-text guards synchronized.
    thinTooltipText: ""

    readonly property bool thinTooltipActive: abilities && abilities.thinTooltip && abilities.thinTooltip.isEnabled

    //! Inside Latte the ability controls visibility; outside Latte this is the
    //! only task tooltip implementation available.
    readonly property bool fallbackTooltipEnabled: !root.inLatteDockEnvironment || thinTooltipActive

    readonly property string fallbackTooltipText: {
        if (taskTooltipText && taskTooltipText.length > 0) {
            return taskTooltipText;
        }

        if (model && model.GenericName) {
            const genericNameText = String(model.GenericName).trim();
            if (genericNameText.length > 0) {
                return genericNameText;
            }
        }

        return "";
    }

    readonly property bool fallbackTooltipShouldShow: fallbackTooltipEnabled
                                                     && !root.inEditMode
                                                     && !root.contextMenu
                                                     && taskItem.visualContainsMouse
                                                     && !taskItem.isSeparator
                                                     && fallbackTooltipText.length > 0
                                                     && !windowsPreviewDlg.visible
                                                     && !root.isolatedPreview.visible

    QtControls.ToolTip {
        id: fallbackTooltip

        parent: taskItem
        visible: fallbackTooltipShouldShow
        delay: 120
        timeout: -1
        text: fallbackTooltipText
    }

    // Do not replace this local object with QtControls.ToolTip.visible attached
    // properties. Attached tooltips share a window-level singleton: disabling
    // titleTooltips then leaves the last displayed task tooltip mapped. Closing
    // this owned instance also cancels its pending 120 ms delayed show.
    Connections {
        target: abilities && abilities.thinTooltip ? abilities.thinTooltip : null
        function onIsEnabledChanged() {
            if (!thinTooltipActive) {
                fallbackTooltip.close();
            }
        }
    }

    preserveIndicatorInInitialPosition: inBouncingAnimation || inAttentionBuiltinAnimation || inNewWindowBuiltinAnimation

    // Allow parabolic zoom to track mouse distance continuously during
    // launcher bounce animation so the icon size stays reactive to pointer
    // position instead of freezing at the pre-click zoom level.
    parabolicItem.isParabolicEventBlocked: ((root.dragSource !== null) && (root.dragSource === taskItem))
                                           || !taskItem.abilities.myView.isShownFully
    parabolicItem.isUpdatingOnlySpacers: inAttentionBuiltinAnimation

    property alias hoverEnabled: taskMouseArea.hoverEnabled
    property alias pressed: taskMouseArea.pressed

    property bool delayingRemove: ListView.delayRemove
    //states that exist in windows in a Group of windows
    property bool hasActive: isActive
    property bool hasMinimized: (IsGroupParent === true) ? subWindows.hasMinimized : isMinimized
    property bool hasShown: (IsGroupParent === true) ? subWindows.hasShown : !isMinimized && isWindow
    property int activeWindowIndex: (IsGroupParent === true) ? subWindows.activeWindowIndex : (isActive ? 0 : -1)
    property var windowsMinimizedList: (IsGroupParent === true) ? subWindows.windowsMinimizedList : [isMinimized]
    property bool inAttention: isDemandingAttention && plasmoid.status === PlasmaCore.Types.NeedsAttentionStatus ? true : false

    /*animations flags*/
    property bool inAnimation: true
    property bool inAddRemoveAnimation: true
    property bool inAttentionBuiltinAnimation: false
    property bool inBlockingAnimation: false
    property bool inBouncingAnimation: false
    property bool inNewWindowBuiltinAnimation: false
    property bool inPopup: false
    property bool inRemoveStage: false

    property bool isLauncherBuiltinAnimationRunning: false
    property bool isLauncherAnimationRunning: isLauncherBuiltinAnimationRunning
                                              || (taskItem.abilities.indicators.info.providesTaskLauncherAnimation && isIndicatorTaskLauncherAnimationRunning)

    //! after clicking to show/hide preview enter events are triggered even though the should not
    property bool showPreviewsIsBlockedFromReleaseEvent: false

    property bool isAbleToShowPreview: true
    property bool isActive: (IsActive === true) ? true : false
    property bool isDemandingAttention: (IsDemandingAttention === true) ? true : false
    property bool isDragged: false
    property bool isGroupable: (IsGroupable === true) ? true : false
    property bool isGroupParent: (IsGroupParent === true) ? true : false
    property bool isForcedHidden: false
    property bool isLauncher: (IsLauncher === true) ? true : false
    property Item taskRowReplacementSuccessor: null
    property Item pendingTaskRowReplacementOutgoing: null
    property bool waitingForTaskRowReplacement: false
    property bool checkingTaskRowReplacement: false
    property int previousModelIndex: -1
    property bool hasShownLauncher:  (taskItem.abilities.launchers.inCurrentActivity(taskItem.launcherUrl)
                                      || taskItem.abilities.launchers.inCurrentActivity(taskItem.launcherUrlWithIcon))
                                     && !root.inActivityChange /*update trigger when changing current activity*/
    property bool isMinimized: (IsMinimized === true) ? true : false
    property bool isStartup: (IsStartup === true) ? true : false
    property bool isWindow: (IsWindow === true) ? true : false

    property bool canPublishGeometries: (isWindow || isStartup || isGroupParent) && visible && width>=taskItem.abilities.metrics.iconSize && height>=taskItem.abilities.metrics.iconSize
                                        && !taskItem.delayingRemove
                                        && (taskItem.parabolicItem.zoom===1 || taskItem.parabolicItem.zoom===taskItem.abilities.parabolic.factor.zoom) //don't publish during zoom animation

    property bool hoveredFromDragging: (mouseHandler.hoveredItem === taskItem) || (mouseHandler.ignoredItem === taskItem)

    property bool wheelIsBlocked: false
    property bool hasAddedWaitingLauncher: false

    property int badgeIndicator: 0 //it is used from external apps
    property int lastButtonClicked: -1;
    property int pressX: -1
    property int pressY: -1
    property int resistanceDelay: 600
    property int dragRequestToken: 0
    property int windowsCount: subWindows.windowsCount
    property int windowsMinimizedCount: subWindows.windowsMinimized

    property string activity: tasksModel.activity

    readonly property var m: model
    readonly property int pid: model && model.AppPid ? model.AppPid : -1
    readonly property string appId: model && model.AppId ? model.AppId : ""
    readonly property string appName: model && model.AppName ? model.AppName : ""

    property string modelLauncherUrl: (LauncherUrlWithoutIcon && LauncherUrlWithoutIcon !== null) ? LauncherUrlWithoutIcon : ""
    property string modelLauncherUrlWithIcon: (LauncherUrl && LauncherUrl !== null) ? LauncherUrl : ""
    property string launcherUrl: ""
    property string launcherUrlWithIcon: ""
    property string launcherName: ""

    readonly property alias hoveredTimer: taskMouseArea.hoveredTimer
    readonly property alias mouseArea: taskMouseArea
    readonly property alias subWindows: subWindows

    readonly property alias showWindowAnimation: _showWindowAnimation

    //! Indicator Properties
    indicator.isTask: true
    indicator.isLauncher: taskItem.isLauncher || root.disableAllWindowsFunctionality
    indicator.isStartup: !root.disableAllWindowsFunctionality && taskItem.isStartup
    indicator.isWindow: !root.disableAllWindowsFunctionality && taskItem.isWindow

    indicator.isActive: !root.disableAllWindowsFunctionality && (taskItem.hasActive
                                                                 || (root.showPreviews
                                                                     && (taskItem.isWindow || taskItem.isGroupParent)
                                                                     && windowsPreviewDlg.activeItem
                                                                     && (windowsPreviewDlg.activeItem === taskItem)) )

    indicator.isGroup: !root.disableAllWindowsFunctionality && taskItem.isGroupParent
                       && (taskItem.movedWindowCount === 0 || taskItem.windowsCount - taskItem.movedWindowCount > 1)
    indicator.isHovered: taskItem.visualContainsMouse
                         || (windowsPreviewDlg.containsMouse && toolTipDelegate
                             && (toolTipDelegate.parentTask === taskItem))
    indicator.isMinimized: !root.disableAllWindowsFunctionality && taskItem.isMinimized && taskItem.movedWindowCount === 0
    indicator.isPressed: taskItem.pressed && taskItem.visualContainsMouse
    indicator.inAttention: !root.disableAllWindowsFunctionality && taskItem.inAttention
    indicator.inRemoving: taskItem.inRemoveStage

    indicator.isSquare: true

    indicator.hasActive: !root.disableAllWindowsFunctionality && taskItem.hasActive
    indicator.hasMinimized: !root.disableAllWindowsFunctionality && taskItem.hasMinimized
                            && (taskItem.movedWindowCount === 0 || taskItem.windowsMinimizedCount > taskItem.movedWindowCount)
    indicator.hasShown: !root.disableAllWindowsFunctionality && taskItem.hasShown
    indicator.windowsCount: !root.disableAllWindowsFunctionality ? Math.max(0, taskItem.windowsCount - taskItem.movedWindowCount) : 0
    indicator.windowsMinimizedCount: !root.disableAllWindowsFunctionality ? Math.max(0, taskItem.windowsMinimizedCount - taskItem.movedWindowCount) : 0
    indicator.activeWindowIndex: {
        if (root.disableAllWindowsFunctionality)
            return -1;
        if (root.minimizedWindows && taskItem.movedWindowCount > 0)
            return root.minimizedWindows.ordinaryActiveWindowIndex(taskItem.activeWindowIndex, taskItem.windowsMinimizedList);
        return taskItem.activeWindowIndex;
    }
    indicator.windowsMinimizedList: !root.disableAllWindowsFunctionality ? (taskItem.movedWindowCount > 0 ? taskItem.windowsMinimizedList.filter(minimized => !minimized)
                                                        : taskItem.windowsMinimizedList) : []

    indicator.scaleFactor: taskItem.parabolicItem.zoom
    indicator.panelOpacity: taskItem.abilities.myView.backgroundOpacity
    indicator.shadowColor: taskItem.abilities.myView.itemShadow.shadowSolidColor

    indicator.progressVisible: taskIcon.progressVisible /*since 0.9.2*/
    indicator.progress: taskIcon.progress /*since 0.9.2*/

    indicator.palette: taskItem.abilities.myView.palette

    indicator.iconBackgroundColor: taskIcon.backgroundColor
    indicator.iconGlowColor: taskIcon.glowColor
    //! Indicator Properties

    onModelLauncherUrlChanged: {
        if (modelLauncherUrl !== ""){
            launcherUrl = modelLauncherUrl;

            //!extract the launcherName if possible
            var nameStarts = launcherUrl.lastIndexOf("/");
            if (nameStarts === -1){
                nameStarts = launcherUrl.lastIndexOf(":");
            }

            var nameEnds = launcherUrl.lastIndexOf(".desktop");

            if (nameStarts!==-1 && nameEnds!==-1 && nameStarts<nameEnds) {
                launcherName = launcherUrl.substring(nameStarts+1,nameEnds);
            }
        }

        // isSeparator is now a binding to modelLauncherUrl — no
        // imperative assignment needed here.
    }

    onModelLauncherUrlWithIconChanged: {
        if (modelLauncherUrlWithIcon !== ""){
            launcherUrlWithIcon = modelLauncherUrlWithIcon;
        }
    }

    onHoveredFromDraggingChanged: {
        if (hoveredFromDragging) {
            scrollableList.autoScrollFor(taskItem, true);
        }
    }

    ////// Audio streams //////
    property Item audioStreamOverlay
    property var audioStreams: []
    property QtObject audioPlayer: null
    readonly property bool hasAudioStream: audioPlayback.hasStreams
    readonly property bool playingAudio: audioPlayback.playing
    readonly property bool muted: audioPlayback.muted
    AudioPlaybackState {
        id: audioPlayback
        streams: taskItem.audioStreams
        enabled: !taskItem.isSeparator
        playerPlaying: taskItem.audioPlayer && taskItem.audioPlayer.playbackStatus === Mpris.PlaybackStatus.Playing
        playerPaused: taskItem.audioPlayer && (taskItem.audioPlayer.playbackStatus === Mpris.PlaybackStatus.Paused
                                              || taskItem.audioPlayer.playbackStatus === Mpris.PlaybackStatus.Stopped)
    }
    function updateAudioPlayer() {
        audioPlayer = mpris2Source ? mpris2Source.playerForLauncherUrl(taskItem.launcherUrl, Math.max(0, taskItem.pid)) : null;
    }
    Connections {
        target: mpris2Source
        function onRowsInserted() { taskItem.updateAudioPlayer(); }
        function onRowsRemoved() { taskItem.updateAudioPlayer(); }
        function onModelReset() { taskItem.updateAudioPlayer(); }
        function onDataChanged() { taskItem.updateAudioPlayer(); }
    }

    readonly property int volume: {
        if (!hasAudioStream){
            return 0;
        }

        var maxVolume = 0;
        for (var i=0; i<audioStreams.length; ++i){
            if (audioStreams[i].volume > maxVolume)
                maxVolume = audioStreams[i].volume;
        }

        return maxVolume;
    }

    //! Content Item
    contentItem: TaskIcon{
        id:taskIcon
        iconSize: taskItem.abilities.metrics.iconSize
        zoom: taskItem.abilities.parabolic.factor.zoom
        maxZoom: taskItem.abilities.parabolic.factor.maxZoom
        z: 1
    }
    //////

    property QtObject contextMenu: null

    signal checkWindowsStates();

    SubWindows{
        id: subWindows

        property int previousCount: 0

        onWindowsCountChanged: {
            if (root.disableAllWindowsFunctionality) {
                return;
            }

            if ((windowsCount >= 2)
                    && (windowsCount > previousCount)
                    && !(taskItem.containsMouse)
                    && !root.dragSource ){
                taskItem.taskGroupedWindowAdded();
            } else if ((windowsCount >= 1)
                       && (windowsCount < previousCount)
                       && !root.dragSource
                       && !taskItem.delayingRemove){
                //sometimes this is triggered in dragging with no reason
                taskItem.taskGroupedWindowRemoved();
            }

            if (windowsCount>=1) {
                taskItem.slotPublishGeometries();
            }

            //! workaround in order to update correctly the previousCount
            //! windowsCount can not return to zero because is such case
            //! the window task is removed and the launcher is added from
            //! libtaskmanager
            if (windowsCount>=1) {
                previousCount = windowsCount;
            }
        }
    }

    TaskMouseArea {
        id: taskMouseArea
    }

    Timer {
        id: publishGeometryTimer
        interval: 800
        repeat: false

        onTriggered: {
            slotPublishGeometries();

            if (taskItem.abilities.debug.timersEnabled) {
                console.log("plasmoid timer: publishGeometryTimer called...");
            }
        }
    }

    onAppNameChanged: updateAudioStreams()
    onAppIdChanged: updateAudioStreams()
    onLauncherNameChanged: updateAudioStreams()
    onPidChanged: { updateAudioStreams(); updateAudioPlayer(); }
    onIsWindowChanged: updateAudioStreams()
    onIsGroupParentChanged: updateAudioStreams()

    onCanPublishGeometriesChanged: {
        if (canPublishGeometries) {
            slotPublishGeometries();
            publishGeometryTimer.start();
        }
    }

    onItemIndexChanged: {
        if (itemIndex>=0) {
            previousModelIndex = itemIndex;
            lastValidTimer.start();

            // A ListView removal can be cancelled by a same-row model update.
            // Release only the exact successor held by this delegate; the new
            // row then resumes its own ShowWindowAnimation.
            if (taskRowReplacementSuccessor && tasksExtendedManager) {
                var successor = taskRowReplacementSuccessor;
                tasksExtendedManager.releaseTaskRowReplacement(successor, taskItem);
            }
        }
    }

    onIsDraggedChanged: {
        if (isDragged){
            const requestToken = ++dragRequestToken;
            taskItem.contentItem.monochromizedItem.grabToImage((result) => {
                // grabToImage is async; ignore stale callbacks after drag ended.
                if (!taskItem.isDragged || requestToken !== dragRequestToken) {
                    return;
                }

                root.dragSource = taskItem;
                dragHelper.Drag.imageSource = result.url;
                dragHelper.Drag.mimeData = backend.generateMimeData(model.MimeType, model.MimeData, model.LauncherUrlWithoutIcon);
                dragHelper.Drag.active = true;
            });
        } else {
            dragRequestToken++;
            dragHelper.Drag.active = false;
            dragHelper.Drag.imageSource = "";
            pressX = -1;
            pressY = -1;
        }
    }

    onIsMinimizedChanged: {
        checkWindowsStates();
    }

    onIsActiveChanged: {
        checkWindowsStates();
        if (isActive) {
            // The model's confirmed active state is authoritative after wheel
            // cycling or minimization changes focus asynchronously. Reveal it
            // independently of manual/edge scrolling settings; focusOn gates
            // this on the scrolling master switch and actual overflow.
            scrollableList.focusOn(taskItem);
        }
    }

    onIsSeparatorChanged: {
        if (isSeparator) {
            if (tasksExtendedManager.isLauncherToBeMoved(launcherUrl) && itemIndex>=0) {
                tasksExtendedManager.moveLauncherToCorrectPos(launcherUrl, itemIndex);
            }
        }
    }

    onLauncherUrlChanged: { updateBadge(); updateAudioPlayer(); }

    onShortcutRequestedActivate: {
        if (taskItem.isGroupParent) {
            taskItem.activateNextTask();
        } else {
            taskItem.activateTask();
        }
    }

    onShortcutRequestedNewInstance: {
        tasksModel.requestNewInstance(taskItem.modelIndex());
    }

    ////// End of Values Changes and Signals /////


    //! A timer is needed in order to handle also touchpads that probably
    //! send too many signals very fast. This way the signals per sec are limited.
    //! The user needs to have a steady normal scroll in order to not
    //! notice a annoying delay
    Timer{
        id: scrollDelayer

        interval: 400

        onTriggered: taskItem.wheelIsBlocked = false;
    }

    ///////////////// End Of Mouse Area Events ///////////////////

    ///// Handlers for Signals /////
    function animationStarted(){
        inAnimation = true;
    }

    function animationEnded(){
        inAnimation = false;
    }

    function handlerDraggingFinished(){
        isDragged = false;
    }
    ///// End of Handlers //////



    ///// Helper functions /////
    function activateNextTask() {
        subWindows.activateNextTask();
    }

    function activateLauncher() {
        if (LatteCore.WindowSystem.compositingActive) {
            taskItem.taskLauncherActivated();
            hasAddedWaitingLauncher = true;
            tasksExtendedManager.addWaitingLauncher(taskItem.launcherUrl);
        }

        if (root.disableAllWindowsFunctionality) {
            tasksModel.requestNewInstance(modelIndex());
        } else {
            tasksModel.requestActivate(modelIndex());
        }
    }

    // Present Windows is a KWin effect, independent of our disabled thumbnail
    // preview path. Own the asynchronous request in this delegate so removal
    // cannot activate another task through a stale completion callback.
    LatteTasks.WindowViewBackend {
        id: windowViewBackend
        onFinished: (presented) => {
            if (!presented) {
                taskItem.activateTask();
            }
        }
    }

    function presentWindows() {
        if (!isGroupParent || isLauncher || root.disableAllWindowsFunctionality) {
            activateTask();
            return;
        }
        var ids = subWindows.presentableWindowIds();
        if (ids.length < 2) {
            activateTask();
            return;
        }
        windowViewBackend.presentWindows(ids);
    }

    function activateTask() {
        if( taskItem.isLauncher || root.disableAllWindowsFunctionality){
            activateLauncher();
        } else{
            if (model.IsGroupParent) {
                // Ordinary activation and failed Present Windows requests cycle
                // through real windows. Keep phantom filtering here (e.g.
                // ghostty's headless daemon), even when WindowView is unavailable.
                subWindows.activateNextTask();
            } else {
                if (windowsPreviewDlg.visible) {
                    forceHidePreview(8.3);
                }

                if (isMinimized) {
                    var i = modelIndex();
                    tasksModel.requestToggleMinimized(i);
                    tasksModel.requestActivate(i);
                } else if (isActive) {
                    tasksModel.requestToggleMinimized(modelIndex());
                } else {
                    tasksModel.requestActivate(modelIndex());
                }
            }
        }
    }

    function forceHidePreview(debugtext) {
        showPreviewsIsBlockedFromReleaseEvent = true;
        hoveredTimer.stop();

        root.forcePreviewsHiding(debugtext);
    }

    // Highlighting must use the same visual hover owner as isolated previews.
    // The inner MouseArea can exit while the enlarged icon still owns hover.
    readonly property bool highlightHoverActive: visualContainsMouse && root.highlightWindows
        && !isLauncher && !isSeparator && !isStartup && !root.contextMenu
        && !root.inEditMode && !root.disableAllWindowsFunctionality
    property var highlightedHoverIds: []

    onHighlightHoverActiveChanged: {
        if (highlightHoverActive) {
            highlightHoverDelay.restart();
        } else {
            highlightHoverDelay.stop();
            if (highlightedHoverIds.length > 0) {
                root.windowsHovered(highlightedHoverIds, false);
                highlightedHoverIds = [];
            }
        }
    }

    Timer {
        id: highlightHoverDelay
        interval: Math.min(250, Math.max(150, plasmoid.configuration.previewsDelay))
        onTriggered: {
            if (taskItem.highlightHoverActive) {
                taskItem.highlightedHoverIds = taskItem.isGroupParent
                    ? subWindows.presentableWindowIds() : model.WinIdList;
                root.windowsHovered(taskItem.highlightedHoverIds, true);
            }
        }
    }

    // Visual hover is authoritative during parabolic zoom; the ordinary
    // MouseArea can lose ownership while the enlarged icon is still hovered.
    onVisualContainsMouseChanged: {
        if (visualContainsMouse && root.isolatedPreviewsEnabled && itemIndex >= 0 && !inRemoveStage && !isLauncher && !isSeparator) {
            if (root.isolatedPreviewTask && root.isolatedPreviewTask !== taskItem) {
                // A preview is already on screen for another task: move it to
                // this one immediately instead of waiting out the show delay
                // and tearing the surface down. This is what makes the preview
                // follow icon switching like a tooltip.
                root.isolatedPreviewTask = taskItem;
                taskItem.updateIsolatedPreview();
            } else {
                isolatedPreviewDelay.restart();
            }
        } else {
            isolatedPreviewDelay.stop();
        }
    }
    Timer {
        id: isolatedPreviewDelay
        // Keep isolated previews responsive like a tooltip instead of the legacy in-process scene.
        interval: Math.min(250, Math.max(150, plasmoid.configuration.previewsDelay))
        onTriggered: {
            if (taskItem.visualContainsMouse && root.isolatedPreviewsEnabled && taskItem.itemIndex >= 0 && !taskItem.inRemoveStage
                    && !root.contextMenu && !root.inEditMode && !root.disableAllWindowsFunctionality) {
                root.isolatedPreviewTask = taskItem;
                taskItem.updateIsolatedPreview();
            }
        }
    }
    // The icon's live global rectangle. tooltipVisualParent is the same anchor
    // the thin tooltip uses, so its mapToGlobal reflects the parabolic zoom
    // transform (position and size) as the icon animates.
    function isolatedPreviewAnchor() {
        var anchor = tooltipVisualParent;
        if (!anchor) {
            return null;
        }
        var position = anchor.mapToGlobal(0, 0);
        return Qt.rect(position.x, position.y, anchor.width, anchor.height);
    }
    function updateIsolatedPreview() {
        var windows = isGroupParent ? subWindows.previewWindows() : [];
        if (!isGroupParent && !root.minimizedWindows?.includesWindow(model.WinIdList)
                && model.WinIdList && model.WinIdList.length > 0) {
            windows.push({uuid: String(model.WinIdList[0]), appName: String(model.AppName || appName || ""),
                title: String(model.display || appName),
                launcherUrl: String(model.LauncherUrlWithoutIcon || model.LauncherUrl || launcherUrl || ""),
                appPid: Number(model.AppPid || 0), minimized: isMinimized});
        }
        var anchor = isolatedPreviewAnchor();
        if (!anchor) {
            return;
        }
        root.isolatedPreview.show(windows, anchor, root.location);
    }
    function moveIsolatedPreview() {
        var anchor = isolatedPreviewAnchor();
        if (!anchor) {
            return;
        }
        root.isolatedPreview.move(anchor, root.location);
    }
    function activatePreviewUuid(uuid) {
        if (isGroupParent) {
            subWindows.activatePreviewUuid(uuid);
        } else if (model.WinIdList && String(model.WinIdList[0]) === uuid) {
            // Activate without toggling the already active window to minimized.
            if (isMinimized) {
                tasksModel.requestToggleMinimized(modelIndex());
            }
            tasksModel.requestActivate(modelIndex());
        }
    }

    function closePreviewUuid(uuid) {
        if (isGroupParent) {
            subWindows.closePreviewUuid(uuid);
        } else if (model.WinIdList && String(model.WinIdList[0]) === uuid) {
            tasksModel.requestClose(modelIndex());
        }
    }

    function showPreviewWindow() {
        // Window-preview thumbnails are broken on Plasma 6 / Wayland: the
        // legacy WindowThumbnail can't accept QString UUIDs, the PipeWire
        // path is slow, leaks "No QSGTexture provided from updateSampledImage()"
        // warnings, and the dock crashes under DodgeActive's configure cycle.
        // Until upstream PipeWireSourceItem behavior stabilizes here, suppress
        // the preview popup entirely. The thin tooltip (app name) still works
        // and is enough.
        return;
    }

    function hidePreviewWindow() {
        if(windowsPreviewDlg.activeItem === taskItem){
            windowsPreviewDlg.hide("14.1");
        }
    }

    function preparePreviewWindow(hideClose){
        if (!toolTipDelegate) {
            return;
        }

        windowsPreviewDlg.visualParent = tooltipVisualParent;
        toolTipDelegate.parentTask = taskItem;
        toolTipDelegate.rootIndex = tasksModel.makeModelIndex(itemIndex, -1);

        toolTipDelegate.hideCloseButtons = hideClose;

        toolTipDelegate.appName = Qt.binding(function() {
            return model.AppName;
        });

        if (!isLauncher) {
            toolTipDelegate.pidParent = Qt.binding(function() {
                return model.AppPid;
            });
        } else {
            toolTipDelegate.pidParent = -1;
        }

        toolTipDelegate.windows = Qt.binding(function() {
            return model.WinIdList;
        });
        toolTipDelegate.isGroup = Qt.binding(function() {
            return model.IsGroupParent == true;
        });
        toolTipDelegate.icon = Qt.binding(function() {
            const _iconThemeVersion = LatteCore.Environment.iconThemeVersion;
            return LatteCore.Environment.iconSourceForTheme(model.decoration);
        });
        toolTipDelegate.launcherUrl = Qt.binding(function() {
            return model.LauncherUrlWithoutIcon;
        });
        toolTipDelegate.isLauncher = Qt.binding(function() {
            return model.IsLauncher == true;
        });
        toolTipDelegate.isMinimizedParent = Qt.binding(function() {
            return model.IsMinimized == true;
        });
        toolTipDelegate.displayParent = Qt.binding(function() {
            return model.display;
        });
        toolTipDelegate.genericName = Qt.binding(function() {
            return model.GenericName;
        });
        toolTipDelegate.virtualDesktopParent = Qt.binding(function() {
            return (model.VirtualDesktops !== undefined && model.VirtualDesktops.length > 0) ? model.VirtualDesktops : [0];
        });
        toolTipDelegate.isOnAllVirtualDesktopsParent = Qt.binding(function() {
            return model.IsOnAllVirtualDesktops == true;
        });
        toolTipDelegate.activitiesParent = Qt.binding(function() {
            return model.Activities;
        });
    }

    ///window previews///
    function generateSubText(task) {
        var subTextEntries = new Array();

        if (!plasmoid.configuration.showOnlyCurrentDesktop
                && virtualDesktopInfo.numberOfDesktops > 1
                && model.IsOnAllVirtualDesktops !== true
                && model.VirtualDesktop != -1
                && model.VirtualDesktop != undefined) {
            subTextEntries.push(i18n("On %1", virtualDesktopInfo.desktopNames[model.VirtualDesktop - 1]));
        }

        if (model.Activities == undefined) {
            return subTextEntries.join("\n");
        }

        if (model.Activities.length == 0 && activityInfo.numberOfRunningActivities > 1) {
            subTextEntries.push(i18nc("Which virtual desktop a window is currently on",
                                      "Available on all activities"));
        } else if (model.Activities.length > 0) {
            var activityNames = new Array();

            for (var i = 0; i < model.Activities.length; i++) {
                var activity = model.Activities[i];

                if (plasmoid.configuration.showOnlyCurrentActivity) {
                    if (activity != activityInfo.currentActivity) {
                        activityNames.push(activityInfo.activityName(model.Activities[i]));
                    }
                } else if (activity != activityInfo.currentActivity) {
                    activityNames.push(activityInfo.activityName(model.Activities[i]));
                }
            }

            if (plasmoid.configuration.showOnlyCurrentActivity) {
                if (activityNames.length > 0) {
                    subTextEntries.push(i18nc("Activities a window is currently on (apart from the current one)",
                                              "Also available on %1", activityNames.join(", ")));
                }
            } else if (activityNames.length > 0) {
                subTextEntries.push(i18nc("Which activities a window is currently on",
                                          "Available on %1", activityNames.join(", ")));
            }
        }

        return subTextEntries.join("\n");
    }
    ///window previews////

    function modelIndex(){
        return tasksModel.makeModelIndex(index);
    }

    function showContextMenu(args) {
        if (isSeparator && !root.inEditMode)
            return;

        if (!root.contextMenu) {
            contextMenu = root.createContextMenu(taskItem, modelIndex(), args);
            if (contextMenu && contextMenu.show) {
                contextMenu.show();
            } else {
                root.contextMenu = null;
            }
        } else {
            //! make sure that context menu isn't deleted multiple times and creates a crash
            //! bug case: 397635
            var cMenu = root.contextMenu;
            root.contextMenu = null;
            cMenu.destroy();
        }
    }

    function modifierAccepted(mouse){
        if (mouse.modifiers & root.modifierQt){
            if ((mouse.button === Qt.LeftButton && root.modifierClick === LatteTasks.types.LeftClick)
                    || (mouse.button === Qt.MiddleButton && root.modifierClick === LatteTasks.types.MiddleClick)
                    || (mouse.button === Qt.RightButton && root.modifierClick === LatteTasks.types.RightClick))
                return true;
        }

        return false;
    }

    function setBlockingAnimation(value){
        inBlockingAnimation = value;
    }

    function slotShowPreviewForTasks(group) {
        // Same rationale as showPreviewWindow(): suppressed while the
        // Plasma 6 / Wayland thumbnail story is unstable.
        return;
    }

    function slotPublishGeometries() {
        //! this way we make sure that layouts that are in different activities that the current layout
        //! don't publish their geometries
        if ( canPublishGeometries && (!taskItem.abilities.myView.isReady || (taskItem.abilities.myView.isReady && taskItem.abilities.myView.inCurrentLayout()))) {
            var globalChoords = backend.globalRect(taskItem.parabolicItem.contentItemContainer);
            var limits = backend.globalRect(scrollableList);

            //! Limit the published geometries boundaries at scrolling area boundaries
            var adjX = Math.min(limits.x+limits.width, Math.max(limits.x, globalChoords.x));
            var adjY = Math.min(limits.y+limits.height, Math.max(limits.y, globalChoords.y));

            var length = taskItem.abilities.metrics.iconSize * taskItem.parabolicItem.zoom;
            var thickness = length;

            //! Magic Lamp effect doesn't like coordinates outside the screen and
            //! width,heights of zero value... So we now normalize the geometries
            //! sent in order to avoid such circumstances
            if (root.vertical) {
                if (adjY !== globalChoords.y) {
                    if (((globalChoords.y+globalChoords.height) < limits.y) || (globalChoords.y)>(limits.y+limits.height)) {
                        //! totally out of boundaries
                        length = 4;
                    } else {
                        //! semi-part out of boundaries
                        length = Math.max(4, Math.abs(adjY - globalChoords.y));
                    }

                    globalChoords.height = length;
                }
            } else {
                if (adjX !== globalChoords.x) {
                    if (((globalChoords.x+globalChoords.width) < limits.x) || (globalChoords.x)>(limits.x+limits.width)) {
                        //! totally out of boundaries
                        length = 4;
                    } else {
                        //! semi-part out of boundaries
                        length = Math.max(4, Math.abs(adjX - globalChoords.x));
                    }

                    globalChoords.width = length;
                }
            }

            globalChoords.x = adjX;
            globalChoords.y = adjY;

            if (taskItem.abilities.myView.isHidden) {
                if (root.location === PlasmaCore.Types.BottomEdge) {
                    globalChoords.y = taskItem.abilities.myView.screenGeometry.y + taskItem.abilities.myView.screenGeometry.height-1;
                    globalChoords.height = 1;
                } else if (root.location === PlasmaCore.Types.TopEdge) {
                    globalChoords.y = taskItem.abilities.myView.screenGeometry.y+1;
                    globalChoords.height = 1;
                } else if (root.location === PlasmaCore.Types.LeftEdge) {
                    globalChoords.x = taskItem.abilities.myView.screenGeometry.x+1;
                    globalChoords.width = 1;
                } else if (root.location === PlasmaCore.Types.RightEdge) {
                    globalChoords.x = taskItem.abilities.myView.screenGeometry.x + taskItem.abilities.myView.screenGeometry.width - 1;
                    globalChoords.width = 1;
                }
            }

            if (movedWindowCount === 0) {
                tasksModel.publishDelegateGeometry(taskItem.modelIndex(), globalChoords, taskItem);
            } else if (isGroupParent) {
                subWindows.publishOrdinaryGeometries(globalChoords);
            }
        }
    }

    function slotWaitingLauncherRemoved(launch) {
        if ((isWindow || isStartup || isLauncher) && !visible && launch === launcherUrl) {
            if (!taskItem.abilities.indicators.info.providesTaskLauncherAnimation) {
                //! this is needed only from in-built launcher animation to restore zoom smoothly
                taskItem.parabolicItem.zoom = 1;
            }
            visible = true;
        }
    }

    function holdForTaskRowReplacement() {
        var outgoing = root.outgoingTaskRowReplacement(taskItem);
        if (!outgoing) {
            return;
        }

        tasksExtendedManager.holdTaskRowForReplacement(taskItem, outgoing);
    }

    function scheduleTaskRowReplacementAnimation() {
        taskRowReplacementShowTimer.restart();
    }

    function resumeTaskRowReplacementAnimation(replacesRow) {
        if (!waitingForTaskRowReplacement && itemIndex >= 0) {
            showWindowAnimation.showWindow(replacesRow);
        }
    }

    function releaseTaskRowReplacementAtRemovalEnd() {
        if (taskRowReplacementSuccessor && tasksExtendedManager) {
            taskRowReplacementSuccessor.inheritSeparatorSpacing(taskItem);
            tasksExtendedManager.releaseTaskRowReplacement(taskRowReplacementSuccessor, taskItem, true);
        }
    }


    function updateAudioStreams() {
        // Clear before the loader destroys stream objects; signal ordering can
        // leave its previous item alive briefly after the badge option turns off.
        if (!root.showAudioBadge || root.dragSource !== null) {
            audioStreams = [];
            return;
        }

        var pa = pulseAudio.item;
        if (!pa) {
            audioStreams = [];
            return;
        }

        // Matching is resolved against all running task identities. A shared
        // browser process or name alone must not grant unrelated PWAs audio controls.
        var streams = (taskItem.isWindow || taskItem.isGroupParent)
                ? pa.streamsForTask(taskItem.appId, taskItem.launcherName, taskItem.appName, taskItem.pid) : [];

        // fix a binding loop concerning audiostreams, the audiostreams
        // should be updated only when they have changed
        var changed = false;

        if (streams.length !== audioStreams.length) {
            changed = true;
        } else {
            for(var i=0; i<streams.length; ++i) {
                if (streams[i] !== audioStreams[i]) {
                    changed = true;
                    break;
                }
            }
        }

        if (changed) {
            taskItem.audioStreams = streams;
        }
    }

    function onLauncherChanged(launcher) {
        if ((root.showWindowsOnlyFromLaunchers || root.disableAllWindowsFunctionality) && launcher === launcherUrl) {
            updateVisibilityBasedOnLaunchers()
        }
    }

    function updateVisibilityBasedOnLaunchers(){
        var launcherExists = !(((tasksModel.launcherPosition(taskItem.launcherUrl) == -1)
                                && (tasksModel.launcherPosition(taskItem.launcherUrlWithIcon) == -1) )
                               || !taskItem.abilities.launchers.inCurrentActivity(taskItem.launcherUrl));

        if (root.showWindowsOnlyFromLaunchers || root.disableAllWindowsFunctionality) {
            var hideWindow =  !launcherExists && (taskItem.isWindow || root.disableAllWindowsFunctionality);

            if (hideWindow) {
                isForcedHidden = true;
                taskRealRemovalAnimation.start();
            } else if (launcherExists && taskItem.isWindow && !taskItem.isVisible) {
                showWindowAnimation.showWindow();
                isForcedHidden = false;
            }
        } else {
            var showWindow =  !launcherExists && taskItem.isWindow;

            if (showWindow) {
                showWindowAnimation.showWindow();
                isForcedHidden = false;
            }
        }
    }

    function toggleMuted() {
        if (muted) {
            taskItem.audioStreams.forEach(function (item) { item.unmute(); });
        } else {
            taskItem.audioStreams.forEach(function (item) { item.mute(); });
        }
    }

    function increaseVolume() {
        taskItem.audioStreams.forEach(function (item) { item.increaseVolume(); });
    }

    function decreaseVolume() {
        taskItem.audioStreams.forEach(function (item) { item.decreaseVolume(); });
    }

    function updateBadge() {
        var badger = root.getBadger(launcherUrl);

        if (badger) {
            badgeIndicator = parseInt(badger.value);
        } else {
            badgeIndicator = 0;
        }
    }

    Connections {
        target: pulseAudio.item
        ignoreUnknownSignals: true // Plasma-PA might not be available
        function onStreamsChanged() { taskItem.updateAudioStreams() }
    }

    //fix bug #478, when changing form factor sometimes the tasks are not positioned
    //correctly, in such case we make a fast reinitialization for the sizes
    Connections {
        target: plasmoid
        function onFormFactorChanged() {
            taskItem.inAddRemoveAnimation = false;
        }
    }

    Connections {
        target: root
        //trying to fix #440, showing the audio icon indicator to irrelevant tasks
        //after dragging an existent task with audio
        function onDragSourceChanged() { taskItem.updateAudioStreams() }
        function onShowAudioBadgeChanged() { taskItem.updateAudioStreams() }

        function onDisableAllWindowsFunctionalityChanged() {
            if (!root.inEditMode) {
                return;
            }

            taskItem.updateVisibilityBasedOnLaunchers();
        }

        function onShowWindowsOnlyFromLaunchersChanged() {
            if (!root.inEditMode) {
                return;
            }

            taskItem.updateVisibilityBasedOnLaunchers();
        }

        function onInActivityChangeChanged() {
            if ((root.showWindowsOnlyFromLaunchers || root.disableAllWindowsFunctionality) && !root.inActivityChange) {
                taskItem.updateVisibilityBasedOnLaunchers();
            }
        }
    }

    Connections {
        target: scrollableList
        function onAnimationsFinishedChanged() {
            if (scrollableList.animationsFinished) {
                taskItem.slotPublishGeometries();
            }
        }
    }

    Connections {
        target: taskItem.abilities.myView
        function onIsHiddenChanged() {
            if (taskItem.abilities.myView.isHidden) {
                taskItem.slotPublishGeometries();
            }
        }

        function onIsShownFullyChanged() {
            if (taskItem.abilities.myView.isShownFully) {
                taskItem.slotPublishGeometries();
            }
        }
    }

    ///// End of Helper functions ////

    Component.onCompleted: {
        const slots = taskItem.abilities.launchers.orderSeparatorSlots;
        const savedSlot = slots && slots[taskItem.itemIndex];
        if (savedSlot && savedSlot.launcherUrl === taskItem.launcherUrl) {
            taskItem.inheritSeparatorSpacing(savedSlot);
        }

        const resetSurvivor = tasksExtendedManager.isTaskModelResetSurvivor(taskItem);
        if (!taskItem.abilities.launchers.syncingLauncherOrder && !resetSurvivor) {
            parabolicItem.opacity = 0;
        }

        root.draggingFinished.connect(handlerDraggingFinished);
        root.publishTasksGeometries.connect(slotPublishGeometries);
        root.showPreviewForTasks.connect(slotShowPreviewForTasks);

        taskItem.abilities.launchers.launcherChanged.connect(onLauncherChanged);
        taskItem.abilities.launchers.launcherRemoved.connect(onLauncherChanged);

        //startup without launcher
        var hideStartup =  ((!hasShownLauncher || !taskItem.abilities.launchers.inCurrentActivity(taskItem.launcherUrl))
                            && taskItem.isStartup);

        if (!LatteCore.WindowSystem.compositingActive) {
            visible = true;
        } else if ( (isWindow || isStartup || isLauncher) && tasksExtendedManager.waitingLauncherExists(launcherUrl)) {
            tasksExtendedManager.waitingLauncherRemoved.connect(slotWaitingLauncherRemoved);
            visible = false;
        } else if (hideStartup){
            visible = false;
        } else {
            visible = true;
        }

        previousModelIndex = itemIndex;
        if (resetSurvivor) {
            showWindowAnimation.applySettledTaskState(taskItem);
        } else {
            holdForTaskRowReplacement();
            if (!waitingForTaskRowReplacement) {
                // ListView can complete the inserted delegate before invalidating
                // the outgoing index. Retry after this model update has unwound.
                if (root.outgoingTaskRowReplacement(taskItem, true)) {
                    checkingTaskRowReplacement = true;
                    scheduleTaskRowReplacementAnimation();
                } else {
                    showWindowAnimation.showWindow();
                }
            }
        }
        updateAudioPlayer();
        updateAudioStreams();
        taskItem.initialTaskGeometryReady = true;
    }

    Component.onDestruction: {
        if (taskRowReplacementSuccessor && tasksExtendedManager) {
            var successor = taskRowReplacementSuccessor;
            tasksExtendedManager.releaseTaskRowReplacement(successor, taskItem);
        }

        // The root owns the preview selection, but this delegate owns its QML
        // functions. Release it before its context disappears; otherwise the
        // root's frame callback can invoke a function in an invalid context.
        isolatedPreviewDelay.stop();
        if (root.isolatedPreviewTask === taskItem) {
            root.isolatedPreviewTask = null;
        }
        if (highlightedHoverIds.length > 0) {
            root.windowsHovered(highlightedHoverIds, false);
        }
        root.draggingFinished.disconnect(handlerDraggingFinished);
        root.publishTasksGeometries.disconnect(slotPublishGeometries);
        root.showPreviewForTasks.disconnect(slotShowPreviewForTasks);

        taskItem.abilities.launchers.launcherChanged.disconnect(onLauncherChanged);
        taskItem.abilities.launchers.launcherRemoved.disconnect(onLauncherChanged);

        tasksExtendedManager.waitingLauncherRemoved.disconnect(slotWaitingLauncherRemoved);

        taskItem.parabolicItem.sendEndOfNeedBothAxisAnimation();
    }

    /////Animations
    TaskAnimations.ShowWindowAnimation {
        id: _showWindowAnimation
        syncingLauncherOrder: taskItem.abilities.launchers.syncingLauncherOrder
    }

    // when changing activities and desktops the index of the tasks
    // is updated immediately to -1, this timer protects this indexing
    // change in order to provide a beautiful removal tasks animation
    Timer {
        id: lastValidTimer
        interval: 100 ///the interval does not follow the animations timing
        repeat: false

        onTriggered: {
            if (taskItem.itemIndex >= 0){
                taskItem.lastValidIndex = taskItem.itemIndex;
            }

            if (taskItem.abilities.debug.timersEnabled) {
                console.log("plasmoid timer: lastValidTimer called...");
            }
        }
    }

    ///Item's Removal Animation
    TaskAnimations.RealRemovalAnimation{ id: taskRealRemovalAnimation }

    // Defer a row handoff past the outgoing ListView teardown so the new row's
    // animation cannot write its size while that model update is still unwinding.
    Timer {
        id: taskRowReplacementShowTimer
        interval: 0
        repeat: false
        onTriggered: {
            if (checkingTaskRowReplacement) {
                holdForTaskRowReplacement();
                checkingTaskRowReplacement = false;
            }
            resumeTaskRowReplacementAnimation(false);
        }
    }

    TaskAnimations.RemovalScheduler {
        id: removalScheduler
        task: taskItem
        animation: taskRealRemovalAnimation
    }

    ListView.onRemove: {
        // Delayed removal keeps the item alive for animation, not interaction.
        // Do not clear a newer task's selection when this delegate leaves.
        isolatedPreviewDelay.stop();
        if (root.isolatedPreviewTask === taskItem) {
            root.isolatedPreviewTask = null;
        }
        removalScheduler.schedule();
    }

    onIsLauncherAnimationRunningChanged: {
        if (!isLauncherAnimationRunning && taskRealRemovalAnimation.paused) {
            taskRealRemovalAnimation.resume();
        }
    }
}// main Item
