/*
    SPDX-FileCopyrightText: 2021 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

import org.kde.kirigami as Kirigami

import org.kde.latte.core as LatteCore
import org.kde.latte.private.containment as LatteContainment

Item {
    id: bindingsExternal

    required property var containmentRoot
    readonly property var root: containmentRoot
    required property var latteView
    required property var autosize
    required property var visibilityManager
    required property var metrics
    required property var plasmoid
    required property var myView
    required property var background
    required property var indexer
    required property var fastLayoutManager
    required property var effects

    property bool updateIsEnabled: autosize.inCalculatedIconSize
                                   && !visibilityManager.inSlidingIn
                                   && !visibilityManager.inSlidingOut
                                   && !visibilityManager.inRelocationHiding

    // RestoreNone keeps the last published geometry during transient states.
    // Restoring the initial thickness while sliding makes adjacent docks jump.
    Binding{
        target: latteView
        property:"maxThickness"
        // Suppress geometry updates while the Wayland surface is closing.
        when: latteView && !visibilityManager.inRelocationHiding && !visibilityManager.inClientSideScreenEdgeSliding
        value: metrics.maxThicknessForView
        restoreMode: Binding.RestoreNone
    }

    Binding{
        target: latteView
        property:"normalThickness"
        when: latteView && updateIsEnabled
        value: metrics.mask.screenEdge + metrics.mask.thickness.maxNormalForItemsWithoutScreenEdge
        restoreMode: Binding.RestoreNone
    }

    Binding{
        target: latteView
        property:"maxNormalThickness"
        when: latteView && updateIsEnabled
        value: metrics.mask.thickness.maxNormal
        restoreMode: Binding.RestoreNone
    }

    Binding {
        target: latteView
        property: "headThicknessGap"
        when: latteView && updateIsEnabled && !visibilityManager.inClientSideScreenEdgeSliding
        restoreMode: Binding.RestoreNone
        value: {
            if (LatteCore.WindowSystem.isPlatformWayland) {
                return 0;
            }

            return metrics.maxThicknessForView - metrics.mask.thickness.maxNormalForItems;
        }
    }

    Binding{
        target: latteView
        property: "fontPixelSize"
        when: true
        value: Kirigami.Theme.defaultFont.pixelSize
    }

    Binding{
        target: latteView
        property: "maxLength"
        when: latteView
        value: root.maxLengthPerCentage/100
    }

    Binding{
        target: latteView
        property: "offset"
        when: latteView
        value: plasmoid.configuration.offset/100
    }

    Binding{
        target: latteView
        property: "screenEdgeMargin"
        when: latteView
        value: metrics.effectiveScreenEdgeMargin
    }

    Binding{
        target: latteView
        property: "screenEdgeMarginEnabled"
        when: latteView
        value: (root.screenEdgeMarginEnabled || root.automaticFloatingGapEnabled) && !root.hideThickScreenGap
    }

    Binding{
        target: latteView
        property: "alignment"
        when: latteView
        value: myView.alignment
    }

    Binding{
        target: latteView
        property: "isTouchingTopViewAndIsBusy"
        when: root.viewIsAvailable
        value: {
            // Screen geometry can be cleared before the view and its visibility
            // manager are destroyed. During that teardown gap, neither touching
            // state has coordinates to compare and reading .y causes QML warnings.
            if (!root.viewIsAvailable || !latteView || !latteView.visibility || !latteView.screenGeometry) {
                return false;
            }

            var isTouchingTopScreenEdge = (latteView.y === latteView.screenGeometry.y);
            var isStickedOnTopBorder = (plasmoid.configuration.alignment === LatteCore.types.Justify && plasmoid.configuration.maxLength===100)
                    || (plasmoid.configuration.alignment === LatteCore.types.Top && plasmoid.configuration.offset===0);

            return root.isVertical && !latteView.visibility.isHidden && !isTouchingTopScreenEdge && isStickedOnTopBorder && background.isShown;
        }
    }

    Binding{
        target: latteView
        property: "isTouchingBottomViewAndIsBusy"
        when: root.viewIsAvailable && latteView
        value: {
            if (!root.viewIsAvailable || !latteView || !latteView.visibility || !latteView.screenGeometry) {
                return false;
            }

            var latteBottom = latteView.y + latteView.height;
            var screenBottom = latteView.screenGeometry.y + latteView.screenGeometry.height;
            var isTouchingBottomScreenEdge = (latteBottom === screenBottom);

            var isStickedOnBottomBorder = (plasmoid.configuration.alignment === LatteCore.types.Justify && plasmoid.configuration.maxLength===100)
                    || (plasmoid.configuration.alignment === LatteCore.types.Bottom && plasmoid.configuration.offset===0);

            return root.isVertical && !latteView.visibility.isHidden && !isTouchingBottomScreenEdge && isStickedOnBottomBorder && background.isShown;
        }
    }

    Binding{
        target: latteView
        property: "colorizer"
        when: latteView
        value: colorizerManager
    }

    Binding{
        target: latteView
        property: "metrics"
        when: latteView
        value: metrics
    }

    //! View::Effects bindings
    Binding{
        target: latteView && latteView.effects ? latteView.effects : null
        property: "backgroundAllCorners"
        when: latteView && latteView.effects
        value: plasmoid.configuration.backgroundAllCorners
               && (!root.screenEdgeMarginEnabled /*no-floating*/
                   || (root.screenEdgeMarginEnabled /*floating with justify alignment and 100% maxlength*/
                       && plasmoid.configuration.maxLength===100
                       && myView.alignment===LatteCore.types.Justify
                       && !root.hideLengthScreenGaps))
    }

    Binding{
        target: latteView && latteView.effects ? latteView.effects : null
        property: "backgroundRadius"
        when: latteView && latteView.effects
        value: bindingsExternal.plasmoid.configuration.glassMaterial >= 0 ? bindingsExternal.background.glassCornerRadius : background.customRadius
    }

    Binding{
        target: latteView && latteView.effects ? latteView.effects : null
        property: "backgroundRadiusEnabled"
        when: latteView && latteView.effects
        value: background.customRadiusIsEnabled
               || bindingsExternal.plasmoid.configuration.glassMaterial >= 0
    }

    Binding{
        target: bindingsExternal.latteView && bindingsExternal.effects ? bindingsExternal.effects : null
        property: "backgroundBlurInset"
        when: bindingsExternal.latteView && bindingsExternal.effects
        value: bindingsExternal.background.modernFloatingBackground
               || bindingsExternal.plasmoid.configuration.glassMaterial >= 0 ? 1 : 0
    }

    Binding{
        target: bindingsExternal.background
        property: "glassEdgeEnabled"
        when: bindingsExternal.background
        value: bindingsExternal.plasmoid.configuration.smoothGlassEdge
               || bindingsExternal.plasmoid.configuration.glassMaterial >= 0
    }

    Binding{
        target: bindingsExternal.background
        property: "glassMaterial"
        when: bindingsExternal.background
        value: bindingsExternal.plasmoid.configuration.glassMaterial
    }

    Binding{
        target: bindingsExternal.background
        property: "glassShadowsActive"
        when: bindingsExternal.background
        value: bindingsExternal.root.panelShadowsActive
               && bindingsExternal.root.userShowPanelBackground
               && !bindingsExternal.root.forceTransparentPanel
    }

    Binding{
        target: bindingsExternal.effects ? bindingsExternal.effects : null
        property: "glassMaterial"
        when: bindingsExternal.effects
        value: bindingsExternal.plasmoid.configuration.glassMaterial
    }

    Binding{
        target: bindingsExternal.effects ? bindingsExternal.effects : null
        property: "liquidGlassRequested"
        when: bindingsExternal.effects
        value: bindingsExternal.plasmoid.configuration.glassMaterial >= 0
               && bindingsExternal.root.userShowPanelBackground
               && !bindingsExternal.root.forceSolidPanel
               && !bindingsExternal.root.forceTransparentPanel
               && LatteCore.WindowSystem.compositingActive
    }

    Binding{
        target: bindingsExternal.background
        property: "liquidGlassActive"
        when: bindingsExternal.background
        value: bindingsExternal.effects ? (bindingsExternal.effects.liquidGlassActive
                                         && bindingsExternal.plasmoid.configuration.glassMaterial === 0) : false
    }

    Binding{
        target: bindingsExternal.background
        property: "liquidGlassIsDark"
        when: bindingsExternal.background
        value: bindingsExternal.effects ? bindingsExternal.effects.liquidGlassIsDark : false
    }

    Binding{
        target: bindingsExternal.background
        property: "liquidGlassTintColor"
        when: bindingsExternal.background
        value: bindingsExternal.effects ? bindingsExternal.effects.liquidGlassTintColor : "#24262c"
    }

    Binding{
        target: latteView && latteView.effects ? latteView.effects : null
        property: "backgroundOpacity"
        when: latteView && latteView.effects
        value: plasmoid.configuration.panelTransparency===-1 /*Default option*/ ? -1 : (bindingsExternal.plasmoid.configuration.glassMaterial >= 0 ? bindingsExternal.plasmoid.configuration.panelTransparency / 100 : background.currentOpacity)
    }

    Binding{
        target: latteView && latteView.effects ? latteView.effects : null
        property: "effectiveBackgroundOpacity"
        when: latteView && latteView.effects
        value: plasmoid.configuration.panelTransparency === -1 ? 1.0 : background.currentOpacity
    }

    Binding{
        target: latteView && latteView.effects ? latteView.effects : null
        property: "drawEffects"
        when: latteView && latteView.effects && !root.inStartup
        value: LatteCore.WindowSystem.compositingActive
               && ((((root.blurEnabled && root.useThemePanel) || (root.blurEnabled && root.forceSolidPanel))
                    || (bindingsExternal.plasmoid.configuration.glassMaterial >= 0
                        && bindingsExternal.root.userShowPanelBackground
                        && !bindingsExternal.root.forceTransparentPanel))
                   && (!root.inStartup || visibilityManager.inRelocationHiding))
    }

    Binding{
        target: latteView && latteView.effects ? latteView.effects : null
        property: "drawShadows"
        when: latteView && latteView.effects
        value: root.drawShadowsExternal && (!root.inStartup || visibilityManager.inRelocationHiding) && !(latteView && latteView.visibility.isHidden)
    }

    Binding{
        target: latteView && latteView.effects ? latteView.effects : null
        property:"editShadow"
        when: latteView && latteView.effects
        value: root.editShadow
    }

    Binding{
        target: latteView && latteView.effects ? latteView.effects : null
        property:"innerShadow"
        when: latteView && latteView.effects
        value: background.shadows.headThickness
    }

    Binding{
        target: latteView && latteView.effects ? latteView.effects : null
        property: "panelBackgroundSvg"
        when: latteView && latteView.effects
        value: background.panelBackgroundSvg
    }

    Binding{
        target: latteView && latteView.effects ? latteView.effects : null
        property:"appletsLayoutGeometry"
        when: latteView && latteView.effects && visibilityManager.inNormalState
        restoreMode: Binding.RestoreNone
        value: {
            if (!latteView || !latteView.localGeometry) {
                return Qt.rect(-1, -1, 0, 0);
            }

            if (!LatteCore.WindowSystem.compositingActive
                    || (!parabolic.isEnabled && root.userShowPanelBackground && plasmoid.configuration.panelSize===100)) {
                var localGeom = latteView.localGeometry;
                var paddingtail = background.tailRoundness + background.tailRoundnessMargin;
                var paddinghead = background.headRoundness + background.headRoundnessMargin;

                if (root.isHorizontal) {
                    return Qt.rect(localGeom.x + paddingtail,
                                   localGeom.y,
                                   Math.max(0, localGeom.width - paddingtail - paddinghead),
                                   localGeom.height);
                } else {
                    return Qt.rect(localGeom.x,
                                   localGeom.y + paddingtail,
                                   localGeom.width,
                                   Math.max(0, localGeom.height - paddingtail - paddinghead));
                }
            }

            return Qt.rect(-1, -1, 0, 0);
        }
    }

    //! View::Positioner bindings
    Binding{
        target: latteView && latteView.positioner ? latteView.positioner : null
        property: "isStickedOnTopEdge"
        when: latteView && latteView.positioner
        value: plasmoid.configuration.isStickedOnTopEdge
    }

    Binding{
        target: latteView && latteView.positioner ? latteView.positioner : null
        property: "isStickedOnBottomEdge"
        when: latteView && latteView.positioner
        value: plasmoid.configuration.isStickedOnBottomEdge
    }

    //! View::VisibilityManager
    Binding{
        target: latteView && latteView.visibility ? latteView.visibility : null
        property: "isShownFully"
        when: latteView && latteView.visibility
        value: myView.isShownFully
    }

    Binding{
        target: latteView && latteView.visibility ? latteView.visibility : null
        property: "strutsThickness"
        when: latteView && latteView.visibility
        value: {
            var isCapableToHideScreenGap = root.screenEdgeMarginEnabled && plasmoid.configuration.hideFloatingGapForMaximized
            var mirrorGapFactor = root.mirrorScreenGap ? 2 : 1;

            //! Hide Thickness Screen Gap scenario provides two different struts thicknesses.
            //! [1] The first struts thickness is when there is no maximized window and is such case
            //!     the view is behaving as in normal AlwaysVisible visibility mode. This is very useful
            //!     when users tile windows. [bug #432122]
            //! [2] The second struts thickness is when there is a maximized window present and in such case
            //!     the view is hiding all of its screen edges. It is used mostly when the view is wanted
            //!     to act as a window titlebar.
            var thicknessForIsCapableToHideScreenGap = (root.hideThickScreenGap ? 0 : mirrorGapFactor * metrics.mask.screenEdge);

            var edgeThickness = isCapableToHideScreenGap ? thicknessForIsCapableToHideScreenGap : metrics.mask.screenEdge * mirrorGapFactor;

            // The configured window gap belongs to the reserved work area, not
            // the dock surface or its input region. VisibilityManager publishes
            // these struts only in Always Visible mode; auto-hide must reserve nothing.
            edgeThickness += Math.max(0, Math.min(128, plasmoid.configuration.windowGap));

            //! Reserve the full visible panel thickness + screen edge gap
            //! so windows cannot slide under any part of the dock background.
            //! Both styles use the same formula: screen edge gap + full panel
            //! thickness (head margin + icon + tail margin).
            return edgeThickness + metrics.iconSize + metrics.margin.tailThickness + metrics.margin.headThickness;
        }
    }

    Binding {
        target: latteView && latteView.visibility ? latteView.visibility : null
        property: "isFloatingGapWindowEnabled"
        when: latteView && latteView.visibility
        value: {
            // Binding evaluates value even when target is null or when is false.
            if (!bindingsExternal.latteView || !bindingsExternal.latteView.visibility) {
                return false;
            }

            return root.hasFloatingGapInputEventsDisabled
                   && (latteView.visibility.mode === LatteCore.types.AutoHide
                       || latteView.visibility.mode === LatteCore.types.DodgeActive
                       || latteView.visibility.mode === LatteCore.types.DodgeAllWindows
                       || latteView.visibility.mode === LatteCore.types.DodgeMaximized
                       || latteView.visibility.mode === LatteCore.types.SidebarAutoHide);
        }
    }

    //! View::WindowsTracker bindings
    Binding{
        target: latteView && latteView.windowsTracker ? latteView.windowsTracker : null
        property: "enabled"
        //! During startup phase windows tracking is not enabled and does not
        //! influence startup sequence at all. At the same time no windows tracking
        //! takes place during startup and as such startup time is reduced
        when: latteView && latteView.windowsTracker && latteView.visibility && !root.inStartup
        value: (latteView && latteView.visibility
                && !(latteView.visibility.mode === LatteCore.types.AlwaysVisible /* Visibility */
                     || latteView.visibility.mode === LatteCore.types.WindowsGoBelow
                     || latteView.visibility.mode === LatteCore.types.AutoHide))
               || indexer.clientsTrackingWindowsCount  > 0                   /*Applets Need Windows Tracking */
               || root.dragActiveWindowEnabled                               /*Dragging Active Window(Empty Areas)*/
               || root.scrollAction === LatteContainment.types.ScrollToggleMinimized /*Wheel Cycle And Minimize needs lastActiveWindow*/
               || ((root.backgroundOnlyOnMaximized                           /*Dynamic Background */
                    || plasmoid.configuration.solidBackgroundForMaximized
                    || root.disablePanelShadowMaximized
                    || root.windowColors !== LatteContainment.types.NoneWindowColors))
               || (root.screenEdgeMarginsEnabled                             /*Dynamic Screen Edge Margin*/
                   && plasmoid.configuration.hideFloatingGapForMaximized)
    }

    //! View::ExtendedInterface bindings
    Binding{
        target: latteView && latteView.extendedInterface ? latteView.extendedInterface : null
        property: "plasmoid"
        when: latteView && latteView.extendedInterface
        value: plasmoid
    }

    Binding{
        target: latteView && latteView.extendedInterface ? latteView.extendedInterface : null
        property: "layoutManager"
        when: latteView && latteView.extendedInterface
        value: fastLayoutManager
    }
}
