/*
    SPDX-FileCopyrightText: 2019 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

//! Trying to WORKAROUND all the Plasma LibTaskManager limitations
//! concerning Tasks AND Launchers.
//!
//! Plasma LibTaskManager constantly creates ADDITIONS/REMOVALS when
//! a Task is changing its type from Launcher<->Startup<->Window.
//! This libtaskmanager behavior limits a lot the animations that
//! can be created in order to provide a moder user experience
//!
//! All the logic that is trying to improve the mentioned limits is provided
//! from this class

Item {
    id: tasksExtManager

    /// Launchers that are playing an ADD or REMOVAL animation
    /// and their Startups/Windows should be aware of
    property var waitingLaunchers: []

    //! Launchers that must be shown IMMEDIATELY after a window removal
    //! because they are already present from a present libtaskmanager state
    property var immediateLaunchers: []

    //! New launchers in order to be moved in correct place:
    //! launcher, pos)
    property var launchersToBeMoved: []

    //! Launchers that are added from user actions. They can be used in order
    //! to provide addition animations properly
    property var launchersToBeAdded: []

    //! Launchers that are added from user actions. They can be used in order
    //! to provide removal animations properly
    property var launchersToBeRemoved: []

    //! Tasks that change state (launcher,startup,window) and
    //! at the next state must look the same concerning the parabolic effect:
    //! (id, zoom)
    property var frozenTasks: []
    property var preModelResetTaskKeys: ({})

    readonly property int launchersInPausedStateCount: launchersToBeMovedCount + launchersToBeAddedCount + launchersToBeRemovedCount

    property int launchersToBeMovedCount: 0 //is used to update instantly relevant bindings
    property int launchersToBeAddedCount: 0 //is used to update instantly relevant bindings
    property int launchersToBeRemovedCount: 0 //is used to update instantly relevant bindings

    signal waitingLauncherRemoved(string launch);
    /////////// FUNCTIONALITY ////////////////////

    // LibTaskManager can briefly insert a window/startup delegate before the
    // matching pinned launcher delegate finishes removal (and does the reverse
    // on close). Keep only the incoming row out of the layout during that
    // handoff; the outgoing delegate remains the authoritative visual until its
    // own removal animation completes. Restrict this to adjacent, same-identity
    // launcher/task rows so grouped or multiple-window tasks keep their normal
    // independent geometry and animation.
    // The live delegate is authoritative during LibTaskManager's transition:
    // serialized launcherList membership can temporarily fail to match the
    // URL of a still-visible pinned row, so match the actual opposite-role
    // delegate and its identity instead of that transient list snapshot.
    function findAdjacentTaskRowReplacement(incoming, candidates, includeLiveRows) {
        if (!incoming || !candidates) {
            return null;
        }

        for (var i = 0; i < candidates.length; ++i) {
            var candidate = candidates[i];
            if (!candidate || candidate === incoming || candidate.objectName !== "TaskItem") {
                continue;
            }

            if (isAdjacentTaskRowReplacement(incoming, candidate, includeLiveRows)) {
                return candidate;
            }
        }

        return null;
    }

    function isAdjacentTaskRowReplacement(incoming, outgoing, includeLiveRows) {
        if (!incoming || !outgoing || incoming === outgoing
                || incoming.isGroupParent || outgoing.isGroupParent
                || incoming.isSeparator || outgoing.isSeparator
                || incoming.windowsCount > 1 || outgoing.windowsCount > 1
                || incoming.itemIndex < 0 || (!includeLiveRows && outgoing.itemIndex >= 0)) {
            return false;
        }

        var sameLauncher = (incoming.launcherUrl !== ""
                            && incoming.launcherUrl === outgoing.launcherUrl)
                || (incoming.launcherUrlWithIcon !== ""
                    && incoming.launcherUrlWithIcon === outgoing.launcherUrlWithIcon);
        if (!sameLauncher) {
            return false;
        }

        var incomingIsTask = incoming.isWindow || incoming.isStartup;
        var outgoingIsTask = outgoing.isWindow || outgoing.isStartup;
        var isLauncherToTask = outgoing.isLauncher && incomingIsTask;
        var isTaskToLauncher = incoming.isLauncher && outgoingIsTask;
        if (!isLauncherToTask && !isTaskToLauncher) {
            return false;
        }

        var outgoingIndex = outgoing.itemIndex >= 0 ? outgoing.itemIndex : outgoing.previousModelIndex;
        return outgoingIndex >= 0 && Math.abs(incoming.itemIndex - outgoingIndex) <= 1;
    }

    function holdTaskRowForReplacement(incoming, outgoing) {
        if (!isAdjacentTaskRowReplacement(incoming, outgoing)
                || outgoing.taskRowReplacementSuccessor || incoming.waitingForTaskRowReplacement) {
            return false;
        }

        incoming.pendingTaskRowReplacementOutgoing = outgoing;
        incoming.waitingForTaskRowReplacement = true;
        outgoing.taskRowReplacementSuccessor = incoming;
        incoming.parabolicItem.zoomLength = 0;
        incoming.parabolicItem.zoomThickness = 0;
        incoming.parabolicItem.opacity = 0;
        return true;
    }

    function releaseTaskRowReplacement(incoming, outgoing, removalAnimationFinished) {
        if (!incoming || !outgoing || incoming.pendingTaskRowReplacementOutgoing !== outgoing) {
            return false;
        }

        incoming.pendingTaskRowReplacementOutgoing = null;
        incoming.waitingForTaskRowReplacement = false;
        if (outgoing.taskRowReplacementSuccessor === incoming) {
            outgoing.taskRowReplacementSuccessor = null;
        }

        // The removal animation has already passed the RemovalScheduler's
        // zero-interval defer, so its final frame is safe for an atomic slot
        // handoff. Other callers (index cancellation/destruction) still defer.
        if (removalAnimationFinished) {
            incoming.resumeTaskRowReplacementAnimation(true);
        } else {
            incoming.scheduleTaskRowReplacementAnimation();
        }
        return true;
    }


    /// WAITING LAUNCHERS
    function addWaitingLauncher(launch){
        arraysGarbageCollectorTimer.restart();

        if (waitingLauncherExists(launch)) {
            return;
        }

        waitingLaunchers.push(launch);
    }

    function removeWaitingLauncher(launch){
        for(var i=0; i<waitingLaunchers.length; ++i){
            if (equals(waitingLaunchers[i], launch)) {
                waitingLaunchers.splice(i,1);
                waitingLauncherRemoved(launch);
                return;
            }
        }
    }

    function waitingLauncherExists(launch){
        for(var i=0; i<waitingLaunchers.length; ++i){
            if (equals(waitingLaunchers[i], launch)) {
                return true;
            }
        }

        return false;
    }

    function clearWaitingLaunchers() {
        if (waitingLaunchers.length === 0) {
            return;
        }

        const removed = waitingLaunchers.slice(0);
        waitingLaunchers.splice(0, waitingLaunchers.length);

        for (let i=0; i<removed.length; ++i) {
            tasksExtManager.waitingLauncherRemoved(removed[i]);
        }
    }

    //! Model resets recreate delegates without a real task addition. Keep the
    //! pre-reset identities only for the current event-loop turn so delegates
    //! recreated synchronously by the reset can skip the entrance animation.
    function taskModelResetKeys(task) {
        const keys = [];
        if (!task) {
            return keys;
        }

        if (task.isWindow || task.isStartup) {
            const winIds = task.m ? task.m.WinIdList : null;
            if (winIds) {
                for (let i=0; i<winIds.length; ++i) {
                    keys.push("w:" + String(winIds[i]));
                }
            }
        } else if (task.isLauncher) {
            if (task.launcherUrl && task.launcherUrl !== "") {
                keys.push("l:" + task.launcherUrl);
            }
            if (task.launcherUrlWithIcon && task.launcherUrlWithIcon !== "") {
                keys.push("l:" + task.launcherUrlWithIcon);
            }
        }

        return keys;
    }

    function beginTaskModelReset(tasks) {
        const snapshot = {};
        if (tasks) {
            for (let i=0; i<tasks.length; ++i) {
                const task = tasks[i];
                if (!task || !task.visible || task.inRemoveStage || task.delayingRemove) {
                    continue;
                }

                const keys = taskModelResetKeys(task);
                for (let j=0; j<keys.length; ++j) {
                    snapshot[keys[j]] = true;
                }
            }
        }

        tasksExtManager.preModelResetTaskKeys = snapshot;
        tasksExtManager.clearWaitingLaunchers();
        modelResetSnapshotTimer.restart();
    }

    function isTaskModelResetSurvivor(task) {
        const snapshot = tasksExtManager.preModelResetTaskKeys;
        if (!snapshot || !task) {
            return false;
        }

        const keys = taskModelResetKeys(task);
        for (let i=0; i<keys.length; ++i) {
            if (snapshot[keys[i]] === true) {
                return true;
            }
        }

        return false;
    }

    Timer {
        id: modelResetSnapshotTimer
        interval: 0
        repeat: false
        onTriggered: tasksExtManager.preModelResetTaskKeys = ({})
    }

    function equals(waitingLauncher, launcher) {
        var equals = ( launcher !== ""
                      && waitingLauncher !== ""
                      && (launcher.indexOf(waitingLauncher) >= 0 || waitingLauncher.indexOf(launcher) >= 0));

        return equals;
    }

    function waitingLaunchersLength() {
        return waitingLaunchers.length;
    }

    function printWaitingLaunchers() {
        console.log("WAITING LAUNCHERS ::: " + waitingLaunchers);
    }

    //! LAUNCHERSTOBEADDED
    function addToBeAddedLauncher(launcher){
        arraysGarbageCollectorTimer.restart();

        if (toBeAddedLauncherExists(launcher)) {
            return;
        }

        launchersToBeAdded.push(launcher);
        launchersToBeAddedCount++;
    }

    function removeToBeAddedLauncher(launcher){
        for(var i=0; i<launchersToBeAdded.length; ++i){
            if (equals(launchersToBeAdded[i], launcher)) {
                launchersToBeAdded.splice(i,1);
                launchersToBeAddedCount--;
                return;
            }
        }
    }

    function toBeAddedLauncherExists(launcher) {
        for(var i=0; i<launchersToBeAdded.length; ++i){
            if (equals(launchersToBeAdded[i], launcher)) {
                return true;
            }
        }

        return false;
    }


    function printToBeAddedLaunchers() {
        console.log("TO BE ADDED LAUNCHERS ::: " + launchersToBeAdded);
    }

    //! LAUNCHERSTOBEREMOVED
    function addToBeRemovedLauncher(launcher){
        arraysGarbageCollectorTimer.restart();

        if (isLauncherToBeRemoved(launcher)) {
            return;
        }

        launchersToBeRemoved.push(launcher);
        launchersToBeRemovedCount++;
    }

    function removeToBeRemovedLauncher(launcher){
        if (!isLauncherToBeRemoved(launcher)) {
            return;
        }

        for(var i=0; i<launchersToBeRemoved.length; ++i){
            if (launchersToBeRemoved[i] === launcher) {
                launchersToBeRemoved.splice(i,1);
                launchersToBeRemovedCount--;
                return;
            }
        }
    }

    function isLauncherToBeRemoved(launcher) {
        return launchersToBeRemoved.indexOf(launcher)>=0;
    }


    function printToBeRemovedLaunchers() {
        console.log("TO BE REMOVED LAUNCHERS ::: " + launchersToBeRemoved);
    }

    //! IMMEDIATELAUNCHERS
    function addImmediateLauncher(launch){
        arraysGarbageCollectorTimer.restart();

        if (!immediateLauncherExists(launch)) {
            immediateLaunchers.push(launch);
        }
    }

    function removeImmediateLauncher(launch){
        for(var i=0; i<immediateLaunchers.length; ++i){
            if (immediateLaunchers[i]===launch) {
                immediateLaunchers.splice(i,1);
                return;
            }
        }
    }

    function immediateLauncherExists(launch){
        for(var i=0; i<immediateLaunchers.length; ++i){
            if (immediateLaunchers[i]===launch) {
                return true;
            }
        }

        return false;
    }

    function printImmediateLaunchers() {
        console.log("IMMEDIATE LAUNCHERS ::: " + immediateLaunchers);
    }
    //!

    //! FROZENTASKS
    function getFrozenTask(identifier) {
        for(var i=0; i<frozenTasks.length; ++i) {
            if (frozenTasks[i].id === identifier) {
                return frozenTasks[i];
            }
        }
    }

    function removeFrozenTask(identifier) {
        var taskIndex = -1;
        for(var i=0; i<frozenTasks.length; ++i) {
            if (frozenTasks[i].id === identifier) {
                taskIndex = i;
            }
        }

        if (taskIndex > -1) {
            frozenTasks.splice(taskIndex, 1);
        }
    }

    function setFrozenTask(identifier, scale) {
        arraysGarbageCollectorTimer.restart();

        var frozenTaskExists = false;
        var frozenTask = getFrozenTask(identifier);

        if (frozenTask) {
            frozenTask.zoom = scale;
        } else {
            frozenTasks.push({id: identifier, zoom: scale});
        }
    }

    function printFrozenTasks() {
        var fzTasks= "";

        for(var i=0; i<frozenTasks.length; ++i) {
            fzTasks = frozenTasks[i].id + "," + frozenTasks[i].zoom + "__";
        }

        console.log("FROZEN TASKS ::: " + fzTasks);
    }

    //! LAUNCHERSTOBEMOVED

    //! launchersToBeMoved, new launchers to have been added and must be repositioned
    function addLauncherToBeMoved(launcherUrl, toPos) {
        arraysGarbageCollectorTimer.restart();

        if (!isLauncherToBeMoved(launcherUrl)) {
            launchersToBeMoved = launchersToBeMoved.concat({launcher: launcherUrl, pos: Math.max(0,toPos)});
            launchersToBeMovedCount++;
        }
    }

    function moveLauncherToCorrectPos(launcherUrl, from) {
        if (isLauncherToBeMoved(launcherUrl)) {
            launchersToBeMovedTimer.pendingMoves = launchersToBeMovedTimer.pendingMoves.concat({
                launcherUrl: launcherUrl, from: from, to: posOfLauncherToBeMoved(launcherUrl)
            });

            removeLauncherToBeMoved(launcherUrl);
            if (!launchersToBeMovedTimer.running) {
                launchersToBeMovedTimer.start();
            }
        }
    }

    function removeLauncherToBeMoved(launcherUrl) {
        launchersToBeMoved = launchersToBeMoved.filter(move => move.launcher !== launcherUrl);
    }

    function posOfLauncherToBeMoved(launcherUrl) {
        var sLength = launchersToBeMoved.length;

        for (var i=0; i<sLength; ++i) {
            //!safety checker
            if (i>=launchersToBeMoved.length)
                return -1;

            if (launchersToBeMoved[i].launcher === launcherUrl)
                return launchersToBeMoved[i].pos;
        }

        return -1;
    }

    function isLauncherToBeMoved(launcher) {
        return (posOfLauncherToBeMoved(launcher) >= 0);
    }

    function launcherPositionIsPending(launcherUrl) {
        if (isLauncherToBeMoved(launcherUrl)) {
            return true;
        }

        return launchersToBeMovedTimer.pendingMoves.some(move => move.launcherUrl === launcherUrl);
    }

    function printToBeMovedLaunchers() {
        var tbmLaunchers= "";

        for(var i=0; i<launchersToBeMoved.length; ++i) {
            tbmLaunchers = launchersToBeMoved[i].launcher + "," + launchersToBeMoved[i].pos + "__";
        }

        console.log("TO BE MOVED LAUNCHERS ::: " + tbmLaunchers);
    }

    //! Connections
    Connections {
        target: appletAbilities.launchers
        function onLauncherInRemoving(launcherUrl) { tasksExtManager.addToBeRemovedLauncher(launcherUrl); }
        function onLauncherInAdding(launcherUrl) { tasksExtManager.addToBeAddedLauncher(launcherUrl); }
        function onLauncherInMoving(launcherUrl, pos) { tasksExtManager.addLauncherToBeMoved(launcherUrl, pos); }
    }


    //!Trying to avoid a binding loop in TaskItem for modelLauncherUrl
    Timer {
        id: launchersToBeMovedTimer
        interval: 50
        property var pendingMoves: []

        onTriggered: {
            const nextMove = launchersToBeMovedTimer.pendingMoves[0];
            // Keep the placeholder out of layout until the model has moved
            // it. Revealing it at the append position displaces existing rows.
            tasksModel.move(nextMove.from, nextMove.to);
            launchersToBeMovedTimer.pendingMoves = launchersToBeMovedTimer.pendingMoves.slice(1);
            if (pendingMoves.length > 0) {
                start();
            }
            delayedLaynchersSyncTimer.start();
        }
    }

    //! delay a bit  the launchers syncing in order to avoid a crash
    //! the crash was caused from TasksExtendedManager when adding and moving a launcher (e.g. internal separator)
    //! and there were more than one synced docks
    Timer {
        id: delayedLaynchersSyncTimer
        interval: 450
        onTriggered: {
            appletAbilities.launchers.syncLauncherOrder();
            appletAbilities.launchers.validateSyncedLaunchersOrder();
            //! In case there are multiple launchers in moving state
            launchersToBeMovedCount = 0;
        }
    }


    //! Timer to clean up all arrays used from TasksExtendedManager after a specified interval
    //! The arrays may have ghost records that were not used from animations or other plasmoid parts.
    //! Each record of the arrays is usually only a matter of secs to be used, cleaning them after
    //! a big interval from the last addition it is safe
    Timer {
        id: arraysGarbageCollectorTimer
        interval: 30 * 1000
        onTriggered: {
            console.log(" TASKS EXTENDED MANAGER Garbage Collector...");
            tasksExtManager.printImmediateLaunchers();
            tasksExtManager.printToBeAddedLaunchers();
            tasksExtManager.printToBeMovedLaunchers();
            tasksExtManager.printToBeRemovedLaunchers();
            tasksExtManager.printWaitingLaunchers();
            tasksExtManager.printFrozenTasks();

            immediateLaunchers.splice(0, immediateLaunchers.length);
            launchersToBeAdded.splice(0, launchersToBeAdded.length);
            launchersToBeMoved = [];
            launchersToBeRemoved.splice(0, launchersToBeRemoved.length);
            tasksExtManager.clearWaitingLaunchers();
            frozenTasks.splice(0, frozenTasks.length);

            //! clear up launchers counters
            tasksExtManager.launchersToBeMovedCount = 0;
            tasksExtManager.launchersToBeAddedCount = 0;
            tasksExtManager.launchersToBeRemovedCount = 0;
        }
    }
}
