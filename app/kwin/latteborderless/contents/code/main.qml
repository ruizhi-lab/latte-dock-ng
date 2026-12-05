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
    property var observed: ({})
    property var policyCall: null
    property bool policyEnabled: false
    property bool callPending: false
    property bool shuttingDown: false
    property int missedCalls: 0
    property int callGeneration: 0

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
        for (let index = 0; index < windows.length; ++index) {
            update(windows[index]);
        }
    }

    function disableAndRestore() {
        policyEnabled = false;
        released = {};
        updateAll();
    }

    function track(window) {
        const id = String(window.internalId);
        if (Object.prototype.hasOwnProperty.call(observed, id)) {
            return;
        }
        const maximizedChanged = function () { root.update(window); };
        const fullScreenChanged = function () { root.update(window); };
        observed[id] = {
            "window": window,
            "maximizedChanged": maximizedChanged,
            "fullScreenChanged": fullScreenChanged
        };
        window.maximizedChanged.connect(maximizedChanged);
        window.fullScreenChanged.connect(fullScreenChanged);
        update(window);
    }

    function untrack(window) {
        const id = String(window.internalId);
        const handlers = observed[id];
        if (!handlers) {
            return;
        }
        window.maximizedChanged.disconnect(handlers.maximizedChanged);
        window.fullScreenChanged.disconnect(handlers.fullScreenChanged);
        delete observed[id];
    }

    function cancelPolicyCall() {
        callGeneration += 1;
        callPending = false;
        const call = policyCall;
        policyCall = null;
        if (call) {
            call.destroy();
        }
    }

    function finishPolicyCall(call) {
        if (policyCall !== call) {
            return;
        }
        policyCall = null;
        callPending = false;
        call.destroy();
    }

    function requestPolicy() {
        cancelPolicyCall();
        const generation = callGeneration;
        const call = Qt.createQmlObject(`import org.kde.kwin; DBusCall {
            service: "org.kde.lattedock"
            path: "/Latte"
            dbusInterface: "org.kde.LatteDock"
            method: "borderlessMaximizedEnabled"
        }`, root);
        policyCall = call;
        callPending = true;
        call.finished.connect(function(returnValue) {
            if (root.shuttingDown || generation !== root.callGeneration || root.policyCall !== call) {
                return;
            }
            root.missedCalls = 0;
            root.policyEnabled = returnValue[0];
            root.updateAll();
            root.finishPolicyCall(call);
        });
        call.failed.connect(function() {
            if (root.shuttingDown || generation !== root.callGeneration || root.policyCall !== call) {
                return;
            }
            root.missedCalls += 1;
            root.disableAndRestore();
            root.finishPolicyCall(call);
        });
        call.call();
    }

    Timer {
        interval: 500
        repeat: true
        running: true
        onTriggered: {
            if (root.callPending) {
                root.missedCalls += 1;
                if (root.missedCalls >= 3) {
                    root.cancelPolicyCall();
                    root.disableAndRestore();
                }
            }
            if (!root.callPending) {
                root.missedCalls = 0;
                root.requestPolicy();
            }
        }
    }

    Connections {
        target: Workspace
        function onWindowAdded(window) { root.track(window); }
        function onWindowRemoved(window) {
            root.untrack(window);
            delete root.owned[String(window.internalId)];
            delete root.released[String(window.internalId)];
        }
    }

    Component.onCompleted: {
        var windows = Workspace.stackingOrder;
        for (let index = 0; index < windows.length; ++index) {
            track(windows[index]);
        }
        root.requestPolicy();
    }
    Component.onDestruction: {
        shuttingDown = true;
        cancelPolicyCall();
        for (const id in observed) {
            const handlers = observed[id];
            handlers.window.maximizedChanged.disconnect(handlers.maximizedChanged);
            handlers.window.fullScreenChanged.disconnect(handlers.fullScreenChanged);
        }
        observed = {};
        disableAndRestore();
    }
}
