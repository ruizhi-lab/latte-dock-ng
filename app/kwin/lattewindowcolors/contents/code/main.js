/*
    SPDX-FileCopyrightText: 2019 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong <ruizhi.zhong88@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

var reportedSchemes = {};

function send(window) {
    if (!window || !window.normalWindow) {
        return;
    }

    const id = String(window.internalId);
    const scheme = window.colorScheme && window.colorScheme.length > 0 ? String(window.colorScheme) : "kdeglobals";
    if (reportedSchemes[id] === scheme) {
        return;
    }

    reportedSchemes[id] = scheme;
    callDBus("org.kde.lattedock", "/Latte", "org.kde.LatteDock", "windowColorScheme", id + "-" + scheme);
}

function track(window) {
    if (!window.normalWindow) {
        return;
    }

    window.colorSchemeChanged.connect(function () { send(window); });
    send(window);
}

function forget(window) {
    const id = String(window.internalId);
    if (!Object.prototype.hasOwnProperty.call(reportedSchemes, id)) {
        return;
    }

    delete reportedSchemes[id];
    callDBus("org.kde.lattedock", "/Latte", "org.kde.LatteDock", "windowColorScheme", id + "-kdeglobals");
}

workspace.windowAdded.connect(track);
workspace.windowRemoved.connect(forget);

var windows = workspace.windowList();
for (var index = 0; index < windows.length; ++index) {
    track(windows[index]);
}
