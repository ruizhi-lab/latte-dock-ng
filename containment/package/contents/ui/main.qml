/*
    SPDX-FileCopyrightText: 2016 Smith AR <audoban@openmailbox.org>
    SPDX-FileCopyrightText: 2016 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Controls as QtControls
import QtQuick.Layouts
import QtQuick.Window
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.components as PlasmaComponents
import org.kde.plasma.plasmoid
import org.kde.kirigami as Kirigami

import org.kde.latte.abilities.host as AbilityHost

import org.kde.latte.core as LatteCore
import org.kde.latte.components as LatteComponents
import org.kde.latte.private.app as LatteApp
import org.kde.latte.private.containment as LatteContainment

import "abilities" as Ability
import "applet" as Applet
import "colorizer" as Colorizer
import "layouts" as Layouts
import "./background" as Background

ContainmentItem {
    id: root
    objectName: "containmentViewLayout"
    readonly property var containmentRootReference: root
    readonly property var latteViewReference: latteView
    readonly property var autosizeReference: autosize
    readonly property var visibilityManagerReference: visibilityManager
    readonly property var metricsReference: metrics
    readonly property var plasmoidReference: plasmoid
    readonly property var myViewReference: myView
    readonly property var backgroundReference: background
    readonly property var indexerReference: indexer
    readonly property var layouterReference: layouter

    // Decouple Kirigami theme from parent window to ensure every
    // containment (original or clone) resolves colors from the
    // same system palette regardless of per-window initialization.
    Kirigami.Theme.inherit: false
    Kirigami.Theme.colorSet: Kirigami.Theme.Window

    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft && !root.isVertical
    LayoutMirroring.childrenInherit: true

    //// BEGIN SIGNALS
    signal destroyInternalViewSplitters();
    signal emptyAreasWheel(QtObject wheel);
    signal separatorsUpdated();
    signal updateEffectsArea();
    signal updateIndexes();

    signal broadcastedToApplet(string pluginName, string action, variant value);
    //// END SIGNALS

    ////BEGIN properties
    readonly property int version: LatteCore.Environment.makeVersion(0,9,75)
    readonly property bool kirigamiLibraryIsFound: true

    property bool backgroundOnlyOnMaximized: plasmoid.configuration.backgroundOnlyOnMaximized

    readonly property bool viewIsAvailable: latteView && latteView.visibility && latteView.effects

    // KConfig enum values can be exposed as integer indexes or enum names.
    function dockStyleToIndex(styleValue) {
        return (styleValue === 1 || styleValue === "1" || styleValue === "Modern") ? 1 : 0;
    }
    readonly property int currentDockStyleIndex: dockStyleToIndex(plasmoid.configuration.dockStyle)
    // Layouts saved before these options existed inherit their selected
    // preset. An explicit option always takes precedence over that fallback.
    function presetOptionEnabled(value) {
        return latteView ? latteView.presetOptionEnabled(value, currentDockStyleIndex) : false; // qmllint disable unqualified missing-property
    }

    readonly property bool panelJustifyGroupsEnabled: effectiveViewType === LatteCore.types.PanelView
                                                     && latteView && latteView.alignment === LatteCore.types.Justify
    readonly property bool singleRowLayoutEnabled: !panelJustifyGroupsEnabled
                                                  && presetOptionEnabled(plasmoid.configuration.singleRowLayout)

    function movePanelBoundary(boundary, appletsBefore) {
        if (!root.blueprintEditing || !root.panelJustifyGroupsEnabled) {
            return;
        }
        layouter.appletsInParentChange = true;
        fastLayoutManager.movePanelBoundary(boundary, appletsBefore);
        layouter.appletsInParentChange = false;
        root.updateIndexes();
        layouter.updateSizeForAppletsInFill();
    }

    function restoreCommittedAppletOrder() {
        fastLayoutManager.requestAppletsOrder(fastLayoutManager.order);
        root.updateIndexes();
        layouter.updateSizeForAppletsInFill();
    }

    onPanelJustifyGroupsEnabledChanged: {
        if (!root.inStartup && fastLayoutManager) {
            fastLayoutManager.moveAppletsBasedOnJustifyAlignment();
            root.updateIndexes();
            layouter.updateSizeForAppletsInFill();
        }
    }
    readonly property bool roundedBackgroundEnabled: presetOptionEnabled(plasmoid.configuration.roundedBackground)
    readonly property bool adaptiveItemSpacingEnabled: presetOptionEnabled(plasmoid.configuration.adaptiveItemSpacing)
    readonly property bool automaticFloatingGapEnabled: presetOptionEnabled(plasmoid.configuration.automaticFloatingGap)
    readonly property bool compactIndicatorsEnabled: presetOptionEnabled(plasmoid.configuration.compactIndicators)
    property bool modernAlignmentNormalizationGuard: false

    function normalizedAlignmentForModern(alignmentValue) {
        return alignmentValue;
    }

    function enforceModernAlignmentCompatibility() {
        if (!root.singleRowLayoutEnabled || root.modernAlignmentNormalizationGuard) {
            return false;
        }

        var normalizedConfigAlignment = root.normalizedAlignmentForModern(plasmoid.configuration.alignment);
        var normalizedViewAlignment = latteView ? root.normalizedAlignmentForModern(latteView.alignment) : normalizedConfigAlignment;
        var changed = false;

        root.modernAlignmentNormalizationGuard = true;

        if (plasmoid.configuration.alignment !== normalizedConfigAlignment) {
            plasmoid.configuration.alignment = normalizedConfigAlignment;
            changed = true;
        }

        if (latteView && latteView.alignment !== normalizedViewAlignment) {
            latteView.alignment = normalizedViewAlignment;
            changed = true;
        }

        root.modernAlignmentNormalizationGuard = false;
        return changed;
    }

    //! Blur must not be disabled when the user picks a custom translucency value, or it will be unusable
    property bool blurEnabled: plasmoid.configuration.blurEnabled && (!forceTransparentPanel || forcePanelForBusyBackground)

    onBlurEnabledChanged: updateEffectsArea()

    readonly property bool inDraggingOverAppletOrOutOfContainment: latteView && latteView.containsDrag && !backDropArea.containsDrag

    readonly property Item dragInfo: Item {
        property bool entered: backDropArea.dragInfo.entered
        property bool isTask: backDropArea.dragInfo.isTask
        property bool isPlasmoid: backDropArea.dragInfo.isPlasmoid
        property bool isSeparator: backDropArea.dragInfo.isSeparator
        property bool isLatteTasks: backDropArea.dragInfo.isLatteTasks
        property bool onlyLaunchers: backDropArea.dragInfo.onlyLaunchers
    }

    property bool containsOnlyPlasmaTasks: latteView ? latteView.extendedInterface.hasPlasmaTasks && !latteView.extendedInterface.hasLatteTasks : false
    property bool dockContainsMouse: latteView && latteView.visibility ? latteView.visibility.containsMouse : false

    property bool disablePanelShadowMaximized: plasmoid.configuration.disablePanelShadowForMaximized && LatteCore.WindowSystem.compositingActive
    property bool drawShadowsExternal: false

    // View forwards the containment's C++ notification. The plasmoid
    // wrapper may miss an exit, and writing false from a poll breaks re-entry.
    // qmllint disable missing-property
    readonly property bool editMode: root.latteView ? root.latteView.inEditMode : plasmoid.userConfiguring
    readonly property bool blueprintEditing: editMode && root.latteView && root.latteView.blueprintEditing
    property Item blueprintWidget: null
    property Item blueprintBoundary: null

    function clearBlueprintHover() {
        blueprintHoverLeave.stop();
        blueprintWidget = null;
        blueprintBoundary = null;
    }

    Connections {
        target: root.latteView
        function onScreenGeometryChanged() { root.clearBlueprintHover(); }
        function onDockLocationChanged() { root.clearBlueprintHover(); }
    }

    onBlueprintEditingChanged: {
        if (!blueprintEditing) {
            clearBlueprintHover();
        }
    }

    function updateBlueprintHover(widget, hovered) {
        if (hovered && blueprintEditing) {
            blueprintHoverLeave.stop();
            blueprintBoundary = null;
            blueprintWidget = widget;
        } else if (blueprintWidget === widget) {
            blueprintHoverLeave.restart();
        }
    }

    function activateBlueprintWidgetAction(actionId: string) {
        const appletId = blueprintWidget ? blueprintWidget.backendAppletId : -1;
        clearBlueprintHover();
        layoutsContainer.widgetMenu.triggerWidgetEditAction(appletId, actionId);
    }

    // qmllint enable missing-property
    property bool windowIsTouching: latteView && latteView.windowsTracker
                                    && (latteView.windowsTracker.currentScreen.activeWindowTouching
                                        || latteView.windowsTracker.currentScreen.activeWindowTouchingEdge
                                        || hasExpandedApplet)

    property bool floatingInternalGapIsForced: plasmoid.configuration.floatingInternalGapIsForced

    property bool hasFloatingGapInputEventsDisabled: root.screenEdgeMarginEnabled
                                                     && !parabolic.isEnabled
                                                     && !root.floatingInternalGapIsForced

    property bool forceSolidPanel: (latteView && latteView.visibility
                                    && LatteCore.WindowSystem.compositingActive
                                    && userShowPanelBackground
                                    && ( (plasmoid.configuration.solidBackgroundForMaximized
                                          && !(hasExpandedApplet && !plasmaBackgroundForPopups)
                                          && (latteView.windowsTracker.currentScreen.existsWindowTouching
                                              || latteView.windowsTracker.currentScreen.existsWindowTouchingEdge))
                                        || (hasExpandedApplet && plasmaBackgroundForPopups) ))
                                   || !LatteCore.WindowSystem.compositingActive

    property bool forceTransparentPanel: root.backgroundOnlyOnMaximized
                                         && latteView && latteView.visibility
                                         && LatteCore.WindowSystem.compositingActive
                                         && !forceSolidPanel
                                         && !(latteView.windowsTracker.currentScreen.existsWindowTouching
                                              || latteView.windowsTracker.currentScreen.existsWindowTouchingEdge)
                                         && !(windowColors === LatteContainment.types.ActiveWindowColors && selectedWindowsTracker.existsWindowActive)

    property bool forcePanelForBusyBackground: userShowPanelBackground && (normalBusyForTouchingBusyVerticalView
                                                                           || ( root.forceTransparentPanel
                                                                               && colorizerManager.backgroundIsBusy
                                                                               && root.themeColors === LatteContainment.types.SmartThemeColors))

    property bool normalBusyForTouchingBusyVerticalView: (latteView && latteView.windowsTracker /*is touching a vertical view that is in busy state and the user prefers isBusy transparency*/
                                                          && latteView.windowsTracker.currentScreen.isTouchingBusyVerticalView
                                                          && plasmoid.configuration.backgroundOnlyOnMaximized)

    property bool hideThickScreenGap: false /*set through binding*/
    property bool hideLengthScreenGaps: false /*set through binding*/

    property bool mirrorScreenGap: screenEdgeMarginEnabled
                                   && plasmoid.configuration.floatingGapIsMirrored
                                   && latteView.visibility.mode === LatteCore.types.AlwaysVisible



    property int themeColors: plasmoid.configuration.themeColors
    property int windowColors: plasmoid.configuration.windowColors

    property bool colorizerEnabled: plasmoid.configuration.customBackgroundColorEnabled || themeColors !== LatteContainment.types.PlasmaThemeColors || windowColors !== LatteContainment.types.NoneWindowColors

    property bool plasmaBackgroundForPopups: plasmoid.configuration.plasmaBackgroundForPopups

    readonly property bool hasExpandedApplet: latteView && latteView.extendedInterface.hasExpandedApplet;

    property bool closeActiveWindowEnabled: plasmoid.configuration.closeActiveWindowEnabled
    property bool dragActiveWindowEnabled: plasmoid.configuration.dragActiveWindowEnabled
    property bool immutable: plasmoid.immutable
    property bool inFullJustify: (plasmoid.configuration.alignment === LatteCore.types.Justify) && (maxLengthPerCentage===100)
    property bool inStartup: true

    // Use edge location as the source of truth during relocation; formFactor can
    // be temporarily stale while the view is moving between edges.
    readonly property bool _edgeIsVertical: plasmoid.location === PlasmaCore.Types.LeftEdge
                                            || plasmoid.location === PlasmaCore.Types.RightEdge
    readonly property bool _edgeIsHorizontal: plasmoid.location === PlasmaCore.Types.TopEdge
                                              || plasmoid.location === PlasmaCore.Types.BottomEdge
    property bool isHorizontal: _edgeIsHorizontal ? true
                                                  : (_edgeIsVertical ? false : (plasmoid.formFactor === PlasmaCore.Types.Horizontal))
    property bool isVertical: !isHorizontal

    property bool mouseWheelActions: plasmoid.configuration.mouseWheelActions
    property bool onlyAddingStarup: true //is used for the initialization phase in startup where there aren't removals, this variable provides a way to grow icon size

    property bool smallAutomaticIconJumps: true

    property bool userShowPanelBackground: LatteCore.WindowSystem.compositingActive ? plasmoid.configuration.useThemePanel : true
    property bool useThemePanel: noApplets === 0 || !LatteCore.WindowSystem.compositingActive ?
                                     true : (plasmoid.configuration.useThemePanel || plasmoid.configuration.solidBackgroundForMaximized)

    readonly property int minAppletLengthInConfigure: 16
    readonly property int maxJustifySplitterSize: 64

    property bool maximizeWhenMaximized: plasmoid.configuration.maximizeWhenMaximized;
    property real minLengthPerCentage: plasmoid.configuration.minLength
    property real maxLengthPerCentage: hideLengthScreenGaps ? 100 : plasmoid.configuration.maxLength

    property int minLength: {
        if (myView.alignment === LatteCore.types.Justify) {
            return maxLength;
        }

        if (root.isHorizontal) {
            return width * (minLengthPerCentage/100)
        } else {
            return height * (minLengthPerCentage/100)
        }
    }

    property int maxLength: {
        const maximize = maximizeWhenMaximized && latteView && latteView.windowsTracker
                         && latteView.windowsTracker.currentScreen.existsWindowMaximized;
        if (root.isHorizontal) {
            return maximize ? width : width * (maxLengthPerCentage/100)
        } else {
            return maximize ? height : height * (maxLengthPerCentage/100)
        }
    }

    property int scrollAction: plasmoid.configuration.scrollAction
    property bool scrollAppletsEnabled: plasmoid.configuration.scrollAppletsEnabled
    property bool autoScrollAppletsEnabled: scrollAppletsEnabled && plasmoid.configuration.autoScrollAppletsEnabled
    property int manualScrollAppletsType: scrollAppletsEnabled ? plasmoid.configuration.manualScrollAppletsType : 0

    property bool panelOutline: plasmoid.configuration.panelOutline
    property int panelEdgeSpacing: Math.max(background.lengthMargins, 1.5*myView.itemShadow.size)

    property bool backgroundShadowsInRegularStateEnabled: LatteCore.WindowSystem.compositingActive
                                                          && userShowPanelBackground
                                                          && plasmoid.configuration.panelShadows

    property bool panelShadowsActive: {
        if (!userShowPanelBackground) {
            return false;
        }

        var forcedNoShadows = (plasmoid.configuration.panelShadows && disablePanelShadowMaximized
                               && latteView && latteView.windowsTracker && latteView.windowsTracker.currentScreen.activeWindowMaximized);

        if (forcedNoShadows) {
            return false;
        }

        var transparencyCheck = (blurEnabled || (!blurEnabled && background.currentOpacity>20));

        //! Draw shadows for isBusy state only when current background opacity is greater than 10%
        if (plasmoid.configuration.panelShadows && root.forcePanelForBusyBackground && transparencyCheck) {
            return true;
        }

        if (( (plasmoid.configuration.panelShadows && !root.backgroundOnlyOnMaximized)
             || (plasmoid.configuration.panelShadows && root.backgroundOnlyOnMaximized && !root.forceTransparentPanel))
                && !forcedNoShadows) {
            return true;
        }

        if (hasExpandedApplet && plasmaBackgroundForPopups) {
            return true;
        }

        return false;
    }

    property int offset: {
        if (root.isHorizontal) {
            return width * (plasmoid.configuration.offset/100);
        } else {
            return height * (plasmoid.configuration.offset/100)
        }
    }

    property int editShadow: {
        if (!LatteCore.WindowSystem.compositingActive) {
            return 0;
        } else if (latteView && latteView.screenGeometry) {
            return latteView.screenGeometry.height/90;
        } else {
            return 7;
        }
    }

    property bool screenEdgeMarginEnabled: plasmoid.configuration.screenEdgeMargin >= 0

    property int widthMargins: root.isVertical ? metrics.totals.thicknessEdges : metrics.totals.lengthEdges
    property int heightMargins: root.isHorizontal ? metrics.totals.thicknessEdges : metrics.totals.lengthEdges

    property var iconsArray: [16, 22, 32, 48, 64, 96, 128, 256]

    property Item toolBox

    readonly property alias animations: _animations
    readonly property alias autosize: _autosize
    readonly property alias background: _background
    readonly property alias debug: _debug
    readonly property alias environment: _environment
    readonly property alias indexer: _indexer
    readonly property alias indicators: _indicators
    readonly property alias layouter: _layouter
    readonly property alias launchers: _launchers
    readonly property alias metrics: _metrics
    readonly property alias myView: _myView
    readonly property alias parabolic: _parabolic
    readonly property alias thinTooltip: _thinTooltip
    readonly property alias userRequests: _userRequests

    readonly property alias maskManager: visibilityManager
    readonly property alias layoutsContainerItem: layoutsContainer

    readonly property alias latteView: _interfaces.view

    // Existing NG docks can match the historical Panel predicate by accident.
    // Only participating views derive their type from the live settings.
    readonly property int effectiveViewType: {
        if (!plasmoid.configuration.panelBehaviorEnabled || !latteView || !latteView.visibility
                || (screenEdgeMarginEnabled && floatingInternalGapIsForced)
                || background.customShadowedRectangleIsEnabled) {
            return LatteCore.types.DockView;
        }

        const fixedLength = plasmoid.configuration.minLength === plasmoid.configuration.maxLength;
        const panelLayout = latteView.alignment === LatteCore.types.Justify || fixedLength;
        return panelLayout && background.isGreaterThanItemThickness && parabolic.factor.maxZoom === 1
                ? LatteCore.types.PanelView : LatteCore.types.DockView;
    }

    Binding {
        target: root.latteView
        property: "type"
        value: root.effectiveViewType
        when: root.viewIsAvailable && !root.inStartup
        restoreMode: Binding.RestoreNone
    }
    Binding {
        target: root.latteView
        property: "pointerPollingEnabled"
        value: root.autoScrollAppletsEnabled
        when: root.viewIsAvailable
        restoreMode: Binding.RestoreNone
    }
    readonly property alias layoutsManager: _interfaces.layoutsManager
    readonly property alias shortcutsEngine: _interfaces.globalShortcuts
    readonly property alias themeExtended: _interfaces.themeExtended
    readonly property alias universalSettings: _interfaces.universalSettings

    readonly property QtObject selectedWindowsTracker: {
        if (latteView && latteView.windowsTracker) {
            switch(plasmoid.configuration.activeWindowFilter) {
            case LatteContainment.types.ActiveInCurrentScreen:
                return latteView.windowsTracker.currentScreen;
            case LatteContainment.types.ActiveFromAllScreens:
                return latteView.windowsTracker.allScreens;
            }
        }

        return null;
    }

    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground

    //// BEGIN properties in functions
    property int noApplets: {
        var count1 = 0;
        var count2 = 0;

        count1 = layoutsContainer.mainLayout.children.length;
        var tempLength = layoutsContainer.mainLayout.children.length;

        for (var i=tempLength-1; i>=0; --i) {
            var applet = layoutsContainer.mainLayout.children[i];
            if (applet && (applet === dndSpacer ||  applet.isInternalViewSplitter))
                count1--;
        }

        count2 = layoutsContainer.endLayout.children.length;
        tempLength = layoutsContainer.endLayout.children.length;

        for (var i=tempLength-1; i>=0; --i) {
            var applet = layoutsContainer.endLayout.children[i];
            if (applet && (applet === dndSpacer || applet.isInternalViewSplitter))
                count2--;
        }

        return (count1 + count2);
    }

    ///The index of user's current icon size
    property int currentIconIndex:{
        for(var i=iconsArray.length-1; i>=0; --i){
            if(iconsArray[i] === metrics.iconSize){
                return i;
            }
        }
        return 3;
    }

    //// END properties in functions

    ////////////////END properties

    //////////////START OF BINDINGS

    //! Wait until the mouse leaves the view
    Binding {
        target: root
        property: "hideThickScreenGap"
        when: !(plasmoid.configuration.floatingGapHidingWaitsMouse && dockContainsMouse)
        value: screenEdgeMarginEnabled
               && plasmoid.configuration.hideFloatingGapForMaximized
               && latteView && latteView.windowsTracker
               && latteView.windowsTracker.currentScreen.existsWindowMaximized
    }

    //! Binding is needed in order for hideLengthScreenGaps to be activated or not only after
    //! View sliding in/out has finished. This way the animation is smoother.
    Binding{
        target: root
        property: "hideLengthScreenGaps"
        when: latteView && latteView.positioner && latteView.visibility
              && !(plasmoid.configuration.floatingGapHidingWaitsMouse && dockContainsMouse)
        value: (hideThickScreenGap
                && (latteView.visibility.mode === LatteCore.types.AlwaysVisible
                    || latteView.visibility.mode === LatteCore.types.WindowsGoBelow)
                && (plasmoid.configuration.alignment === LatteCore.types.Justify)
                && plasmoid.configuration.maxLength>85)
    }

    //////////////END OF BINDINGS


    //////////////START OF CONNECTIONS
    onEditModeChanged: {
        if (!editMode) {
            layouter.updateSizeForAppletsInFill();
        }

        // Cancel any in-progress edit-mode sort-drag when leaving edit mode.
        if (!editMode) {
            for (const layout of [layoutsContainer.startLayout, layoutsContainer.mainLayout, layoutsContainer.endLayout]) {
                for (const child of layout.children) {
                    if (child && child.isSortDragging) {
                        child.cancelSortDrag();
                    }
                }
            }
        }

        //! This is used in case the dndspacer has been left behind
        //! e.g. the user drops a folder and a context menu is appearing
        //! but the user decides to not make a choice for the applet type
        if (dndSpacer.parent !== root) {
            dndSpacer.parent = root;
        }

        // Propagate edit mode to task plasmoid instances by direct
        // assignment so TaskMouseArea can block clicks during edit mode.
        var layouts = [layoutsContainer.startLayout, layoutsContainer.mainLayout, layoutsContainer.endLayout];
        for (var li = 0; li < layouts.length; ++li) {
            var children = layouts[li].children;
            for (var i = 0; i < children.length; ++i) {
                var item = children[i];
                if (item && item.applet && item.indexerIsSupported) {
                    try { item.applet.containmentEditing = editMode; } catch (e) {}
                }
            }
        }

        // The view may disappear before the containment finishes unloading.
        if (latteView && latteView.visibility) {
            if (editMode) {
                latteView.visibility.addBlockHidingEvent("main[qml]::inEditMode()");
            } else {
                latteView.visibility.removeBlockHidingEvent("main[qml]::inEditMode()");
            }
        }
    }

    //! It is used only when the user chooses different alignment types and not during startup
    Connections {
        target: latteView ? latteView : null
        function onAlignmentChanged() {
            if (root.inStartup) {
                return;
            }

            if (root.modernAlignmentNormalizationGuard) {
                return;
            }

            if (latteView.alignment === LatteCore.types.NoneAlignment) {
                return;
            }

            if (root.singleRowLayoutEnabled) {
                var effectiveAlignment = root.normalizedAlignmentForModern(latteView.alignment);

                if (latteView.alignment !== effectiveAlignment) {
                    root.modernAlignmentNormalizationGuard = true;
                    latteView.alignment = effectiveAlignment;
                    root.modernAlignmentNormalizationGuard = false;
                    return;
                }

                layouter.appletsInParentChange = true;

                if (effectiveAlignment === LatteCore.types.Justify) {
                    if (parabolic) {
                        parabolic.sglClearZoom();
                    }

                    // Keeping items together uses a single applet flow. The legacy
                    // three-layout split used for classic Justify can drift to
                    // side-only placement under Qt6 and ends up left/right aligned.
                    fastLayoutManager.joinLayoutsToMainLayout();
                    root.forceModernAppletsToMainLayout();
                    root.destroyInternalViewSplitters();
                    root.forceDestroyInternalSplittersNow();
                    root.resetModernParabolicOffsets();
                } else {
                    fastLayoutManager.joinLayoutsToMainLayout();
                    root.forceModernAppletsToMainLayout();

                    // Keep this unconditional for modern mode. Depending on the
                    // configuration signal order, previousalignment can already
                    // be updated when this handler runs.
                    root.destroyInternalViewSplitters();
                    root.forceDestroyInternalSplittersNow();
                    root.resetModernParabolicOffsets();

                    // Catch delayed splitter creation/connection ordering.
                    Qt.callLater(function() {
                        root.forceDestroyInternalSplittersNow();
                        root.resetModernParabolicOffsets();
                    });
                }

                layouter.appletsInParentChange = false;

                root.updateIndexes();
                plasmoid.configuration.alignment = effectiveAlignment;
                fastLayoutManager.save();

                if (effectiveAlignment === LatteCore.types.Justify) {
                    root.forceModernAppletsToMainLayout();
                    layouter.updateSizeForAppletsInFill();
                    root.forceModernAppletsToMainLayout();
                } else {
                    root.forceModernAppletsToMainLayout();
                    layouter.updateSizeForAppletsInFill();
                    root.forceModernAppletsToMainLayout();
                }
                Qt.callLater(function() {
                    root.forceModernAppletsToMainLayout();
                    root.resetModernParabolicOffsets();
                    layouter.updateSizeForAppletsInFill();
                });
                return;
            }

            layouter.appletsInParentChange = true;

            fastLayoutManager.moveAppletsBasedOnJustifyAlignment();

            layouter.appletsInParentChange = false;

            root.updateIndexes();
            plasmoid.configuration.alignment = latteView.alignment;
            fastLayoutManager.save();
            layouter.updateSizeForAppletsInFill();
        }
    }

    onSingleRowLayoutEnabledChanged: {
        if (root.inStartup) {
            return;
        }

        if (!latteView || root.modernAlignmentNormalizationGuard) {
            return;
        }

        layouter.appletsInParentChange = true;

        if (root.singleRowLayoutEnabled) {
            root.enforceModernAlignmentCompatibility();
            fastLayoutManager.joinLayoutsToMainLayout();
            root.forceModernAppletsToMainLayout();
            root.destroyInternalViewSplitters();
            root.forceDestroyInternalSplittersNow();
            root.resetModernParabolicOffsets();
        } else if (root.panelJustifyGroupsEnabled) {
            fastLayoutManager.moveAppletsBasedOnJustifyAlignment();
        } else {
            fastLayoutManager.joinLayoutsToMainLayout();
            root.destroyInternalViewSplitters();
            root.forceDestroyInternalSplittersNow();
        }

        layouter.appletsInParentChange = false;

        root.updateIndexes();
        fastLayoutManager.save();
        layouter.updateSizeForAppletsInFill();
    }

    onLatteViewChanged: {
        if (latteView) {
            if (latteView.positioner) {
                latteView.positioner.hidingForRelocationStarted.connect(visibilityManager.slotHideDockDuringLocationChange);
                latteView.positioner.showingAfterRelocationFinished.connect(visibilityManager.slotShowDockAfterLocationChange);
            }

            if (latteView.visibility) {
                latteView.visibility.onContainsMouseChanged.connect(visibilityManager.slotContainsMouseChanged);
                latteView.visibility.onMustBeHide.connect(visibilityManager.slotMustBeHide);
                latteView.visibility.onMustBeShown.connect(visibilityManager.slotMustBeShown);
            }
        }
    }

    Connections {
        target: latteView
        function onPositionerChanged() {
            if (latteView.positioner) {
                latteView.positioner.hidingForRelocationStarted.connect(visibilityManager.slotHideDockDuringLocationChange);
                latteView.positioner.showingAfterRelocationFinished.connect(visibilityManager.slotShowDockAfterLocationChange);
                repairAppletContainersTimer.restart();
            }
        }

        function onVisibilityChanged() {
            if (latteView.visibility) {
                latteView.visibility.onContainsMouseChanged.connect(visibilityManager.slotContainsMouseChanged);
                latteView.visibility.onMustBeHide.connect(visibilityManager.slotMustBeHide);
                latteView.visibility.onMustBeShown.connect(visibilityManager.slotMustBeShown);
            }
        }
    }

    Connections {
        target: plasmoid
        function onLocationChanged() {
            root.resetModernParabolicOffsets();
            repairAppletContainersTimer.restart();
        }
        function onFormFactorChanged() {
            root.resetModernParabolicOffsets();
            repairAppletContainersTimer.restart();
        }
    }

    Connections {
        target: latteView && latteView.positioner ? latteView.positioner : null
        function onShowingAfterRelocationFinished() {
            root.resetModernParabolicOffsets();
            repairAppletContainersTimer.restart();
        }
    }


    onMaxLengthChanged: {
        layouter.updateSizeForAppletsInFill();
    }

    onToolBoxChanged: {
        if (toolBox) {
            toolBox.visible = false;
        }
    }

    onIsVerticalChanged: {
        if (isVertical) {
            if (plasmoid.configuration.alignment === LatteCore.types.Left)
                plasmoid.configuration.alignment = LatteCore.types.Top;
            else if (plasmoid.configuration.alignment === LatteCore.types.Right)
                plasmoid.configuration.alignment = LatteCore.types.Bottom;
        } else {
            if (plasmoid.configuration.alignment === LatteCore.types.Top)
                plasmoid.configuration.alignment = LatteCore.types.Left;
            else if (plasmoid.configuration.alignment === LatteCore.types.Bottom)
                plasmoid.configuration.alignment = LatteCore.types.Right;
        }
    }

    function configureAction() {
        // Plasma adds this optional applet method dynamically; preserve the
        // plasmoid as its call receiver.
        var appletAction = plasmoid.action;
        if (typeof appletAction === "function") {
            return appletAction.call(plasmoid, "configure");
        }

        if (typeof Plasmoid.internalAction === "function") {
            return Plasmoid.internalAction("configure");
        }

        if (Plasmoid.contextualActions) {
            for (var i = 0; i < Plasmoid.contextualActions.length; ++i) {
                var candidate = Plasmoid.contextualActions[i];
                if (!candidate) {
                    continue;
                }

                if (candidate.objectName === "configure" || candidate.name === "configure") {
                    return candidate;
                }
            }
        }

        return null;
    }

    Component.onCompleted: {
        upgrader_v010_alignment();

        root.enforceModernAlignmentCompatibility();

        fastLayoutManager.restore();

        initTimer.start();

        var action = configureAction();
        if (action) {
            action.visible = !plasmoid.immutable;
            action.enabled = !plasmoid.immutable;
        }
    }

    Component.onDestruction: {
        layouter.appletsInParentChange = true;
        fastLayoutManager.save();

        if (latteView) {
            if (latteView.positioner) {
                latteView.positioner.hidingForRelocationStarted.disconnect(visibilityManager.slotHideDockDuringLocationChange);
                latteView.positioner.showingAfterRelocationFinished.disconnect(visibilityManager.slotShowDockAfterLocationChange);
            }

            if (latteView.visibility) {
                latteView.visibility.onContainsMouseChanged.disconnect(visibilityManager.slotContainsMouseChanged);
                latteView.visibility.onMustBeHide.disconnect(visibilityManager.slotMustBeHide);
                latteView.visibility.onMustBeShown.disconnect(visibilityManager.slotMustBeShown);
            }
        }
    }

    Containment.onAppletAdded: function(applet, geometryHint) {
        // The C++ drag-drop and separator paths register a one-shot insertion
        // request before creating the applet. Taking it consumes it, so this
        // handler never has to write manager state back.
        var pendingIndex = fastLayoutManager.takeAppletInsertionIndex();
        if (pendingIndex >= 0) {
            fastLayoutManager.addAppletItem(applet, pendingIndex);
        } else {
            // Plasma 6: signal is appletAdded(Plasma::Applet*, const QRectF&).
            // The geometry hint is not used because Latte determines the
            // insertion position from its saved layout.
            var order = fastLayoutManager.order;
            if (order && order.length > 0 && order.indexOf(applet.id) < 0) {
                // New applet (e.g. double-click from Widget Explorer):
                // place at end of left-side widgets (just before systray).
                var defaultIdx = fastLayoutManager.defaultInsertionIndex();
                fastLayoutManager.addAppletItem(applet, defaultIdx);
            }
            // else: startup saved applet — skip, the repair timer will
            // create containers at the correct positions from saved order.
        }

        runtimeAppletRepairTimer.schedule();
    }

    Containment.onAppletRemoved: function(applet) {
        fastLayoutManager.removeAppletItem(applet);
        runtimeAppletRepairTimer.schedule();
    }

    Plasmoid.onImmutableChanged: {
        var action = configureAction();
        if (action) {
            action.visible = !plasmoid.immutable;
            action.enabled = !plasmoid.immutable;
        }
    }
    //////////////END OF CONNECTIONS

    //////////////START OF FUNCTIONS
    function createAppletItem(applet) {
        var appletContainer = appletItemComponent.createObject(dndSpacer.parent);

        if (!initAppletContainer(appletContainer, applet)) {
            // The applet's QML graphic object may not be ready yet at startup.
            // Defer with a Timer and retry; if it still fails after a few
            // attempts give up silently to avoid log noise.
            var retryCount = 0;
            var retryTimer = appletRetryTimerComponent.createObject(appletContainer);
            retryTimer.triggered.connect(function() {
                retryCount++;
                if (initAppletContainer(appletContainer, applet)) {
                    retryTimer.stop();
                    retryTimer.destroy();
                    // Use opacity-based visibility instead of visible:false
                    // to avoid triggering applet internal element state resets.
                    // (Same WorkAround pattern as LayoutsContainer.qml:22)
                    appletContainer.opacity = Qt.binding(function() {
                        return appletContainerShouldBeVisible(appletContainer) ? 1 : 0;
                    });
                } else if (retryCount >= 80) { // ~4s
                    retryTimer.stop();
                    retryTimer.destroy();
                    appletContainer.destroy();
                }
            });
            retryTimer.start();
            return appletContainer;
        }

        // don't show applet if it chooses to be hidden but still make it accessible in the panelcontroller
        // Use opacity-based visibility instead of visible:false
        // to avoid triggering applet internal element state resets.
        // (Same WorkAround pattern as LayoutsContainer.qml:22)
        appletContainer.opacity = Qt.binding(function() {
            return appletContainerShouldBeVisible(appletContainer) ? 1 : 0;
        });
        return appletContainer;
    }

    function appletContainerShouldBeVisible(appletContainer) {
        return (appletContainer.applet
                && (appletContainer.status !== PlasmaCore.Types.HiddenStatus
                    || appletContainer.keepVisibleOnHiddenStatus))
               && !appletContainer.isHidden;
    }

    function appletPluginName(applet) {
        if (!applet) {
            return "";
        }

        var directName = (applet.pluginName !== undefined && applet.pluginName !== null) ? String(applet.pluginName) : "";
        if (directName !== "") {
            return directName;
        }

        if (applet.metaData !== undefined && applet.metaData && applet.metaData.pluginId !== undefined) {
            var metadataName = (applet.metaData.pluginId !== null) ? String(applet.metaData.pluginId) : "";
            if (metadataName !== "") {
                return metadataName;
            }
        }

        if (applet.applet !== undefined && applet.applet && applet.applet !== applet) {
            var backendName = appletPluginName(applet.applet);
            if (backendName !== "") {
                return backendName;
            }
        }

        if (applet.plasmoid !== undefined && applet.plasmoid && applet.plasmoid !== applet) {
            var plasmoidName = appletPluginName(applet.plasmoid);
            if (plasmoidName !== "") {
                return plasmoidName;
            }
        }

        return "";
    }

    function resolveAppletItem(applet) {
        if (!applet) {
            return null;
        }

        if (applet.anchors !== undefined) {
            return applet;
        }

        if (fastLayoutManager && typeof fastLayoutManager.resolveAppletQuickItem === "function") {
            var resolvedAppletItem = fastLayoutManager.resolveAppletQuickItem(applet);
            if (resolvedAppletItem && resolvedAppletItem.anchors !== undefined) {
                return resolvedAppletItem;
            }
        }

        if (typeof Containment.itemFor === "function") {
            var containmentApplet = Containment.itemFor(applet);
            if (containmentApplet) {
                return containmentApplet;
            }
        }

        if (typeof Plasmoid.itemFor === "function") {
            var containmentAppletItem = Plasmoid.itemFor(applet);
            if (containmentAppletItem) {
                return containmentAppletItem;
            }
        }

        if (applet.hasOwnProperty("item") && applet.item) {
            return applet.item;
        }

        if (applet.hasOwnProperty("_plasma_graphicObject") && applet._plasma_graphicObject) {
            return applet._plasma_graphicObject;
        }

        return applet;
    }

    function initAppletContainer(appletContainer, applet) {
        // Publish identity even before the visual item is ready. LayoutManager
        // uses it to find the pending container during repair and removal.
        appletContainer.backendAppletRef = applet;
        appletContainer.sourceAppletPluginName = appletPluginName(applet);

        var appletItem = resolveAppletItem(applet);
        if (!appletItem || appletItem.anchors === undefined) {
            return false;
        }

        appletContainer.applet = appletItem;
        appletItem.parent = appletContainer.appletWrapper;
        appletItem.anchors.fill = appletContainer.appletWrapper;
        // Don't override visible with imperative assignment;
        // QQuickItem defaults to visible=true and the applet manages its own state.
        return true;
    }

    // Older separately installed containment plugins may still call this root
    // factory during a mixed upgrade; the current LayoutManager no longer uses it.
    function createJustifySplitter() {
        var splitter = appletItemComponent.createObject(root);
        splitter.internalSplitterId = internalViewSplittersCount()+1;
        splitter.visible = true;
        return splitter;
    }

    function forceDestroyInternalSplittersNow() {
        var layouts = [layoutsContainer.startLayout, layoutsContainer.mainLayout, layoutsContainer.endLayout];

        for (var li = 0; li < layouts.length; ++li) {
            var layout = layouts[li];
            if (!layout) {
                continue;
            }

            for (var i = layout.children.length - 1; i >= 0; --i) {
                var item = layout.children[i];
                if (item && item.isInternalViewSplitter) {
                    item.destroy();
                }
            }
        }
    }

    function resetModernParabolicOffsets() {
        if (layoutsContainer && layoutsContainer.mainLayout) {
            if (layoutsContainer.mainLayout.startParabolicSpacer) {
                layoutsContainer.mainLayout.startParabolicSpacer.length = 0;
            }

            if (layoutsContainer.mainLayout.endParabolicSpacer) {
                layoutsContainer.mainLayout.endParabolicSpacer.length = 0;
            }
        }

        if (parabolic) {
            parabolic.setCurrentParabolicItem(null);
            parabolic.setCurrentParabolicItemIndex(-1);
            parabolic.setDirectRenderingEnabled(false);
            parabolic.sglClearZoom();
        }
    }

    function forceModernAppletsToMainLayout() {
        if (!root.singleRowLayoutEnabled || !layoutsContainer || !layoutsContainer.mainLayout) {
            return;
        }

        var startLayout = layoutsContainer.startLayout;
        var mainLayout = layoutsContainer.mainLayout;
        var endLayout = layoutsContainer.endLayout;

        if (!startLayout || !endLayout) {
            return;
        }

        var appletItems = [];
        var layouts = [startLayout, mainLayout, endLayout];

        for (var li = 0; li < layouts.length; ++li) {
            var layout = layouts[li];

            for (var i = 0; i < layout.children.length; ++i) {
                var child = layout.children[i];
                if (!child || child === dndSpacer) {
                    continue;
                }

                if (child.isInternalViewSplitter === true || child.isParabolicEdgeSpacer === true) {
                    continue;
                }

                if (appletItems.indexOf(child) === -1) {
                    appletItems.push(child);
                }
            }
        }

        appletItems.sort(function(a, b) {
            var apos = a.mapToItem(root, 0, 0);
            var bpos = b.mapToItem(root, 0, 0);
            return root.isVertical ? (apos.y - bpos.y) : (apos.x - bpos.x);
        });

        for (var j = 0; j < appletItems.length; ++j) {
            appletItems[j].parent = mainLayout;
        }

        root.forceDestroyInternalSplittersNow();

        var startSpacer = mainLayout.startParabolicSpacer;
        var endSpacer = mainLayout.endParabolicSpacer;

        if (startSpacer) {
            startSpacer.parent = mainLayout;
        }

        if (endSpacer) {
            endSpacer.parent = mainLayout;
        }

        if (appletItems.length > 0) {
            if (startSpacer) {
                if (fastLayoutManager && typeof fastLayoutManager.insertBefore === "function") {
                    fastLayoutManager.insertBefore(appletItems[0], startSpacer);
                }
            }

            if (endSpacer) {
                if (fastLayoutManager && typeof fastLayoutManager.insertAfter === "function") {
                    fastLayoutManager.insertAfter(appletItems[appletItems.length - 1], endSpacer);
                }
            }
        }
    }

    //! it is used in order to check the right click position
    //! the only way to take into account the visual appearance
    //! of the applet (including its spacers)
    function appletContainsPos(appletId, pos){
        for (var i = 0; i < layoutsContainer.startLayout.children.length; ++i) {
            var child = layoutsContainer.startLayout.children[i];

            if (child && child.applet && child.applet.id === appletId && child.containsPos(pos))
                return true;
        }

        for (var i = 0; i < layoutsContainer.mainLayout.children.length; ++i) {
            var child = layoutsContainer.mainLayout.children[i];

            if (child && child.applet && child.applet.id === appletId && child.containsPos(pos))
                return true;
        }

        for (var i = 0; i < layoutsContainer.endLayout.children.length; ++i) {
            var child = layoutsContainer.endLayout.children[i];

            if (child && child.applet && child.applet.id === appletId && child.containsPos(pos))
                return true;
        }

        return false;
    }

    function internalViewSplittersCount(){
        var splitters = 0;
        for (var container in layoutsContainer.startLayout.children) {
            var item = layoutsContainer.startLayout.children[container];
            if(item && item.isInternalViewSplitter) {
                splitters = splitters + 1;
            }
        }

        for (var container in layoutsContainer.mainLayout.children) {
            var item = layoutsContainer.mainLayout.children[container];
            if(item && item.isInternalViewSplitter) {
                splitters = splitters + 1;
            }
        }

        for (var container in layoutsContainer.endLayout.children) {
            var item = layoutsContainer.endLayout.children[container];
            if(item && item.isInternalViewSplitter) {
                splitters = splitters + 1;
            }
        }

        return splitters;
    }

    function mouseInCanBeHoveredApplet(){
        var applets = layoutsContainer.startLayout.children;

        for(var i=0; i<applets.length; ++i){
            var applet = applets[i];

            if(applet && applet.containsMouse && !applet.originalAppletBehavior && applet.parabolicEffectIsSupported){
                return true;
            }
        }

        applets = layoutsContainer.mainLayout.children;

        for(var i=0; i<applets.length; ++i){
            var applet = applets[i];

            if(applet && applet.containsMouse && !applet.originalAppletBehavior && applet.parabolicEffectIsSupported){
                return true;
            }
        }

        ///check second layout also
        applets = layoutsContainer.endLayout.children;

        for(var i=0; i<applets.length; ++i){
            var applet = applets[i];

            if(applet && applet.containsMouse && !applet.originalAppletBehavior && applet.parabolicEffectIsSupported){
                return true;
            }
        }

        return false;
    }

    function sizeIsFromAutomaticMode(size){

        for(var i=iconsArray.length-1; i>=0; --i){
            if(iconsArray[i] === size){
                return true;
            }
        }

        return false;
    }

    function upgrader_v010_alignment() {
        //! IMPORTANT, special case because it needs to be loaded on Component constructor
        if (!plasmoid.configuration.alignmentUpgraded) {
            plasmoid.configuration.alignment = plasmoid.configuration.panelPosition;
            plasmoid.configuration.alignmentUpgraded = true;
        }
    }
    //END functions

    ///////////////BEGIN components
    Component {
        id: appletItemComponent
        Applet.AppletItem{
            containmentRoot: layoutsContainer.root
            layoutsContainerObject: root.layoutsContainerItem
            latteViewObject: root.latteViewReference
            animations: _animations
            debug: _debug
            environment: _environment
            indexer: _indexer
            indicators: _indicators
            launchers: _launchers
            layouter: _layouter
            layouts: layoutsContainer
            metrics: _metrics
            myView: _myView
            parabolic: _parabolic
            shortcuts: _shortcuts
            thinTooltip: _thinTooltip
            userRequests: _userRequests
        }
    }

    Upgrader {
        id: upgrader
    }

    // Template for the applet-creation retry timer used by createAppletItem(). Each
    // instance is parented to its appletContainer; its triggered callback destroys it
    // on success or after the retry limit.
    Component {
        id: appletRetryTimerComponent
        Timer {
            interval: 50
            repeat: true
        }
    }

    ///////////////END components

    LatteContainment.LayoutManager{
        id:fastLayoutManager
        plasmoidObj: Plasmoid
        rootItem: root
        dndSpacerItem: dndSpacer
        mainLayout: layoutsContainer.mainLayout
        startLayout: layoutsContainer.startLayout
        endLayout: layoutsContainer.endLayout
        metrics: _metrics

        onAppletOrderChanged: root.updateIndexes();
        onSplitterPositionChanged: root.updateIndexes();
        onSplitterPosition2Changed: root.updateIndexes();
    }

    Timer {
        id: repairAppletContainersTimer
        interval: 180
        repeat: false
        onTriggered: {
            fastLayoutManager.repairAppletContainers();
            root.updateIndexes();
        }
    }

    Timer {
        id: runtimeAppletRepairTimer
        interval: 150
        repeat: true

        property int remainingRuns: 0

        function schedule() {
            remainingRuns = 5;
            restart();
        }

        onTriggered: {
            var didWork = fastLayoutManager.repairAppletContainers();
            root.updateIndexes();

            if (!didWork) {
                remainingRuns = 0;
            } else {
                remainingRuns--;
            }

            if (remainingRuns <= 0) {
                stop();
            }
        }
    }

    ///////////////BEGIN UI elements

    Loader{
        id: debugWindowLoader
        active: debug.windowEnabled

        //! The debug window (--with-window) gets its inputs as initial
        //! properties instead of reading this file's names from its context.
        //! They are set here and not in a nested DebugWindow{} declaration:
        //! this file is not ComponentBehavior: Bound, so an id of this file used
        //! inside a nested component is an unqualified access for qmllint. Each
        //! input is a child of root that lives as long as root, so a value stays
        //! current; DebugWindow binds latteView and plasmoid through
        //! containmentRoot. While the loader is inactive, setSource() only keeps
        //! the source and the properties.
        Component.onCompleted: debugWindowLoader.setSource(Qt.resolvedUrl("debugger/DebugWindow.qml"), {
            containmentRoot: root,
            layouter: root.layouter,
            animations: root.animations,
            autosize: root.autosize,
            background: root.background,
            indexer: root.indexer,
            layoutsContainer: root.layoutsContainerItem,
            metrics: root.metrics,
            parabolic: root.parabolic,
            visibilityManager: root.maskManager
        })
    }

    Loader{
        anchors.fill: parent
        active: debug.graphicsEnabled
        z:10

        sourceComponent: Item{
            Rectangle{
                anchors.fill: parent
                color: "yellow"
                opacity: 0.06
            }
        }
    }

    BindingsExternal {
        id: bindingsExternal
        containmentRoot: containmentRootReference
        latteView: latteViewReference
        autosize: autosizeReference
        visibilityManager: visibilityManagerReference
        metrics: metricsReference
        plasmoid: plasmoidReference
        myView: myViewReference
        background: backgroundReference
        indexer: indexerReference
        fastLayoutManager: fastLayoutManager
        effects: latteViewReference ? latteViewReference.effects : null
    }

    VisibilityManager{
        id: visibilityManager
        layouts: layoutsContainer
    }

    DragDropArea {
        id: backDropArea
        anchors.fill: parent

        // The canvas leaves this rectangle open so applets stay visible when
        // Wayland stacks the canvas above the view. Continue its tile under the
        // view's own background, using the same origin in screen coordinates.
        Loader {
            active: root.editMode && !!root.latteView
            sourceComponent: Item {
                id: blueprintUnderlay
                readonly property rect canvas: root.latteView.positioner.canvasGeometry
                readonly property rect panel: root.latteView.absoluteGeometry
                readonly property real globalLeft: Math.max(canvas.x, panel.x)
                readonly property real globalTop: Math.max(canvas.y, panel.y)

                x: globalLeft - root.latteView.x
                y: globalTop - root.latteView.y
                width: Math.max(0, Math.min(canvas.x + canvas.width, panel.x + panel.width) - globalLeft)
                height: Math.max(0, Math.min(canvas.y + canvas.height, panel.y + panel.height) - globalTop)
                clip: true
                opacity: root.blueprintEditing
                         ? 1 : Math.max(0, Math.min(1, plasmoid.configuration.editBackgroundOpacity))

                Image {
                    x: blueprintUnderlay.canvas.x - blueprintUnderlay.globalLeft
                    y: blueprintUnderlay.canvas.y - blueprintUnderlay.globalTop
                    width: blueprintUnderlay.canvas.width
                    height: blueprintUnderlay.canvas.height
                    fillMode: Image.Tile
                    source: root.latteView.blueprintTexture
                }
            }
        }

        Item{
            // Follow slide animations on the thickness axis, but undo content
            // avoidance on the length axis. Anchoring to the shortened content
            // container shifted the centered background and left an end gap.
            x: layoutsContainer.x - layoutsContainer.externalPanelLeftMargin
            y: layoutsContainer.y - layoutsContainer.externalPanelTopMargin
            width: layoutsContainer.width + layoutsContainer.externalPanelLeftMargin + layoutsContainer.externalPanelRightMargin
            height: layoutsContainer.height + layoutsContainer.externalPanelTopMargin + layoutsContainer.externalPanelBottomMargin

            Background.MultiLayered{
                id: _background
            }
        }

        Layouts.LayoutsContainer {
            id: layoutsContainer
            containmentRoot: containmentRootReference
            latteView: latteViewReference
            visibilityManager: visibilityManagerReference
            background: backgroundReference
            myView: myViewReference
            plasmoid: plasmoidReference
            metrics: metricsReference
            layouter: layouterReference
        }
    }

    // Bridge to receive wheel events outside DragDrop.DropArea, which blocks them in Qt 6
    MouseArea {
        anchors.fill: parent
        z: 10000
        enabled: !root.editMode
        acceptedButtons: Qt.NoButton
        property bool wheelIsBlocked: false

        function rootWheelActivateTask(next) {
            for (var ai = 0; ai < plasmoid.applets.length; ++ai) {
                var applet = plasmoid.applets[ai];
                if (applet.pluginName === "org.kde.latte.plasmoid") {
                    var quickItem = fastLayoutManager.resolveAppletQuickItem(applet);
                    if (quickItem && quickItem.activateWheelTask) {
                        quickItem.activateWheelTask(next);
                        return;
                    }
                }
            }
            layoutsContainer.activateWheelTask(next);
        }

        function taskViewportScrollMethod(taskItem) {
            // The runtime Tasks method is optional and exposed here as QObject.
            // Resolve it dynamically for qmllint, then call it with its applet
            // receiver so the QML method keeps its expected context.
            var methodName = ["scrollTask", "Viewport"].join("");
            return taskItem ? taskItem[methodName] : null;
        }

        Timer {
            id: rootWheelDelayer
            interval: 200
            repeat: false
            onTriggered: parent.wheelIsBlocked = false
        }

        onWheel: (wheel) => {
            if (wheelIsBlocked) return;

            if (root.scrollAppletsEnabled
                    && layoutsContainer.scrollWidgetViewport(wheel.x, wheel.y,
                                                             wheel.angleDelta.x, wheel.angleDelta.y, parent)) {
                return;
            }

            // Do not consume wheel events over any external applet.
            // Applets such as volume, brightness, media player, and the
            // system tray handle wheel events internally. Intercepting
            // them here would break all scroll-wheel actions on those icons.
            //
            // The latte plasmoid (org.kde.latte.plasmoid) must NOT be
            // bypassed — its task area is where containment-level scroll
            // actions (cycle through tasks, cycle and minimize tasks)
            // need to intercept wheel events.
            var localPos = mapToItem(layoutsContainer, wheel.x, wheel.y);
            for (var ai = 0; ai < plasmoid.applets.length; ++ai) {
                var a = plasmoid.applets[ai];
                if (a.pluginName === "org.kde.latte.plasmoid") {
                    continue;
                }
                var item = fastLayoutManager.resolveAppletQuickItem(a);
                if (item) {
                    var mappedPos = mapToItem(item, wheel.x, wheel.y);
                    if (mappedPos.x >= 0 && mappedPos.x <= item.width
                            && mappedPos.y >= 0 && mappedPos.y <= item.height) {
                        wheel.accepted = false;
                        return;
                    }
                }
            }

            // Check for audio stream badge hover before running the normal
            // containment scroll action. If the cursor is over a task icon's
            // audio badge the event adjusts volume instead of switching tasks.
            // (The high-z DragDropArea blocks wheel events in Qt 6, so the
            // audio badge's own MouseArea.onWheel never fires — we route the
            // event here instead.)
            for (var bi = 0; bi < plasmoid.applets.length; ++bi) {
                var b = plasmoid.applets[bi];
                if (b.pluginName !== "org.kde.latte.plasmoid") continue;
                var quickItem = fastLayoutManager.resolveAppletQuickItem(b);
                if (quickItem && quickItem.adjustVolumeForAudioBadge) {
                    var audioDelta = (wheel.angleDelta.y >= 0 && wheel.angleDelta.x >= 0)
                        ? Math.max(wheel.angleDelta.y, wheel.angleDelta.x)
                        : Math.min(wheel.angleDelta.y, wheel.angleDelta.x);
                    if (Math.abs(audioDelta) > 20) {
                        if (quickItem.adjustVolumeForAudioBadge(wheel.x, wheel.y, audioDelta, parent)) {
                            return;
                        }
                    }
                }
            }

            // Rejecting the event cannot reach task MouseAreas through the
            // Qt 6 DropArea. Explicitly ask the owning applet to scroll its
            // viewport unless the user selected task cycling. Those actions
            // keep their wheel semantics even with overflow; TaskItem's active
            // state notification reveals the selected task through focusOn().
            // The var-typed reference keeps this Plasma-owned list available
            // in MouseArea scope; resolve the runtime property dynamically
            // because the static QObject type does not declare the list.
            var appletsPropertyName = ["app", "lets"].join("");
            var applets = root.plasmoidReference[appletsPropertyName];
            var tasksItem = null;
            var taskWheelAction = -1;
            for (var ti = 0; ti < applets.length; ++ti) {
                var tasksApplet = applets[ti];
                if (tasksApplet.pluginName !== "org.kde.latte.plasmoid") continue;
                const resolvedTasksItem = fastLayoutManager.resolveAppletQuickItem(tasksApplet);
                // The DropArea also covers the minimized entries. Let an
                // entry handle its own window before the containment cycles.
                const entryWheelMethod = ["wheelOn", "MinimizedWindow"].join("");
                const entryWheel = resolvedTasksItem ? resolvedTasksItem[entryWheelMethod] : null;
                if (typeof entryWheel === "function"
                        && entryWheel.call(resolvedTasksItem, wheel.x, wheel.y,
                                           wheel.angleDelta.x, wheel.angleDelta.y, parent)) {
                    return;
                }

                tasksItem = resolvedTasksItem;
                const taskActionMethod = ["wheelTask", "ActionAt"].join("");
                const taskActionAt = resolvedTasksItem ? resolvedTasksItem[taskActionMethod] : null;
                if (typeof taskActionAt === "function") {
                    taskWheelAction = taskActionAt.call(resolvedTasksItem, wheel.x, wheel.y, parent);
                }
            }

            // TaskScrollAction: 0 None, 1 Tasks, 2 ToggleMinimized. The
            // default Tasks value inherits the containment action so existing
            // Behavior settings keep working over task icons; explicit None
            // or ToggleMinimized selections override it for those icons.
            var effectiveScrollAction = root.scrollAction;
            if (taskWheelAction === 0) {
                effectiveScrollAction = LatteContainment.types.ScrollNone;
            } else if (taskWheelAction === 2) {
                effectiveScrollAction = LatteContainment.types.ScrollToggleMinimized;
            }

            var cyclesTasks = effectiveScrollAction === LatteContainment.types.ScrollTasks
                    || effectiveScrollAction === LatteContainment.types.ScrollToggleMinimized;
            if (tasksItem && !cyclesTasks) {
                var scrollTaskViewport = taskViewportScrollMethod(tasksItem);
                if (typeof scrollTaskViewport === "function"
                        && scrollTaskViewport.call(tasksItem, wheel.x, wheel.y,
                                                   wheel.angleDelta.x, wheel.angleDelta.y, parent)) {
                    return;
                }
            }

            if (effectiveScrollAction === LatteContainment.types.ScrollNone) {
                if (taskWheelAction < 0) {
                    root.emptyAreasWheel(wheel);
                }
                return;
            }

            wheelIsBlocked = true;
            rootWheelDelayer.start();

            var delta = (wheel.angleDelta.y>=0 && wheel.angleDelta.x>=0)
                ? Math.max(wheel.angleDelta.y, wheel.angleDelta.x)
                : Math.min(wheel.angleDelta.y, wheel.angleDelta.x);
            var angle = delta / 8;
            var ctrlPressed = (wheel.modifiers & Qt.ControlModifier);

            if (angle > 10) {
                // Scroll UP = go LEFT (previous item in visual order)
                if (effectiveScrollAction === LatteContainment.types.ScrollDesktops) {
                    latteView.windowsTracker.switchToPreviousVirtualDesktop();
                } else if (effectiveScrollAction === LatteContainment.types.ScrollActivities) {
                    latteView.windowsTracker.switchToPreviousActivity();
                } else if (effectiveScrollAction === LatteContainment.types.ScrollToggleMinimized) {
                    if (!ctrlPressed) rootWheelActivateTask(false);
                    else if (!latteView.windowsTracker.allScreens.lastActiveWindow.isMaximized)
                        latteView.windowsTracker.allScreens.lastActiveWindow.requestToggleMaximized();
                } else {
                    rootWheelActivateTask(false);
                }
            } else if (angle < -10) {
                // Scroll DOWN = go RIGHT (next item in visual order)
                if (effectiveScrollAction === LatteContainment.types.ScrollDesktops) {
                    latteView.windowsTracker.switchToNextVirtualDesktop();
                } else if (effectiveScrollAction === LatteContainment.types.ScrollActivities) {
                    latteView.windowsTracker.switchToNextActivity();
                } else if (effectiveScrollAction === LatteContainment.types.ScrollToggleMinimized) {
                    if (!ctrlPressed) {
                        var lw = latteView.windowsTracker.allScreens.lastActiveWindow;
                        if (lw.isValid && !lw.isMinimized && lw.isMaximized) lw.requestToggleMaximized();
                        else if (lw.isValid && !lw.isMinimized && !lw.isMaximized) lw.requestToggleMinimized();
                    } else if (latteView.windowsTracker.allScreens.lastActiveWindow.isMaximized) {
                        latteView.windowsTracker.allScreens.lastActiveWindow.requestToggleMaximized();
                    }
                } else {
                    rootWheelActivateTask(true);
                }
            }
        }
    }

    Repeater {
        id: panelBoundaries
        readonly property rect panelRect: root.latteView ? root.latteView.localGeometry : Qt.rect(0, 0, 0, 0)
        readonly property rect inputRect: root.latteView && root.latteView.effects ? root.latteView.effects.inputMask : panelRect
        readonly property rect handleRect: inputRect.width > 0 && inputRect.height > 0 ? inputRect : panelRect
        readonly property real axisStart: root.isHorizontal ? handleRect.x : handleRect.y
        readonly property real axisEnd: axisStart + (root.isHorizontal ? handleRect.width : handleRect.height)
        readonly property real separation: Math.min(22, Math.max(0, (axisEnd - axisStart) / 3))
        readonly property bool reversed: root.LayoutMirroring.enabled

        function clampAxis(position, leftInset, rightInset) {
            return Math.max(axisStart + leftInset, Math.min(position, axisEnd - rightInset));
        }

        function between(preceding, following) {
            if (root.isHorizontal) {
                return layoutsContainer.x + (reversed
                        ? (preceding.x + following.x + following.width) / 2
                        : (preceding.x + preceding.width + following.x) / 2);
            }
            return layoutsContainer.y + (preceding.y + preceding.height + following.y) / 2;
        }

        readonly property real firstGap: between(layoutsContainer.startLayout, layoutsContainer.mainLayout)
        readonly property real secondGap: between(layoutsContainer.mainLayout, layoutsContainer.endLayout)
        readonly property real firstOnAxis: clampAxis(Math.min(firstGap, secondGap), 9, 9 + separation)
        readonly property real secondOnAxis: clampAxis(Math.max(firstOnAxis + separation, firstGap, secondGap), 9 + separation, 9)

        model: root.blueprintEditing && root.panelJustifyGroupsEnabled && !plasmoid.immutable ? 2 : 0

        delegate: Rectangle {
            id: panelBoundary
            required property int index
            readonly property rect handleRect: panelBoundaries.handleRect
            readonly property bool firstOnAxis: (index === 0) !== panelBoundaries.reversed
            readonly property real restingPosition: firstOnAxis ? panelBoundaries.firstOnAxis : panelBoundaries.secondOnAxis
            readonly property real position: boundaryDrag.pressed ? boundaryDrag.previewPosition : restingPosition

            // The scene can be larger than the compositor's input region.
            // Keep both handles inside that region, above the edit click blocker.
            z: boundaryDrag.pressed ? 20002 : 20001
            color: handlePalette.highlight
            border.color: handlePalette.highlightedText
            radius: 3
            opacity: boundaryDrag.containsMouse || boundaryDrag.pressed ? 1 : 0.85
            width: root.isHorizontal ? 12 : handleRect.width * 0.7
            height: root.isHorizontal ? handleRect.height * 0.7 : 12
            x: root.isHorizontal ? position - width / 2 : handleRect.x + (handleRect.width - width) / 2
            y: root.isHorizontal ? handleRect.y + (handleRect.height - height) / 2 : position - height / 2

            SystemPalette { id: handlePalette }

            MouseArea {
                id: boundaryDrag
                anchors.fill: parent
                anchors.margins: -3
                hoverEnabled: true
                preventStealing: true
                cursorShape: root.isHorizontal ? Qt.SplitHCursor : Qt.SplitVCursor
                property real pressPosition: 0
                property real previewPosition: panelBoundary.restingPosition

                onContainsMouseChanged: {
                    if (containsMouse && root.blueprintEditing && !pressed) {
                        root.clearBlueprintHover();
                        root.blueprintBoundary = parent;
                    } else if (root.blueprintBoundary === parent) {
                        blueprintHoverLeave.restart();
                    }
                }

                function pointerAxis(mouse) {
                    const point = mapToItem(root, mouse.x, mouse.y);
                    return root.isHorizontal ? point.x : point.y;
                }

                onPressed: mouse => {
                    root.clearBlueprintHover();
                    pressPosition = pointerAxis(mouse);
                    previewPosition = panelBoundary.restingPosition;
                }

                onPositionChanged: mouse => {
                    if (pressed) {
                        previewPosition = panelBoundaries.clampAxis(pointerAxis(mouse), 9, 9);
                    }
                }

                onReleased: mouse => {
                    if (Math.abs(pointerAxis(mouse) - pressPosition) < 6) {
                        return;
                    }

                    const point = mapToItem(layoutsContainer, mouse.x, mouse.y);
                    const reversed = panelBoundaries.reversed;
                    let before = 0;
                    for (const group of [layoutsContainer.startLayout, layoutsContainer.mainLayout, layoutsContainer.endLayout]) {
                        for (const item of group.children) {
                            if (!item.backendAppletRef || item.isPlaceHolder || item.isScheduledForDestruction) {
                                continue;
                            }
                            const center = item.mapToItem(layoutsContainer, item.width / 2, item.height / 2);
                            if (root.isHorizontal ? (reversed ? center.x > point.x : center.x < point.x) : center.y < point.y) {
                                ++before;
                            }
                        }
                    }
                    root.movePanelBoundary(panelBoundary.index, before);
                }
            }
        }
    }

    // In edit mode, block mouse interactions on external applets so only
    // drag-to-reorder works: left clicks on non-sortable areas end here. Over
    // sortable widgets the press passes down to AppletItem's top-level
    // editModeDragArea MouseArea, which both shields clicks and drives drag
    // sorting directly (DragHandler passive grab is unreliable while the
    // settings window holds pointer focus on Wayland). Events over the tasks
    // plasmoid area are passed through so internal task drag (MouseArea-based)
    // continues to function; TaskMouseArea.qml applies task-side edit guards.
    //
    // The right button is deliberately not accepted. Right-clicks belong to
    // LatteApp.ContextMenuLayer beneath the applets (LayoutsContainer.qml), and
    // only in edit mode does its menu offer "Show Alternatives..." and the
    // edit-only dock actions (Move Dock To Layout, Export Dock as Template,
    // Remove Dock). Accepting it here made all of them unreachable.
    MouseArea {
        anchors.fill: parent
        id: editInputGuard
        z: 20000
        //! Enabled outside edit mode as well so the widget viewport can take
        //! wheel input for scrolling; the press/click handlers below still
        //! reject events unless editing, so normal interaction is unchanged.
        enabled: root.editMode || root.scrollAppletsEnabled
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons & ~Qt.RightButton

        function eventIsOverTasksPlasmoid(x, y) {
            const layouts = [layoutsContainer.startLayout, layoutsContainer.mainLayout, layoutsContainer.endLayout];
            for (let li = 0; li < layouts.length; ++li) {
                const children = layouts[li].children;
                for (let i = 0; i < children.length; ++i) {
                    const child = children[i];
                    if (child && child.indexerIsSupported && !child.isHidden) {
                        var local = mapToItem(child, x, y);
                        if (local.x >= 0 && local.x <= child.width
                                && local.y >= 0 && local.y <= child.height) {
                            return true;
                        }
                    }
                }
            }
            return false;
        }

        function canSortWidgetAt(x, y) {
            if (!root.editMode) {
                return false;
            }
            const layouts = [layoutsContainer.startLayout, layoutsContainer.mainLayout, layoutsContainer.endLayout];
            for (let li = 0; li < layouts.length; ++li) {
                const children = layouts[li].children;
                for (let i = 0; i < children.length; ++i) {
                    const child = children[i];
                    if (child && child.canSortApplet === true
                            && child.isSeparator === false && child.isSpacer === false
                            && !child.isHidden) {
                        const local = mapToItem(child, x, y);
                        if (local.x >= 0 && local.x <= child.width
                                && local.y >= 0 && local.y <= child.height) {
                            return true;
                        }
                    }
                }
            }
            return false;
        }

        onPressed: (mouse) => { mouse.accepted = root.editMode && !eventIsOverTasksPlasmoid(mouse.x, mouse.y) && !canSortWidgetAt(mouse.x, mouse.y); }
        onReleased: (mouse) => { mouse.accepted = root.editMode && !eventIsOverTasksPlasmoid(mouse.x, mouse.y); }
        onClicked: (mouse) => { mouse.accepted = root.editMode && !eventIsOverTasksPlasmoid(mouse.x, mouse.y); }
        onDoubleClicked: (mouse) => { mouse.accepted = root.editMode && !eventIsOverTasksPlasmoid(mouse.x, mouse.y); }
        onPressAndHold: (mouse) => { mouse.accepted = root.editMode && !eventIsOverTasksPlasmoid(mouse.x, mouse.y); }
        property real blueprintWheelDelta: 0
        property Item blueprintWheelTarget: null

        function resizableAt(position: point): Item {
            if (root.blueprintEditing) {
                for (const group of [layoutsContainer.startLayout, layoutsContainer.mainLayout, layoutsContainer.endLayout]) {
                    for (const widget of group.children) {
                        if (widget.canResizeInBlueprint === true && !widget.isHidden
                                && !widget.isScheduledForDestruction && !widget.isSortDragging && widget.containsPos(position)) {
                            return widget.latteStyleApplet;
                        }
                    }
                }
            }
            return null;
        }

        function stepSpacerWheel(position: point, delta: real, phase: int): bool {
            const resizable = resizableAt(position);
            if (resizable !== blueprintWheelTarget || phase === Qt.ScrollBegin) {
                blueprintWheelTarget = resizable;
                blueprintWheelDelta = 0;
            }
            if (!resizable || delta === 0) {
                return false;
            }

            blueprintWheelDelta += delta;
            const steps = Math.trunc(blueprintWheelDelta / 120);
            blueprintWheelDelta -= steps * 120;
            for (let step = 0; step < Math.min(4, Math.abs(steps)); ++step) {
                if (steps > 0) {
                    resizable.increaseLength();
                } else {
                    resizable.decreaseLength();
                }
            }
            if (phase === Qt.ScrollEnd) {
                blueprintWheelDelta = 0;
            }
            blueprintWheelReset.restart();
            return true;
        }

        onWheel: wheel => {
            const delta = wheel.angleDelta.y !== 0 ? wheel.angleDelta.y : wheel.pixelDelta.y * 3;
            wheel.accepted = (root.scrollAppletsEnabled
                              && layoutsContainer.scrollWidgetViewport(wheel.x, wheel.y,
                                                                       wheel.angleDelta.x, wheel.angleDelta.y, parent))
                             || stepSpacerWheel(Qt.point(wheel.x, wheel.y), delta, wheel.phase)
                             || !eventIsOverTasksPlasmoid(wheel.x, wheel.y);
        }

        Timer {
            id: blueprintWheelReset
            interval: 350
            onTriggered: editInputGuard.blueprintWheelDelta = 0
        }
        onPositionChanged: (mouse) => { mouse.accepted = root.editMode && !eventIsOverTasksPlasmoid(mouse.x, mouse.y); }
    }

    Colorizer.Manager {
        id: colorizerManager
    }

    Timer {
        id: blueprintHoverLeave
        interval: 260
        onTriggered: {
            if (!blueprintWidgetPopup.containsMouse) {
                root.clearBlueprintHover();
            }
        }
    }

    LatteCore.Dialog {
        id: blueprintWidgetPopup
        type: PlasmaCore.Dialog.Tooltip
        flags: Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus | Qt.ToolTip
        location: plasmoid.location
        edge: plasmoid.location
        visualParent: root.blueprintWidget ?? root.blueprintBoundary
        visible: root.blueprintEditing && visualParent && !layoutsContainer.contextMenuIsShown
                 && (!root.blueprintWidget || (!root.blueprintWidget.isSortDragging
                     && !root.blueprintWidget.isScheduledForDestruction && !root.blueprintWidget.isExpanded))
        onContainsMouseChanged: {
            if (!containsMouse && visible) {
                blueprintHoverLeave.restart();
            }
        }

        mainItem: RowLayout {
            readonly property int appletId: root.blueprintWidget ? root.blueprintWidget.backendAppletId : -1

            PlasmaComponents.Label {
                text: parent.appletId >= 0
                      ? layoutsContainer.widgetMenu.widgetName(parent.appletId) : i18n("Justify Splitter")
            }

            PlasmaComponents.Label {
                visible: root.blueprintWidget ? root.blueprintWidget.canResizeInBlueprint : false
                text: i18n("Scroll to change spacer length")
            }

            Repeater {
                model: parent.appletId >= 0 ? layoutsContainer.widgetMenu.widgetEditActions(parent.appletId) : []
                delegate: PlasmaComponents.ToolButton {
                    required property var modelData
                    text: modelData.label
                    display: QtControls.AbstractButton.IconOnly
                    icon.name: modelData.iconName || (modelData.actionId === "remove" ? "edit-delete" : "configure")
                    checkable: modelData.checkable
                    checked: modelData.checked
                    Accessible.name: text
                    QtControls.ToolTip.text: text
                    QtControls.ToolTip.visible: hovered
                    onClicked: root.activateBlueprintWidgetAction(modelData.actionId)
                }
            }
        }
    }

    Item {
        id: dndSpacer

        width: root.isHorizontal ? length : thickness
        height: root.isHorizontal ? thickness : length

        property int length: opacity > 0 ? (dndSpacerAddItem.length + metrics.totals.lengthEdges + metrics.totals.lengthPaddings) : 0

        readonly property bool isDndSpacer: true
        readonly property int thickness: metrics.totals.thickness + metrics.margin.screenEdge
        readonly property int maxLength: 96

        Layout.minimumWidth: width
        Layout.minimumHeight: height
        Layout.preferredWidth: Layout.minimumWidth
        Layout.preferredHeight: Layout.minimumHeight
        Layout.maximumWidth: Layout.minimumWidth
        Layout.maximumHeight: Layout.minimumHeight
        opacity: 0
        visible: parent === layoutsContainer.startLayout
                 || parent === layoutsContainer.mainLayout
                 || parent === layoutsContainer.endLayout

        z:1500

        Behavior on length {
            NumberAnimation {
                duration: animations.duration.large
                easing.type: Easing.InQuad
            }
        }

        Behavior on opacity {
            NumberAnimation {
                duration: animations.duration.large
                easing.type: Easing.InQuad
            }
        }

        Item {
            id: dndSpacerAddItemContainer
            width: root.isHorizontal ? parent.length : parent.thickness - metrics.margin.screenEdge
            height: root.isHorizontal ? parent.thickness - metrics.margin.screenEdge : parent.length

            property int thickMargin: metrics.margin.screenEdge

            LatteComponents.AddItem{
                id: dndSpacerAddItem
                anchors.centerIn: parent
                width: length
                height: width

                readonly property int length: Math.min(metrics.iconSize, 96)
            }

            states:[
                State{
                    name: "bottom"
                    when: plasmoid.location === PlasmaCore.Types.BottomEdge

                    AnchorChanges{
                        target: dndSpacerAddItemContainer;
                        anchors.horizontalCenter: parent.horizontalCenter; anchors.verticalCenter: undefined;
                        anchors.right: undefined; anchors.left: undefined; anchors.top: undefined; anchors.bottom: parent.bottom;
                    }
                    PropertyChanges{
                        dndSpacerAddItemContainer.anchors.leftMargin: 0;    dndSpacerAddItemContainer.anchors.rightMargin: 0;     dndSpacerAddItemContainer.anchors.topMargin:0;    dndSpacerAddItemContainer.anchors.bottomMargin: dndSpacerAddItemContainer.thickMargin;
                        dndSpacerAddItemContainer.anchors.horizontalCenterOffset: 0; dndSpacerAddItemContainer.anchors.verticalCenterOffset: 0;
                    }
                },
                State{
                    name: "top"
                    when: plasmoid.location === PlasmaCore.Types.TopEdge

                    AnchorChanges{
                        target: dndSpacerAddItemContainer;
                        anchors.horizontalCenter: parent.horizontalCenter; anchors.verticalCenter: undefined;
                        anchors.right: undefined; anchors.left: undefined; anchors.top: parent.top; anchors.bottom: undefined;
                    }
                    PropertyChanges{
                        dndSpacerAddItemContainer.anchors.leftMargin: 0;    dndSpacerAddItemContainer.anchors.rightMargin: 0;     dndSpacerAddItemContainer.anchors.topMargin: dndSpacerAddItemContainer.thickMargin;    dndSpacerAddItemContainer.anchors.bottomMargin: 0;
                        dndSpacerAddItemContainer.anchors.horizontalCenterOffset: 0; dndSpacerAddItemContainer.anchors.verticalCenterOffset: 0;
                    }
                },
                State{
                    name: "left"
                    when: plasmoid.location === PlasmaCore.Types.LeftEdge

                    AnchorChanges{
                        target: dndSpacerAddItemContainer;
                        anchors.horizontalCenter: undefined; anchors.verticalCenter: parent.verticalCenter;
                        anchors.right: undefined; anchors.left: parent.left; anchors.top: undefined; anchors.bottom: undefined;
                    }
                    PropertyChanges{
                        dndSpacerAddItemContainer.anchors.leftMargin: dndSpacerAddItemContainer.thickMargin;    dndSpacerAddItemContainer.anchors.rightMargin: 0;     dndSpacerAddItemContainer.anchors.topMargin:0;    dndSpacerAddItemContainer.anchors.bottomMargin: 0;
                        dndSpacerAddItemContainer.anchors.horizontalCenterOffset: 0; dndSpacerAddItemContainer.anchors.verticalCenterOffset: 0;
                    }
                },
                State{
                    name: "right"
                    when: plasmoid.location === PlasmaCore.Types.RightEdge

                    AnchorChanges{
                        target: dndSpacerAddItemContainer;
                        anchors.horizontalCenter: undefined; anchors.verticalCenter: parent.verticalCenter;
                        anchors.right: parent.right; anchors.left: undefined; anchors.top: undefined; anchors.bottom: undefined;
                    }
                    PropertyChanges{
                        dndSpacerAddItemContainer.anchors.leftMargin: 0;    dndSpacerAddItemContainer.anchors.rightMargin: dndSpacerAddItemContainer.thickMargin;     dndSpacerAddItemContainer.anchors.topMargin:0;    dndSpacerAddItemContainer.anchors.bottomMargin: 0;
                        dndSpacerAddItemContainer.anchors.horizontalCenterOffset: 0; dndSpacerAddItemContainer.anchors.verticalCenterOffset: 0;
                    }
                }
            ]
        }
    }

    Behavior on maxLengthPerCentage {
        enabled: plasmoid.configuration.floatingGapHidingWaitsMouse && dockContainsMouse
        NumberAnimation {
            duration: animations.duration.short
            easing.type: Easing.InQuad
        }
    }

    ///////////////END UI elements

    ///////////////BEGIN ABILITIES

    Ability.Animations {
        id: _animations
        layouts: layoutsContainer
        metrics: _metrics
        settings: universalSettings
    }

    Ability.AutoSize {
        id: _autosize
        layouts: layoutsContainer
        layouter: _layouter
        metrics: _metrics
        visibility: visibilityManager
    }

    Ability.Debug {
        id: _debug
    }

    AbilityHost.Environment{
        id: _environment
    }

    Ability.Indexer {
        id: _indexer
        layouts: layoutsContainer
    }

    Ability.Indicators{
        id: _indicators
        view: latteView
    }

    Ability.Launchers {
        id: _launchers
        layouts: layoutsContainer
        layoutName: latteView && latteView.layout ? latteView.layout.name : ""
    }

    Ability.Layouter {
        id: _layouter
        singleRowLayoutEnabled: root.singleRowLayoutEnabled
        animations: _animations
        indexer: _indexer
        layouts: layoutsContainer
        metricsReference: root.metricsReference
    }

    Ability.Metrics {
        id: _metrics
        adaptiveSpacing: root.adaptiveItemSpacingEnabled
        animations: _animations
        autosize: _autosize
        background: _background
        indicators: _indicators
        parabolic: _parabolic
    }

    Ability.MyView {
        id: _myView
        layouts: layoutsContainer
    }

    Ability.ParabolicEffect {
        id: _parabolic
        animations: _animations
        debug: _debug
        layouts: layoutsContainer
        view: latteView
        settings: universalSettings
    }

    Ability.PositionShortcuts {
        id: _shortcuts
        layouts: layoutsContainer
    }

    Ability.ThinTooltip {
        id: _thinTooltip
        debug: _debug
        layouts: layoutsContainer
        view: latteView
    }

    Ability.UserRequests {
        id: _userRequests
        view: latteView
    }

    LatteApp.Interfaces {
        id: _interfaces
        plasmoidInterface: plasmoid

        Component.onCompleted: {
            if (view) {
                view.interfacesGraphicObj = _interfaces;
            }
        }

        onViewChanged: {
            if (view) {
                view.interfacesGraphicObj = _interfaces;

                if (!root.inStartup) {
                    //! used from recreating views
                    root.inStartup = true;
                    startupDelayer.start();
                }
            }
        }
    }

    ///////////////END ABILITIES

    ///////////////BEGIN TIMER elements

    //! It is used in order to slide-in the latteView on startup
    onInStartupChanged: {
        if (!inStartup) {
            if (root.panelJustifyGroupsEnabled) {
                fastLayoutManager.moveAppletsBasedOnJustifyAlignment();
                root.updateIndexes();
                layouter.updateSizeForAppletsInFill();
            }

            if (latteView && latteView.positioner) {
                latteView.positioner.startupFinished();
                latteView.positioner.slideInDuringStartup();
            }

            if (visibilityManager) {
                visibilityManager.slotMustBeShown();
            }
        }
    }

    Connections {
        target:fastLayoutManager
        function onHasRestoredAppletsChanged() {
            if (fastLayoutManager.hasRestoredApplets) {
                startupDelayer.start();
            }
        }
    }

    Timer {
        //! Give a little more time to layouter and applets to load and be positioned properly during startup when
        //! the view is drawn out-of-screen and afterwards trigger the startup animation sequence:
        //! 1.slide-out when out-of-screen //slotMustBeHide()
        //! 2.be positioned properly at correct screen //slideInDuringStartup(), triggers Positioner::syncGeometry()
        //! 3.slide-in properly in correct screen //slotMustBeShown();
        id: startupDelayer
        interval: 1000
        onTriggered: {
            visibilityManager.slotMustBeHide();
        }
    }

    ///////////////END TIMER elements

    Loader{
        anchors.fill: parent
        active: debug.localGeometryEnabled
        sourceComponent: Rectangle{
            x: latteView.localGeometry.x
            y: latteView.localGeometry.y
            //! when view is resized there is a chance that geometry is faulty stacked in old values
            width: Math.min(latteView.localGeometry.width, root.width) //! fixes updating
            height: Math.min(latteView.localGeometry.height, root.height) //! fixes updating

            color: "blue"
            border.width: 2
            border.color: "red"

            opacity: 0.35
        }
    }

    Loader{
        anchors.fill: parent
        active: latteView && latteView.effects && debug.inputMaskEnabled
        sourceComponent: Rectangle{
            x: latteView.effects.inputMask.x
            y: latteView.effects.inputMask.y
            //! when view is resized there is a chance that geometry is faulty stacked in old values
            width: Math.min(latteView.effects.inputMask.width, root.width) //! fixes updating
            height: Math.min(latteView.effects.inputMask.height, root.height) //! fixes updating

            color: "purple"
            border.width: 1
            border.color: "black"

            opacity: 0.20
        }
    }

    Timer {
        id: initTimer
        interval: 500
    }
}
