/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong <ruizhi.zhong88@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

.pragma library

function isFilterableActivityId(activityId) {
    if (activityId === undefined || activityId === null) {
        return false;
    }

    const normalizedId = String(activityId);

    if (normalizedId.length === 0) {
        return false;
    }

    return normalizedId !== "{0}"
            && normalizedId !== "{free-activities}"
            && normalizedId !== "{current-activity}"
            && normalizedId !== "00000000-0000-0000-0000-000000000000";
}

function activityIdForFilter(serviceRunning, preferenceEnabled, runningCount, runningActivities, currentActivity) {
    if (!serviceRunning || !preferenceEnabled || runningCount <= 0 || !isFilterableActivityId(currentActivity)) {
        return "";
    }

    const normalizedId = String(currentActivity);
    return runningActivities.indexOf(normalizedId) >= 0 ? normalizedId : "";
}
