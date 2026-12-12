/*
    SPDX-FileCopyrightText: 2016 Smith AR <audoban@openmailbox.org>
    SPDX-FileCopyrightText: 2016 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as QtControls

import org.kde.kirigami as Kirigami
import org.kde.latte.abilities.items as AbilityItem

AbilityItem.BasicItem {
    id: taskItem
    objectName: "MinimizedWindowItem"

    required property var taskHost
    required property var taskModel
    required property var viewport
    required property int index
    required property string windowId
    required property int applicationOrdinal
    required property int applicationCount

    abilities: taskItem.taskHost.appletAbilities
    itemIndex: taskModel.count + index
    enabled: entryWindow !== null && !taskHost.inEditMode && !taskHost.inDraggingPhase
    isHidden: !visible || inRemoveStage
    activeFocusOnTab: true

    readonly property var entryWindow: taskItem.taskHost.minimizedWindows?.windowFor(windowId) ?? null
    readonly property string displayTitle: {
        const title = entryWindow?.title ?? "";
        const application = entryWindow?.applicationName ?? "";
        return application !== "" && title !== "" && application !== title
                ? application + " — " + title : title;
    }
    readonly property string appName: entryWindow?.applicationName ?? ""
    readonly property string launcherUrlWithIcon: entryWindow?.launcherUrl ?? ""
    readonly property string modelLauncherUrlWithIcon: launcherUrlWithIcon
    readonly property var decoration: entryWindow?.icon ?? "application-x-executable"
    readonly property bool isStartup: false
    readonly property bool isDragged: false
    readonly property bool inAddRemoveAnimation: false
    readonly property bool inAnimation: false
    readonly property bool inAttentionBuiltinAnimation: false
    readonly property bool inBouncingAnimation: false
    readonly property bool inNewWindowBuiltinAnimation: false
    readonly property bool isLauncherBuiltinAnimationRunning: false
    readonly property int badgeIndicator: 0
    readonly property bool hasAudioStream: false
    readonly property bool playingAudio: false
    property bool inBlockingAnimation: false

    containsMouse: mouseArea.containsMouse || parabolicAreaContainsMouse
    readonly property bool visualContainsMouse: hasParabolicTrackingArea
                                                ? (parabolicAreaDirectContainsMouse || parabolicAreaIsCurrent)
                                                : mouseArea.containsMouse
    readonly property bool down: mouseArea.pressed
    readonly property bool visualFocus: activeFocus
    readonly property bool isLauncher: false
    readonly property bool inRemoveStage: !enabled || taskItem.taskHost.disableAllWindowsFunctionality

    parabolicItem.isParabolicEventBlocked: !enabled || !taskHost.appletAbilities.myView.isShownFully
    isMonochromaticForcedContentItem: taskItem.taskHost.plasmoid.configuration.forceMonochromaticIcons
    monochromizedItem: taskIcon.monochromizedItem

    indicator.isTask: true
    indicator.isLauncher: false
    indicator.isStartup: false
    indicator.isWindow: true
    indicator.isActive: false
    indicator.isGroup: applicationCount > 1
    indicator.isHovered: visualContainsMouse
    indicator.isMinimized: true
    indicator.isPressed: down && visualContainsMouse
    indicator.inRemoving: inRemoveStage
    indicator.isSquare: true
    indicator.hasActive: false
    indicator.hasMinimized: true
    indicator.hasShown: false
    indicator.windowsCount: applicationCount
    indicator.windowsMinimizedCount: applicationCount
    indicator.activeWindowIndex: -1
    indicator.windowsMinimizedList: Array(applicationCount).fill(true)
    indicator.scaleFactor: parabolicItem.zoom
    indicator.panelOpacity: taskHost.appletAbilities.myView.backgroundOpacity
    indicator.shadowColor: taskHost.appletAbilities.myView.itemShadow.shadowSolidColor
    indicator.progressVisible: taskIcon.progressVisible
    indicator.progress: taskIcon.progress
    indicator.palette: taskHost.appletAbilities.myView.palette
    indicator.iconBackgroundColor: taskIcon.backgroundColor
    indicator.iconGlowColor: taskIcon.glowColor

    Accessible.role: Accessible.Button
    Accessible.name: displayTitle
    Accessible.onPressAction: activateWindow()
    QtControls.ToolTip.text: Accessible.name
    QtControls.ToolTip.delay: visualContainsMouse ? 400 : 0
    QtControls.ToolTip.visible: enabled && (visualContainsMouse || visualFocus)
        && !(taskHost.isolatedPreviewTask === taskItem && taskItem.taskHost.isolatedPreview.visible)

    function animationStarted() { inBlockingAnimation = true; }
    function animationEnded() { inBlockingAnimation = false; }

    function activateWindow() {
        if (enabled)
            taskHost.minimizedWindows?.activate(windowId);
    }

    function isolatedPreviewAnchor() {
        const anchor = tooltipVisualParent;
        if (!anchor)
            return null;
        const origin = anchor.mapToGlobal(0, 0);
        return Qt.rect(origin.x, origin.y, anchor.width, anchor.height);
    }

    function updateIsolatedPreview() {
        const current = taskItem.taskHost.minimizedWindows?.windowFor(windowId);
        if (!current)
            return;
        taskItem.taskHost.isolatedPreview.show([{
            uuid: windowId, appName: current.applicationName,
            title: current.title, launcherUrl: current.launcherUrl,
            appPid: current.appPid, minimized: true
        }], isolatedPreviewAnchor(), taskItem.taskHost.location);
    }

    function moveIsolatedPreview() {
        taskItem.taskHost.isolatedPreview.move(isolatedPreviewAnchor(), taskItem.taskHost.location);
    }

    function activatePreviewUuid(uuid) {
        if (uuid === windowId)
            taskItem.taskHost.minimizedWindows?.activate(uuid);
    }

    function closePreviewUuid(uuid) {
        if (uuid === windowId)
            taskItem.taskHost.minimizedWindows?.close(uuid);
    }

    onVisualContainsMouseChanged: {
        if (visualContainsMouse && !inRemoveStage && taskItem.taskHost.isolatedPreviewsEnabled && !taskHost.contextMenu) {
            if (taskHost.isolatedPreviewTask && taskItem.taskHost.isolatedPreviewTask !== taskItem) {
                taskItem.taskHost.isolatedPreviewTask = taskItem;
                updateIsolatedPreview();
            } else {
                entryPreviewDelay.restart();
            }
        } else {
            entryPreviewDelay.stop();
        }
    }

    Timer {
        id: entryPreviewDelay
        interval: Math.min(250, Math.max(150, taskItem.taskHost.plasmoid.configuration.previewsDelay))
        onTriggered: {
            if (taskItem.visualContainsMouse && !taskItem.inRemoveStage && taskItem.taskHost.isolatedPreviewsEnabled
                    && !taskItem.taskHost.contextMenu) {
                taskItem.taskHost.isolatedPreviewTask = taskItem;
                taskItem.updateIsolatedPreview();
            }
        }
    }

    contentItem: TaskIcon {
        id: taskIcon
        iconSize: taskItem.taskHost.appletAbilities.metrics.iconSize
        zoom: taskItem.taskHost.appletAbilities.parabolic.factor.zoom
        maxZoom: taskItem.taskHost.appletAbilities.parabolic.factor.maxZoom
        z: 1
    }

    MouseArea {
        id: mouseArea
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        hoverEnabled: true
        onClicked: taskItem.activateWindow()
        onWheel: wheel => {
            wheel.accepted = taskItem.taskHost.wheelOnMinimizedWindow(wheel.x, wheel.y,
                wheel.angleDelta.x, wheel.angleDelta.y, taskItem);
        }
    }

    Rectangle {
        parent: taskItem.parabolicItem.contentItemContainer
        visible: taskItem.applicationCount > 1
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 2
        width: Math.max(20, sequenceLabel.implicitWidth + 6)
        height: Math.max(14, taskItem.taskHost.appletAbilities.metrics.iconSize * 0.3)
        radius: height / 2
        color: Kirigami.Theme.backgroundColor
        border.color: Kirigami.Theme.highlightColor
        border.width: 1
        opacity: 0.95
        z: 10

        QtControls.Label {
            id: sequenceLabel
            anchors.centerIn: parent
            padding: 0
            text: taskItem.applicationOrdinal + "/" + taskItem.applicationCount
            color: Kirigami.Theme.textColor
            font.pixelSize: Math.max(9, taskItem.taskHost.appletAbilities.metrics.iconSize * 0.22)
        }
    }

    function publishGeometry() {
        const current = taskItem.taskHost.minimizedWindows?.windowFor(windowId);
        if (!current || !visible || taskItem.taskHost.appletAbilities.myView.isHidden
                || (parabolicItem.zoom !== 1 && parabolicItem.zoom !== taskHost.appletAbilities.parabolic.factor.zoom))
            return;

        const modelIndex = current.sourceIndex();
        if (modelIndex.valid) {
            const content = parabolicItem.contentItemContainer;
            const origin = content.mapToGlobal(0, 0);
            taskModel.publishDelegateGeometry(modelIndex,
                Qt.rect(origin.x, origin.y, content.width, content.height), taskItem);
        }
    }

    Timer {
        id: publishEntryGeometry
        interval: 0
        onTriggered: taskItem.publishGeometry()
    }

    Connections {
        target: taskItem.taskHost
        function onPublishTasksGeometries() { publishEntryGeometry.restart(); }
    }

    Connections {
        target: taskItem.parabolicItem
        function onZoomChanged() {
            if (taskItem.parabolicItem.zoom === 1 || taskItem.parabolicItem.zoom === taskItem.taskHost.appletAbilities.parabolic.factor.zoom)
                publishEntryGeometry.restart();
        }
    }

    Component.onCompleted: publishEntryGeometry.restart()
    onEntryWindowChanged: publishEntryGeometry.restart()
    Keys.onReturnPressed: activateWindow()
    Keys.onSpacePressed: event => { event.accepted = true; }
    Keys.onReleased: event => {
        if (event.key === Qt.Key_Space && !event.isAutoRepeat) {
            activateWindow();
            event.accepted = true;
        }
    }
    onActiveFocusChanged: {
        if (activeFocus && taskItem.taskHost.scrollingEnabled)
            viewport.focusOn(taskItem);
    }

    Component.onDestruction: {
        if (taskHost.isolatedPreviewTask === taskItem)
            taskItem.taskHost.isolatedPreviewTask = null;
        parabolicItem.sendEndOfNeedBothAxisAnimation();
    }
}
