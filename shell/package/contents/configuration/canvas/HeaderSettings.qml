/*
    SPDX-FileCopyrightText: 2019 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

import org.kde.plasma.core as PlasmaCore

import "controls" as SettingsControls

Item {
    id: headerSettings
    required property var root
    required property var latteView
    required property var plasmoid
    required property var settingsRoot
    readonly property var _root: headerSettings.root
    readonly property var _latteView: headerSettings.latteView
    readonly property var _plasmoid: headerSettings.plasmoid
    readonly property var _settingsRoot: headerSettings.settingsRoot

    width: _plasmoid && parent ? (isVerticalLayout ? parent.height : parent.width) : 0
    height: thickness

    readonly property bool containsMouse: stickOnBottomBtn.containsMouse || stickOnTopBtn.containsMouse
    readonly property int thickness: stickOnTopBtn.implicitHeight
    property real crossCenter: 0

    readonly property bool isVerticalLayout: _root ? _root.isVertical : false
    readonly property bool isRightEdge: _plasmoid ? _plasmoid.location === PlasmaCore.Types.RightEdge : false
    readonly property int headMargin: _settingsRoot ? _settingsRoot.spacing * 2 : 0

    readonly property real topOccupiedLength: isVerticalLayout ? (headMargin + stickOnTopBtn.width) : 0
    readonly property real bottomOccupiedLength: isVerticalLayout ? (headMargin + stickOnBottomBtn.width) : 0

    rotation: {
        if (!isVerticalLayout || !_plasmoid) {
            return 0;
        }

        if (_plasmoid.location === PlasmaCore.Types.LeftEdge) {
            return 90;
        } else if (_plasmoid.location === PlasmaCore.Types.RightEdge) {
            return -90;
        }
        return 0;
    }

    // For a bar rotated by +-90 degrees around its center, the center stays fixed.
    x: isVerticalLayout ? (crossCenter - width / 2) : 0
    y: isVerticalLayout && parent ? (parent.height / 2 - height / 2) : 0

    SettingsControls.Button{
        id: stickOnTopBtn
        latteView: headerSettings._latteView
        settingsRoot: headerSettings._settingsRoot
        visible: headerSettings.isVerticalLayout

        // Position with plain x: conditional undefined anchors can leave both
        // sides anchored on edge changes and stretch the button across the bar.
        y: 0
        // qmllint disable unqualified
        x: headerSettings.isRightEdge
           ? (headerSettings.width - headerSettings.headMargin - width)
           : headerSettings.headMargin
        // qmllint enable unqualified

        text: i18n("Stick On Top");
        tooltip: i18n("Stick maximum available space at top screen edge and ignore any top docks")
        checked: headerSettings._plasmoid && headerSettings._plasmoid.configuration
                 ? headerSettings._plasmoid.configuration.isStickedOnTopEdge : false
        iconPositionReversed: headerSettings.isRightEdge

        icon: SettingsControls.StickIcon{}

        onPressedChanged: {
            if (pressed && headerSettings._plasmoid && headerSettings._plasmoid.configuration) {
                headerSettings._plasmoid.configuration.isStickedOnTopEdge = !headerSettings._plasmoid.configuration.isStickedOnTopEdge;
            }
        }
    }


    SettingsControls.Button{
        id: stickOnBottomBtn
        latteView: headerSettings._latteView
        settingsRoot: headerSettings._settingsRoot
        visible: headerSettings.isVerticalLayout

        y: 0
        // qmllint disable unqualified
        x: headerSettings.isRightEdge
           ? headerSettings.headMargin
           : (headerSettings.width - headerSettings.headMargin - width)
        // qmllint enable unqualified

        text: i18n("Stick On Bottom");
        tooltip: i18n("Stick maximum available space at bottom screen edge and ignore any bottom docks")
        checked: headerSettings._plasmoid && headerSettings._plasmoid.configuration
                 ? headerSettings._plasmoid.configuration.isStickedOnBottomEdge : false
        iconPositionReversed: !headerSettings.isRightEdge

        icon: SettingsControls.StickIcon{}

        onPressedChanged: {
            if (pressed && headerSettings._plasmoid && headerSettings._plasmoid.configuration) {
                headerSettings._plasmoid.configuration.isStickedOnBottomEdge = !headerSettings._plasmoid.configuration.isStickedOnBottomEdge;
            }
        }
    }
}
