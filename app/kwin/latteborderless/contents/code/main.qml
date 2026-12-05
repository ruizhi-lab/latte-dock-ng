/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong <ruizhi.zhong88@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.kwin

Item {
    id: root
    property var owned: ({})
    property var released: ({})
    property bool policyEnabled: false
    property bool callPending: false
    property int missedCalls: 0

    function hasOwner(window) {
        return Object.prototype.hasOwnProperty.call(owned, String(window.internalId));
    }

    function update(window) {
        if (!window.normalWindow) {
            return;
        }

        const id = String(window.internalId);
        if (hasOwner(window) && !window.noBorder) {
            delete owned[id];
            released[id] = true;
            return;
        }

        if (policyEnabled && window.maximizeMode === 3 && !window.fullScreen) {
            if (!window.noBorder && !hasOwner(window) && !released[id]) {
                owned[id] = true;
                window.noBorder = true;
            }
        } else {
            if (hasOwner(window)) {
                window.noBorder = false;
                delete owned[id];
            }
            if (window.maximizeMode !== 3 || window.fullScreen || !policyEnabled) {
                delete released[id];
            }
        }
    }

    function updateAll() {
        var windows = Workspace.stackingOrder;
        for (var index = 0; index < windows.length; ++index) {
            update(windows[index]);
        }
    }

    function disableAndRestore() {
        policyEnabled = false;
        released = {};
        updateAll();
    }

    function track(window) {
        window.maximizedChanged.connect(function () { update(window); });
        window.fullScreenChanged.connect(function () { update(window); });
        update(window);
    }

    DBusCall {
        id: policyCall
        service: "org.kde.lattedock"
        path: "/Latte"
        dbusInterface: "org.kde.LatteDock"
        method: "borderlessMaximizedEnabled"
        onFinished: function(returnValue) {
            root.callPending = false;
            if (root.missedCalls >= 3) {
                return;
            }
            root.missedCalls = 0;
            root.policyEnabled = returnValue[0];
            root.updateAll();
        }
        onFailed: {
            root.callPending = false;
            root.missedCalls += 1;
            root.disableAndRestore();
        }
    }

    Timer {
        interval: 500
        repeat: true
        running: true
        onTriggered: {
            root.missedCalls += 1;
            if (root.missedCalls >= 3) {
                root.disableAndRestore();
            }
            if (!root.callPending) {
                root.missedCalls = 0;
                root.callPending = true;
                policyCall.call();
            }
        }
    }

    Connections {
        target: Workspace
        function onWindowAdded(window) { root.track(window); }
        function onWindowRemoved(window) {
            delete root.owned[String(window.internalId)];
            delete root.released[String(window.internalId)];
        }
    }

    Component.onCompleted: {
        var windows = Workspace.stackingOrder;
        for (var index = 0; index < windows.length; ++index) {
            track(windows[index]);
        }
        root.callPending = true;
        policyCall.call();
    }
    Component.onDestruction: disableAndRestore()
}
