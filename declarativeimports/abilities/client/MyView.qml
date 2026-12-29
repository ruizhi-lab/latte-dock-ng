/*
    SPDX-FileCopyrightText: 2021 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

import org.kde.latte.abilities.definition as AbilityDefinition

AbilityDefinition.MyView {
    id: _myView
    property Item bridge: null
    readonly property bool isBridgeActive: bridge !== null

    isReady: ref.myView.isReady
    groupId: ref.myView.groupId

    inNormalState: ref.myView.inNormalState

    isHidden: ref.myView.isHidden
    isShownPartially: ref.myView.isShownPartially
    isShownFully: ref.myView.isShownFully
    isHidingBlocked: ref.myView.isHidingBlocked

    inEditMode: ref.myView.inEditMode
    inConfigureAppletsMode: ref.myView.inConfigureAppletsMode

    inSlidingIn: ref.myView.inSlidingIn
    inSlidingOut: ref.myView.inSlidingOut
    inRelocationAnimation: ref.myView.inRelocationAnimation
    inRelocationHiding: ref.myView.inRelocationHiding

    badgesIn3DStyle: ref.myView.badgesIn3DStyle

    alignment: safeInt(ref.myView, "alignment", 0)
    itemsAlignment: safeInt(ref.myView, "itemsAlignment", 0)
    visibilityMode: safeInt(ref.myView, "visibilityMode", -1)
    property int glassMaterial: _myView.safeInt(ref.myView, "glassMaterial", -1)

    backgroundOpacity: ref.myView.backgroundOpacity

    lastUsedActivity: ref.myView.lastUsedActivity

    screenGeometry: ref.myView.screenGeometry

    containmentActions: ref.myView.containmentActions

    itemShadow: ref.myView.itemShadow

    // Prefer Latte's panel-aware palette when no colorizer override is active,
    // so indicators/labels rendered on the panel always contrast with it
    // (correct for mixed themes like Klassy Light or Breeze 阴阳).
    palette: bridge && bridge.applyPalette ? bridge.palette
                                           : (bridge && bridge.panelPalette ? bridge.panelPalette : theme)

    readonly property AbilityDefinition.MyView local: AbilityDefinition.MyView {
        alignment: 0 // LatteCore.types.Center, not imported here
        itemsAlignment: 0 // LatteCore.types.Center, not imported here
        visibilityMode: -1 // LatteCore.types.None, not imported here
        isShownFully: true
        inEditMode: plasmoid.userConfiguring
        inConfigureAppletsMode: plasmoid.userConfiguring
    }

    Item {
        id: ref
        readonly property Item myView: bridge && bridge.myView ? bridge.myView.host : local
    }

    //! Bridge - Client assignment
    onIsBridgeActiveChanged: {
        if (isBridgeActive) {
            bridge.myView.client = _myView;
        }
    }

    Component.onCompleted: {
        if (isBridgeActive) {
            bridge.myView.client = _myView;
        }
    }

    Component.onDestruction: {
        if (isBridgeActive) {
            bridge.myView.client = null;
        }
    }

    function safeInt(source, propertyName, fallback) {
        if (!source) return fallback;
        var val = source[propertyName];
        return (typeof val === "number" && !isNaN(val)) ? val : fallback;
    }

    function inCurrentLayout() {
        return bridge && ref.myView.isReady ? ref.myView.inCurrentLayout() : true;
    }

    function action(name) {
        return bridge && ref.myView.isReady ? ref.myView.action(name) : null;
    }

    function appletIdForVisualIndex(index) {
        if (!bridge || !ref.myView.isReady || typeof ref.myView.appletIdForVisualIndex !== "function") {
            return -1;
        }

        return ref.myView.appletIdForVisualIndex(index);
    }

    function appletIdForAppletIndex(index) {
        if (!bridge || !ref.myView.isReady || typeof ref.myView.appletIdForAppletIndex !== "function") {
            return -1;
        }

        return ref.myView.appletIdForAppletIndex(index);
    }

    function addInternalSeparatorBeforeApplet(appletId) {
        if (!bridge || !ref.myView.isReady || typeof ref.myView.addInternalSeparatorBeforeApplet !== "function") {
            return false;
        }

        return ref.myView.addInternalSeparatorBeforeApplet(appletId);
    }

    function addInternalSeparatorAtLeftBoundaryOfApplet(appletId) {
        if (!bridge || !ref.myView.isReady || typeof ref.myView.addInternalSeparatorAtLeftBoundaryOfApplet !== "function") {
            return false;
        }

        return ref.myView.addInternalSeparatorAtLeftBoundaryOfApplet(appletId);
    }

    function addInternalSeparatorAtRightBoundaryOfApplet(appletId) {
        if (!bridge || !ref.myView.isReady || typeof ref.myView.addInternalSeparatorAtRightBoundaryOfApplet !== "function") {
            return false;
        }

        return ref.myView.addInternalSeparatorAtRightBoundaryOfApplet(appletId);
    }

    function removeInternalSeparatorAtLeftBoundaryOfApplet(appletId) {
        if (!bridge || !ref.myView.isReady || typeof ref.myView.removeInternalSeparatorAtLeftBoundaryOfApplet !== "function") {
            return false;
        }

        return ref.myView.removeInternalSeparatorAtLeftBoundaryOfApplet(appletId);
    }

    function removeInternalSeparatorAtRightBoundaryOfApplet(appletId) {
        if (!bridge || !ref.myView.isReady || typeof ref.myView.removeInternalSeparatorAtRightBoundaryOfApplet !== "function") {
            return false;
        }

        return ref.myView.removeInternalSeparatorAtRightBoundaryOfApplet(appletId);
    }
}
