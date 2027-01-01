pragma ComponentBehavior: Bound
/*
    SPDX-FileCopyrightText: 2016 Smith AR <audoban@openmailbox.org>
    SPDX-FileCopyrightText: 2016 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Window

import org.kde.plasma.core as PlasmaCore
import org.kde.ksvg as KSvg
import org.kde.kirigami as Kirigami

import org.kde.latte.core as LatteCore

import "../colorizer" as Colorizer

BackgroundProperties{
    id:barLine

    readonly property alias panelBackgroundSvg: solidBackground
    readonly property bool modernDockStyle: root.roundedBackgroundEnabled
    property bool glassEdgeEnabled: true
    property int themeMarginsRefreshStep: 0
    readonly property bool modernFloatingBackground: barLine.modernDockStyle && barLine.hasAllBorders && barLine.glassEdgeEnabled
    property int glassMaterial: -1
    readonly property bool glassMaterialSelected: barLine.glassMaterial >= 0
    property bool glassShadowsActive: true
    property bool liquidGlassActive: false
    property bool liquidGlassIsDark: false
    property color liquidGlassTintColor: "#24262c"
    readonly property bool frostedGlassActive: barLine.glassMaterialSelected && barLine.glassMaterial === 1
    readonly property color frostedTintColor: barLine.liquidGlassIsDark ? Qt.darker(barLine.liquidGlassTintColor, 1.12) : Qt.lighter(barLine.liquidGlassTintColor, 1.08)
    readonly property real themeBackgroundLuminance: Kirigami.Theme.backgroundColor.r * 0.299 + Kirigami.Theme.backgroundColor.g * 0.587 + Kirigami.Theme.backgroundColor.b * 0.114
    readonly property bool modernGlassIsDark: barLine.themeBackgroundLuminance < 0.5
    readonly property real defaultGlassOpacity: barLine.frostedGlassActive ? (barLine.liquidGlassIsDark ? 0.2 : 0.78) : (barLine.liquidGlassActive ? 0 : (barLine.modernGlassIsDark ? 0.5 : 0.58))
    readonly property int glassCornerRadius: overlayedBackground.roundness
    readonly property int visualAlignment: latteView && latteView.alignment !== LatteCore.types.NoneAlignment ? latteView.alignment : myView.alignment

    //! Layer 0: Multi-Layer container in order to provide a consistent final element that acts
    //! as a single entity/background
    width: root.isHorizontal ? totals.visualLength : 16
    height: root.isVertical ? totals.visualLength : 16

    opacity: root.useThemePanel ? 1 : 0
    currentOpacity: overlayedBackground.backgroundOpacity>0 ? overlayedBackground.backgroundOpacity : solidBackground.opacity

    isShown: (solidBackground.opacity > 0) || (overlayedBackground.backgroundOpacity > 0) || barLine.liquidGlassActive

    hasAllBorders: solidBackground.enabledBorders === KSvg.FrameSvg.AllBorders
    hasLeftBorder: hasAllBorders || ((solidBackground.enabledBorders & KSvg.FrameSvg.LeftBorder) > 0)
    hasRightBorder: hasAllBorders || ((solidBackground.enabledBorders & KSvg.FrameSvg.RightBorder) > 0)
    hasTopBorder: hasAllBorders || ((solidBackground.enabledBorders & KSvg.FrameSvg.TopBorder) > 0)
    hasBottomBorder: hasAllBorders || ((solidBackground.enabledBorders & KSvg.FrameSvg.BottomBorder) > 0)

    readonly property int modernThicknessPadding: Math.max(8, Math.round(metrics.iconSize * 0.26))
    readonly property int modernLengthEndPadding: modernThicknessPadding
    readonly property int modernDefaultShadowSize: 24
    readonly property int modernMaxThicknessPadding: Math.max(8, Math.round(metrics.maxIconSize * 0.26))
    readonly property real modernContentLength: root.isHorizontal ? layoutsContainerItem.mainLayout.implicitWidth : layoutsContainerItem.mainLayout.implicitHeight

    shadows.left: hasLeftBorder ? (customShadowIsEnabled ? customShadow : shadowsSvgItem.margins.left) : 0
    shadows.right: hasRightBorder ? (customShadowIsEnabled ? customShadow : shadowsSvgItem.margins.right) : 0
    shadows.top: hasTopBorder ? (customShadowIsEnabled ? customShadow : shadowsSvgItem.margins.top) : 0
    shadows.bottom: hasBottomBorder ? (customShadowIsEnabled ? customShadow : shadowsSvgItem.margins.bottom) : 0

    shadows.fixedLeft: (customDefShadowIsEnabled || customUserShadowIsEnabled) ? customShadow : shadowsSvgItem.fixedMargins.left
    shadows.fixedRight: (customDefShadowIsEnabled || customUserShadowIsEnabled) ? customShadow : shadowsSvgItem.fixedMargins.right
    shadows.fixedTop: (customDefShadowIsEnabled || customUserShadowIsEnabled) ? customShadow : shadowsSvgItem.fixedMargins.top
    shadows.fixedBottom: (customDefShadowIsEnabled || customUserShadowIsEnabled) ? customShadow : shadowsSvgItem.fixedMargins.bottom

    //! it can accept negative values in DockMode
    screenEdgeMargin: {
        // Metrics resolves the configured gap and the automatic fallback on every edge.
        return metrics.effectiveScreenEdgeMargin - shadows.tailThickness;
    }

    paddings.top: {
        if (hasTopBorder) {
            var customAppliedRadius = customRadiusIsEnabled ? customRadius : 0;
            var themePadding = themeExtendedBackground ? themeExtendedBackground.paddingTop : 0;
            var solidBackgroundPadding = solidBackground.margins.top;

            if (root.isVertical) {
                var expected = customRadiusIsEnabled ? customAppliedRadius : Math.max(themePadding, solidBackgroundPadding);
                expected = Math.max(0, expected - metrics.margin.length); //! remove from roundness padding the applied margins
                return expected * indicators.info.backgroundCornerMargin;
            } else {
                return Math.max(themePadding, solidBackgroundPadding);
            }
        }

        return 0;
    }
    paddings.bottom: {
        if (hasBottomBorder) {
            var customAppliedRadius = customRadiusIsEnabled ? customRadius : 0;
            var themePadding = themeExtendedBackground ? themeExtendedBackground.paddingBottom : 0;
            var solidBackgroundPadding = solidBackground.margins.bottom;

            if (root.isVertical) {
                var expected = customRadiusIsEnabled ? customAppliedRadius : Math.max(themePadding, solidBackgroundPadding);
                expected = Math.max(0, expected - metrics.margin.length); //! remove from roundness padding the applied margins
                return expected * indicators.info.backgroundCornerMargin;
            } else {
                return Math.max(themePadding, solidBackgroundPadding);
            }
        }

        return 0;
    }

    paddings.left: {
        if (modernDockStyle && root.isHorizontal) {
            return modernLengthEndPadding;
        }

        if (hasLeftBorder) {
            var customAppliedRadius = customRadiusIsEnabled ? customRadius : 0;
            var themePadding = themeExtendedBackground ? themeExtendedBackground.paddingLeft : 0;
            var solidBackgroundPadding = solidBackground.margins.left;

            if (root.isHorizontal) {
                var expected = customRadiusIsEnabled ? customAppliedRadius : Math.max(themePadding, solidBackgroundPadding);
                expected = Math.max(0, expected - metrics.margin.length); //! remove from roundness padding the applied margins
                return expected * indicators.info.backgroundCornerMargin;
            } else {
                return Math.max(themePadding, solidBackgroundPadding);
            }
        }

        return 0;
    }

    paddings.right: {
        if (modernDockStyle && root.isHorizontal) {
            return modernLengthEndPadding;
        }

        if (hasRightBorder) {
            var customAppliedRadius = customRadiusIsEnabled? customRadius : 0;
            var themePadding = themeExtendedBackground ? themeExtendedBackground.paddingRight : 0;
            var solidBackgroundPadding = solidBackground.margins.right;

            if (root.isHorizontal) {
                var expected = customRadiusIsEnabled ? customAppliedRadius : Math.max(themePadding, solidBackgroundPadding);
                expected = Math.max(0, expected - metrics.margin.length); //! remove from roundness padding the applied margins
                return expected * indicators.info.backgroundCornerMargin;
            } else {
                return Math.max(themePadding, solidBackgroundPadding);
            }
        }

        return 0;
    }

    length: {
        if (modernDockStyle) {
            if (visualAlignment === LatteCore.types.Justify) {
                return root.maxLength;
            }

            return Math.max(totals.paddingsLength, modernContentLength + totals.paddingsLength);
        }

        if (visualAlignment === LatteCore.types.Justify) {
            return root.maxLength;
        }

        return Math.max(root.minLength, layoutsContainerItem.mainLayout.length + totals.paddingsLength);
    }

    thickness: Math.min(metrics.totals.thickness, background.totals.visualThickness)

    offset: {
        if (root.isHorizontal) {
            if (visualAlignment === LatteCore.types.Left) {
                return root.offset - shadows.left;
            } else if (visualAlignment === LatteCore.types.Right) {
                return root.offset - shadows.right;
            }
        }

        if (root.isVertical) {
            if (visualAlignment === LatteCore.types.Top) {
                return root.offset - shadows.top;
            } else if (visualAlignment === LatteCore.types.Bottom) {
                return root.offset - shadows.bottom;
            }
        }

        var parabolicOffseting = visualAlignment === LatteCore.types.Center ? layoutsContainerItem.mainLayout.parabolicOffsetting : 0;
        return root.offset + parabolicOffseting;
    }

    totals.visualThickness: {
        if (modernDockStyle) {
            var thicknessPadding = Math.max(modernThicknessPadding, metrics.margin.tailThickness);
            var wrappedThickness = metrics.iconSize + (2 * thicknessPadding);
            return Math.max(totals.minThickness, wrappedThickness);
        }

        var itemMargins = 2*metrics.margin.tailThickness;
        var maximumItem = metrics.iconSize + itemMargins;

        if (totals.minThickness < maximumItem) {
            maximumItem = maximumItem - totals.minThickness;
        }

        var percentage = LatteCore.WindowSystem.compositingActive ? plasmoid.configuration.panelSize/100 : 1;
        return Math.max(totals.minThickness, totals.minThickness + (percentage*maximumItem));
    }

    totals.visualMaxThickness: {
        if (modernDockStyle) {
            var thicknessPadding = Math.max(modernMaxThicknessPadding, metrics.margin.maxTailThickness);
            var wrappedThickness = metrics.maxIconSize + (2 * thicknessPadding);
            return Math.max(totals.minThickness, wrappedThickness);
        }

        var itemMargins = 2*metrics.margin.maxTailThickness;
        var maximumItem = metrics.maxIconSize + itemMargins;

        if (totals.minThickness < maximumItem) {
            maximumItem = maximumItem - totals.minThickness;
        }

        var percentage = LatteCore.WindowSystem.compositingActive ? plasmoid.configuration.panelSize/100 : 1;
        return Math.max(totals.minThickness, totals.minThickness + (percentage*maximumItem));
    }

    totals.visualLength: Math.max(background.length + totals.shadowsLength, totals.paddingsLength + totals.shadowsLength)

    readonly property int tailRoundness: {
        if ((root.isHorizontal && hasLeftBorder) || (!root.isHorizontal && hasTopBorder)) {
            var customAppliedRadius = customRadiusIsEnabled ? customRadius : 0;
            var themePadding = themeExtendedBackground ? (root.isHorizontal ? themeExtendedBackground.paddingLeft : themeExtendedBackground.paddingTop) : 0;
            var solidBackgroundPadding = root.isHorizontal ? solidBackground.margins.left : solidBackground.margins.top;
            var expected = customRadiusIsEnabled ? customAppliedRadius : Math.max(themePadding, solidBackgroundPadding);
            return Math.max(0, expected - metrics.margin.length);
        }

        return 0;
    }

    readonly property int headRoundness: {
        if ((root.isHorizontal && hasRightBorder) || (!root.isHorizontal && hasBottomBorder)) {
            var customAppliedRadius = customRadiusIsEnabled ? customRadius : 0;
            var themePadding = themeExtendedBackground ? (root.isHorizontal ? themeExtendedBackground.paddingRight : themeExtendedBackground.paddingBottom) : 0;
            var solidBackgroundPadding = root.isHorizontal ? solidBackground.margins.right : solidBackground.margins.bottom;
            var expected = customRadiusIsEnabled ? customAppliedRadius : Math.max(themePadding, solidBackgroundPadding);
            return Math.max(0, expected - metrics.margin.length);
        }

        return 0;
    }

    readonly property int tailRoundnessMargin: {
        //! used from contents geometry in order to remove any roundness sectors, e.g. for popups placement
        if (root.isHorizontal) {
            return paddings.left > metrics.margin.length ? metrics.margin.length : 0
        } else {
            return paddings.top > metrics.margin.length ? metrics.margin.length : 0
        }
    }

    readonly property int headRoundnessMargin: {
        //! used from contents geometry in order to remove any roundness sectors, e.g. for popups placement
        if (root.isHorizontal) {
            return paddings.right > metrics.margin.length ? metrics.margin.length : 0
        } else {
            return paddings.bottom > metrics.margin.length ? metrics.margin.length : 0
        }
    }

    property int animationTime: 6*animations.speedFactor.current*animations.duration.small

    //! Opacity related
    readonly property bool isDefaultOpacityEnabled: plasmoid.configuration.panelTransparency===-1

    //! Metrics related
    readonly property bool isGreaterThanItemThickness: root.useThemePanel && (totals.visualThickness >= (metrics.iconSize + metrics.margin.tailThickness))

    //! CustomShadowedRectangle  properties
    readonly property bool customShadowedRectangleIsEnabled: customRadiusIsEnabled || (customDefShadowIsEnabled || customUserShadowIsEnabled)

    readonly property bool customShadowIsSupported: LatteCore.WindowSystem.compositingActive
                                                    && kirigamiLibraryIsFound

    //!current shadow state but do not change other values of normal mode, for example if a Dock hides its screen edge thickness
    //!shouldn't change the fact that customShadowedRectangle is still used
    readonly property bool customShadowIsEnabled: (customDefShadowIsEnabled || customUserShadowIsEnabled) && panelShadowsActive
    // Classic mode can change the background radius without replacing the theme-provided
    // shadow. Keep the custom default shadow exclusive to Modern mode; otherwise moving
    // only the Radius slider silently changes a Default shadow into a synthesized one.
    readonly property bool customDefShadowIsEnabled: modernDockStyle && customShadowIsSupported && !customUserShadowIsEnabled && customRadiusIsEnabled
    readonly property bool customUserShadowIsEnabled: customShadowIsSupported && plasmoid.configuration.backgroundShadowSize >= 0

    readonly property bool customRadiusIsEnabled: kirigamiLibraryIsFound && (modernDockStyle || plasmoid.configuration.backgroundRadius >= 0 || !plasmoid.configuration.backgroundAllCorners)

    readonly property int customRadius: {
        if (!plasmoid.configuration.backgroundAllCorners) {
            return 0; //! all corners flat when All Corners disabled
        }

        if (modernDockStyle) {
            if (plasmoid.configuration.backgroundRadius >= 0) {
                //! user explicitly set a radius — use percentage-based calculation
                return root.isHorizontal ?
                            (plasmoid.configuration.backgroundRadius/100) * solidBackground.height :
                            (plasmoid.configuration.backgroundRadius/100) * solidBackground.width;
            }
            //! default Modern behavior: auto-compute from panel thickness
            var thickness = root.isHorizontal ? solidBackground.height : solidBackground.width;
            return Math.max(10, Math.round(thickness * 0.34));
        }

        if (customDefShadowIsEnabled && !customRadiusIsEnabled && themeExtendedBackground) {
            return themeExtendedBackground.roundness;
        }

        return root.isHorizontal ?
                    (plasmoid.configuration.backgroundRadius/100) * solidBackground.height :
                    (plasmoid.configuration.backgroundRadius/100) * solidBackground.width
    }
    readonly property int customShadow: {
        if (modernDockStyle && customDefShadowIsEnabled) {
            return barLine.glassEdgeEnabled ? barLine.modernDefaultShadowSize : 6;
        }

        if (customDefShadowIsEnabled && themeExtendedBackground) {
            return themeExtendedBackground.shadowSize;
        }

        return plasmoid.configuration.backgroundShadowSize;
    }

    readonly property color customShadowColor: themeExtendedBackground ? themeExtendedBackground.shadowColor : "black"

    property QtObject themeExtendedBackground: null

    Behavior on opacity{
        NumberAnimation {
            duration: LatteCore.WindowSystem.compositingActive ? barLine.animationTime : 0
        }
    }

    Binding {
        target: barLine
        property: "themeExtendedBackground"
        when: themeExtended
        value: {
            if (!themeExtended) {
                return null;
            }

            switch(plasmoid.location) {
            case PlasmaCore.Types.BottomEdge: return themeExtended.backgroundBottomEdge;
            case PlasmaCore.Types.LeftEdge: return themeExtended.backgroundLeftEdge;
            case PlasmaCore.Types.TopEdge: return themeExtended.backgroundTopEdge;
            case PlasmaCore.Types.RightEdge: return themeExtended.backgroundRightEdge;
            default: return null;
            }
        }
    }

    onXChanged: solidBackground.updateEffectsArea();
    onYChanged: solidBackground.updateEffectsArea();
    onScreenEdgeMarginChanged: solidBackground.updateEffectsArea();

    //! Layer 1: Shadows that are drawn around the background but always inside the View window (these are internal drawn shadows).
    //!          When the container has chosen external shadows (these are shadows that are drawn out of the View window from the compositor)
    //!          in such case the internal drawn shadows are NOT drawn at all.
    KSvg.FrameSvgItem{
        id: shadowsSvgItem
        width: root.isVertical ?  background.thickness + barLine.totals.shadowsThickness : barLine.totals.visualLength
        height: root.isVertical ? barLine.totals.visualLength : background.thickness + barLine.totals.shadowsThickness
        enabledBorders: latteView && latteView.effects ? latteView.effects.enabledBorders : KSvg.FrameSvg.NoBorder
        imagePath: "widgets/panel-background"
        prefix: "shadow"
        opacity: hideShadow || !root.useThemePanel || (root.forceTransparentPanel && !root.forcePanelForBusyBackground) ? 0 : 1
        visible: (opacity == 0) ? false : true

        //! set true by default in order to avoid crash on startup because imagePath is set to ""
        readonly property bool themeHasShadow: themeExtended ? themeExtended.hasShadow : true

        readonly property bool hideShadow: !LatteCore.WindowSystem.compositingActive
                                           || !root.panelShadowsActive
                                           || !themeHasShadow
                                           || barLine.customShadowIsEnabled
                                           || (barLine.glassMaterialSelected && barLine.modernDockStyle)

        Behavior on opacity {
            NumberAnimation { duration: LatteCore.WindowSystem.compositingActive ? barLine.animationTime : 0 }
        }
    }

    //! Layer 2: Provide visual solidness. Plasma themes by design may provide a panel-background svg that is not
    //!          solid. That means that user can not gain full solidness in such cases. This layer is responsible
    //!          to solve the previous mentioned plasma theme limitation.
    Colorizer.CustomBackground {
        id: backgroundLowestRectangle
        anchors.fill: solidBackground
        opacity: normalizedOpacity
        backgroundColor: colorizerManager.backgroundColor
        roundness: overlayedBackground.roundness
        visible: LatteCore.WindowSystem.compositingActive && solidBackground.exceedsThemeOpacityLimits

        readonly property real normalizedOpacity: visible ?  Math.min(1, (appliedOpacity - solidBackground.themeMaxOpacity)/(1-solidBackground.themeMaxOpacity)) : 0
        readonly property real appliedOpacity: visible ? solidBackground.appliedOpacity : 0

        Behavior on opacity{
            NumberAnimation { duration: LatteCore.WindowSystem.compositingActive ? barLine.animationTime : 0 }
        }
    }

    //! Layer 3: Original Plasma Theme "panel-background" svg. It is used for calculations and also to draw
    //!          the original background when to special settings and options exist from the user. It is also
    //!          doing one very important job which is to calculate the Effects Rectangle which is used from
    //!          the compositor to provide blurriness and from Mask calculations to provide the View Local Geometry
    KSvg.FrameSvgItem{
        id: solidBackground
        anchors.leftMargin: barLine.shadows.left
        anchors.rightMargin: barLine.shadows.right
        anchors.topMargin: barLine.shadows.top
        anchors.bottomMargin: barLine.shadows.bottom
        anchors.fill: shadowsSvgItem

        imagePath: "widgets/panel-background"
        opacity: normalizedOpacity

        readonly property bool exceedsThemeOpacityLimits: appliedOpacity > themeMaxOpacity
        readonly property bool forceSolidness: root.forceSolidPanel || !LatteCore.WindowSystem.compositingActive

        //! must be normalized to plasma theme maximum opacity
        readonly property real normalizedOpacity: Math.min(1, appliedOpacity / themeMaxOpacity)

        readonly property real appliedOpacity: barLine.modernDockStyle ? 0
                                                               : (overlayedBackground.backgroundOpacity > 0 && !paintInstantly ? 0 : overlayedBackground.midOpacity)
        readonly property real themeMaxOpacity: barLine.themeExtendedBackground ? barLine.themeExtendedBackground.maxOpacity : 1

        //! When switching from overlaied background to regular one this must be done
        //! instantly otherwise the transition is not smooth
        readonly property bool paintInstantly: (root.hasExpandedApplet && root.plasmaBackgroundForPopups && !barLine.customRadiusIsEnabled)

        property rect efGeometry: Qt.rect(-1,-1,0,0)

        property int paddingsWidth: margins.left+margins.right
        property int paddingsHeight: margins.top + margins.bottom

        onWidthChanged: updateEffectsArea();
        onHeightChanged: updateEffectsArea();
        onImagePathChanged: solidBackground.adjustPrefix();


        Component.onCompleted: {
            root.updateEffectsArea.connect(updateEffectsArea);
            adjustPrefix();
        }

        Component.onDestruction: {
            root.updateEffectsArea.disconnect(updateEffectsArea);
        }

        //! Refresh FrameSvgItem prefix and margins on theme change via a local
        //! enabledBorders pulse instead of toggling saved panelShadows twice.
        Connections {
            target: themeExtended
            function onThemeChanged() {
                barLine.themeMarginsRefreshStep = 1;
                Qt.callLater(function() {
                    barLine.themeMarginsRefreshStep = 0;
                });
                solidBackground.adjustPrefix();
                updateEffectsArea();
            }
        }

        Connections {
            target: latteView ? latteView.visibility : null
            function onIsHiddenChanged() { solidBackground.updateEffectsArea(); }
        }


        Connections{
            target: plasmoid
            function onLocationChanged() { solidBackground.adjustPrefix(); }
        }

        function updateEffectsArea() {
            invUpdateEffectsArea();
            Qt.callLater(invUpdateEffectsArea);
        }

        function invUpdateEffectsArea(){
            if (!latteView)
                return;

            if (!LatteCore.WindowSystem.compositingActive) {
                //! NOCOMPOSITING mode is a special case and Effects Area is also used for
                //! different calculations for View::mask()
                var rootGeometry = mapToItem(root, 0, 0);
                efGeometry.x = rootGeometry.x;
                efGeometry.y = rootGeometry.y;
                efGeometry.width = width;
                efGeometry.height = height;
            } else {
                if (latteView.visibility.isHidden) {
                    //! valid hide mask
                    efGeometry.x = -1;
                    efGeometry.y = -1;
                    efGeometry.width = 1;
                    efGeometry.height = 1;
                } else {
                    var rootGeometry = mapToItem(root, 0, 0);
                    efGeometry.x = rootGeometry.x;
                    efGeometry.y = rootGeometry.y;

                    efGeometry.width = width;
                    efGeometry.height = height;
                }
            }

            latteView.effects.rect = efGeometry;
        }

        enabledBorders: {
            const borders = latteView && latteView.effects ? latteView.effects.enabledBorders : KSvg.FrameSvg.NoBorder;
            return barLine.themeMarginsRefreshStep === 1 ? (borders ^ KSvg.FrameSvg.TopBorder) : borders;
        }

        Behavior on opacity{
            NumberAnimation {
                duration: (!LatteCore.WindowSystem.compositingActive || solidBackground.paintInstantly)
                          ? 0 : barLine.animationTime
            }
        }

        function adjustPrefix() {
            if (!plasmoid) {
                return "";
            }
            var pre;
            switch (plasmoid.location) {
            case PlasmaCore.Types.LeftEdge:
                pre = "west";
                break;
            case PlasmaCore.Types.TopEdge:
                pre = "north";
                break;
            case PlasmaCore.Types.RightEdge:
                pre = "east";
                break;
            case PlasmaCore.Types.BottomEdge:
                pre = "south";
                break;
            default:
                prefix = "";
            }

            prefix = [pre, ""];
        }
    }

    //! Layer 4: Plasma theme design does not provide a way to colorize the background. This layer
    //!          solves this by providing a custom background layer that respects the Colorizer palette
    Colorizer.CustomBackground {
        id: overlayedBackground
        anchors.fill: solidBackground

        readonly property bool busyBackground: root.forcePanelForBusyBackground
                                               && (solidBackground.opacity === 0 || !solidBackground.paintInstantly)
        readonly property bool coloredView: colorizerManager.mustBeShown && colorizerManager.applyTheme !== Kirigami.Theme

        backgroundOpacity: {
            if (busyBackground && !forceSolidness) {
                return root.myView.backgroundStoredOpacity;
            }

            if (barLine.modernDockStyle || barLine.glassMaterialSelected || coloredView || barLine.customShadowedRectangleIsEnabled) {
                return midOpacity;
            }

            return 0;
        }

        backgroundColor: barLine.frostedGlassActive && !overlayedBackground.coloredView ? barLine.frostedTintColor : (!overlayedBackground.coloredView && barLine.liquidGlassActive ? barLine.liquidGlassTintColor : colorizerManager.backgroundColor)
        shadowColor: {
            if (barLine.glassMaterial >= 0) {
                return Qt.rgba(0, 0, 0, 0.26);
            }
            if (!barLine.modernDockStyle || !barLine.glassEdgeEnabled) {
                return barLine.modernDockStyle ? Qt.rgba(0, 0, 0, 0.35) : barLine.customShadowColor;
            }
            if (barLine.modernGlassIsDark) {
                const lighterPanel = Qt.lighter(overlayedBackground.backgroundColor, 2.0);
                return Qt.rgba(lighterPanel.r, lighterPanel.g, lighterPanel.b, 0.3);
            }
            return Qt.rgba(0, 0, 0, 0.16);
        }
        shadowAlphaOffset: (barLine.modernDockStyle && barLine.glassEdgeEnabled) || barLine.glassMaterialSelected ? 0 : 0.336
        shadowSize: {
            if (barLine.glassMaterialSelected) {
                if (!barLine.glassShadowsActive || (overlayedBackground.backgroundOpacity <= 0 && !barLine.liquidGlassActive)) {
                    return 0;
                }
                // Default Classic glass keeps the theme SVG shadow whose center
                // is transparent and whose borders honor enabledBorders. A blur
                // rectangle over transparent glass shows its shadow as a dark bar.
                if (!barLine.modernDockStyle && !barLine.customUserShadowIsEnabled) {
                    return 0;
                }
                return barLine.customUserShadowIsEnabled ? barLine.customShadow : barLine.modernDefaultShadowSize;
            }
            if (barLine.modernDockStyle) {
                if (!barLine.customShadowIsEnabled) {
                    return 0; //! shadows toggled off by user
                }
                if (barLine.customUserShadowIsEnabled) {
                    return barLine.customShadow; //! user explicitly set a shadow size
                }
                return customShadow; //! Modern default
            }
            return barLine.customShadowIsEnabled ? barLine.customShadow : 0;
        }
        borderWidth: (barLine.modernFloatingBackground || barLine.glassMaterialSelected)
                     ? (barLine.frostedGlassActive ? 1 : (barLine.liquidGlassActive ? 0 : (barLine.modernGlassIsDark ? 0 : 1)))
                     : barLine.modernDockStyle ? (overlayedBackground.shadowSize > 0 ? 1 : 2) : 0
        borderColor: {
            if (barLine.frostedGlassActive) {
                return barLine.liquidGlassIsDark ? Qt.rgba(1, 1, 1, 0.2) : Qt.rgba(0, 0, 0, 0.12);
            }
            if (!barLine.modernDockStyle && !barLine.glassMaterialSelected) {
                return "transparent";
            }
            if (barLine.modernFloatingBackground || barLine.glassMaterialSelected) {
                return barLine.modernGlassIsDark ? "transparent" : Qt.rgba(1, 1, 1, 0.4);
            }
            if (overlayedBackground.shadowSize > 0) {
                return Qt.rgba(colorizerManager.outlineColor.r, colorizerManager.outlineColor.g, colorizerManager.outlineColor.b, 0.55);
            }
            return Qt.rgba(overlayedBackground.backgroundColor.r,
                           overlayedBackground.backgroundColor.g,
                           overlayedBackground.backgroundColor.b,
                           0.85);
        }

        roundness: {
            if (barLine.customRadiusIsEnabled) {
                return barLine.customRadius;
            }

            return barLine.themeExtendedBackground ? barLine.themeExtendedBackground.roundness : 0
        }
        exactGeometry: barLine.glassMaterialSelected

        property real midOpacity: {
            if (forceSolidness) {
                return 1;
            } else if (!root.userShowPanelBackground || root.forcePanelForBusyBackground || root.forceTransparentPanel) {
                return 0;
            } else if (barLine.modernDockStyle || barLine.glassMaterialSelected) {
                if (barLine.liquidGlassActive) {
                    return 0;
                }
                var storedOpacity = barLine.isDefaultOpacityEnabled ? (barLine.glassEdgeEnabled ? barLine.defaultGlassOpacity : 0.62) : root.myView.backgroundStoredOpacity;
                // The user opacity owns transparency; glass only supplies a default.
                return storedOpacity;
            } else {
                return root.myView.backgroundStoredOpacity;
            }
        }

        readonly property bool forceSolidness: root.forceSolidPanel || !LatteCore.WindowSystem.compositingActive

        Behavior on backgroundOpacity{
            NumberAnimation { duration: LatteCore.WindowSystem.compositingActive ? barLine.animationTime : 0 }
        }

        Behavior on backgroundColor{
            ColorAnimation { duration: LatteCore.WindowSystem.compositingActive ? barLine.animationTime : 0 }
        }
    }

    //! Layer 5: Plasma theme design does not provide a way to draw background outline on demand. This layer
    //!          solves this by providing a custom background layer that only draws an outline on top of all
    //!          previous layers
    Loader{
        anchors.fill: solidBackground
        active: root.panelOutline && !(root.hasExpandedApplet && root.plasmaBackgroundForPopups)
        sourceComponent: Colorizer.CustomBackground{
            backgroundColor: "transparent"
            borderColor: colorizerManager.outlineColor
            borderWidth: themeExtended ? themeExtended.outlineWidth : 1
            roundness: overlayedBackground.roundness
        }
    }

    //! CustomBackground debugger
    /*Colorizer.CustomBackground {
        anchors.fill: solidBackground
        backgroundColor: "transparent"
        borderWidth: 1
        borderColor: "red"
        roundness: overlayedBackground.roundness
    }*/


    //BEGIN states
    //user set Panel Positions
    //0-Center, 1-Left, 2-Right, 3-Top, 4-Bottom
    states: [
        ///Left
        State {
            name: "leftCenter"
            when: (plasmoid.location === PlasmaCore.Types.LeftEdge)&&(barLine.visualAlignment === LatteCore.types.Center)

            AnchorChanges {
                target: barLine
                anchors{ top:undefined; bottom:undefined; left:parent.left; right:undefined; horizontalCenter:undefined; verticalCenter:parent.verticalCenter}
            }
            AnchorChanges {
                target: shadowsSvgItem
                anchors{ top:undefined; bottom:undefined; left:parent.left; right:undefined; horizontalCenter:undefined; verticalCenter:parent.verticalCenter}
            }
            PropertyChanges{
                barLine.anchors.leftMargin: barLine.screenEdgeMargin;    barLine.anchors.rightMargin: 0;     barLine.anchors.topMargin: 0;    barLine.anchors.bottomMargin: 0;
                barLine.anchors.horizontalCenterOffset: 0; barLine.anchors.verticalCenterOffset: background.offset;
            }
        },
        State {
            name: "leftJustify"
            when: (plasmoid.location === PlasmaCore.Types.LeftEdge)&&(barLine.visualAlignment === LatteCore.types.Justify)

            AnchorChanges {
                target: barLine
                anchors{ top:undefined; bottom:undefined; left:parent.left; right:undefined; horizontalCenter:undefined; verticalCenter:parent.verticalCenter}
            }
            AnchorChanges {
                target: shadowsSvgItem
                anchors{ top:undefined; bottom:undefined; left:parent.left; right:undefined; horizontalCenter:undefined; verticalCenter:parent.verticalCenter}
            }
            PropertyChanges{
                barLine.anchors.leftMargin: barLine.screenEdgeMargin;    barLine.anchors.rightMargin: 0;     barLine.anchors.topMargin: 0;    barLine.anchors.bottomMargin: 0;
                barLine.anchors.horizontalCenterOffset: 0; barLine.anchors.verticalCenterOffset: 0;
            }
        },
        ///Left
        State {
            name: "leftTop"
            when: (plasmoid.location === PlasmaCore.Types.LeftEdge)&&(barLine.visualAlignment === LatteCore.types.Top)

            AnchorChanges {
                target: barLine
                anchors{ top:parent.top; bottom:undefined; left:parent.left; right:undefined; horizontalCenter:undefined; verticalCenter:undefined}
            }
            AnchorChanges {
                target: shadowsSvgItem
                anchors{ top:parent.top; bottom:undefined; left:parent.left; right:undefined; horizontalCenter:undefined; verticalCenter:undefined}
            }
            PropertyChanges{
                barLine.anchors.leftMargin: barLine.screenEdgeMargin;    barLine.anchors.rightMargin: 0;     barLine.anchors.topMargin: background.offset;    barLine.anchors.bottomMargin: 0;
                barLine.anchors.horizontalCenterOffset: 0; barLine.anchors.verticalCenterOffset: 0;
            }
        },
        ///Left
        State {
            name: "leftBottom"
            when: (plasmoid.location === PlasmaCore.Types.LeftEdge)&&(barLine.visualAlignment === LatteCore.types.Bottom)

            AnchorChanges {
                target: barLine
                anchors{ top:undefined; bottom:parent.bottom; left:parent.left; right:undefined; horizontalCenter:undefined; verticalCenter:undefined}
            }
            AnchorChanges {
                target: shadowsSvgItem
                anchors{ top:undefined; bottom:parent.bottom; left:parent.left; right:undefined; horizontalCenter:undefined; verticalCenter:undefined}
            }
            PropertyChanges{
                barLine.anchors.leftMargin: barLine.screenEdgeMargin;    barLine.anchors.rightMargin: 0;     barLine.anchors.topMargin: 0;    barLine.anchors.bottomMargin: background.offset;
                barLine.anchors.horizontalCenterOffset: 0; barLine.anchors.verticalCenterOffset: 0;
            }
        },
        ///Right
        State {
            name: "rightCenter"
            when: (plasmoid.location === PlasmaCore.Types.RightEdge)&&(barLine.visualAlignment === LatteCore.types.Center)

            AnchorChanges {
                target: barLine
                anchors{ top:undefined; bottom:undefined; left:undefined; right:parent.right; horizontalCenter:undefined; verticalCenter:parent.verticalCenter}
            }
            AnchorChanges {
                target: shadowsSvgItem
                anchors{ top:undefined; bottom:undefined; left:undefined; right:parent.right; horizontalCenter:undefined; verticalCenter:parent.verticalCenter}
            }
            PropertyChanges{
                barLine.anchors.leftMargin: 0;    barLine.anchors.rightMargin: barLine.screenEdgeMargin;     barLine.anchors.topMargin: 0;    barLine.anchors.bottomMargin: 0;
                barLine.anchors.horizontalCenterOffset: 0; barLine.anchors.verticalCenterOffset: background.offset;
            }
        },
        State {
            name: "rightJustify"
            when: (plasmoid.location === PlasmaCore.Types.RightEdge)&&(barLine.visualAlignment === LatteCore.types.Justify)

            AnchorChanges {
                target: barLine
                anchors{ top:undefined; bottom:undefined; left:undefined; right:parent.right; horizontalCenter:undefined; verticalCenter:parent.verticalCenter}
            }
            AnchorChanges {
                target: shadowsSvgItem
                anchors{ top:undefined; bottom:undefined; left:undefined; right:parent.right; horizontalCenter:undefined; verticalCenter:parent.verticalCenter}
            }
            PropertyChanges{
                barLine.anchors.leftMargin: 0;    barLine.anchors.rightMargin: barLine.screenEdgeMargin;     barLine.anchors.topMargin: 0;    barLine.anchors.bottomMargin: 0;
                barLine.anchors.horizontalCenterOffset: 0; barLine.anchors.verticalCenterOffset: 0;
            }
        },
        State {
            name: "rightTop"
            when: (plasmoid.location === PlasmaCore.Types.RightEdge)&&(barLine.visualAlignment === LatteCore.types.Top)

            AnchorChanges {
                target: barLine
                anchors{ top:parent.top; bottom:undefined; left:undefined; right:parent.right; horizontalCenter:undefined; verticalCenter:undefined}
            }
            AnchorChanges {
                target: shadowsSvgItem
                anchors{ top:parent.top; bottom:undefined; left:undefined; right:parent.right; horizontalCenter:undefined; verticalCenter:undefined}
            }
            PropertyChanges{
                barLine.anchors.leftMargin: 0;    barLine.anchors.rightMargin: barLine.screenEdgeMargin;     barLine.anchors.topMargin: background.offset;    barLine.anchors.bottomMargin: 0;
                barLine.anchors.horizontalCenterOffset: 0; barLine.anchors.verticalCenterOffset: 0;
            }
        },
        State {
            name: "rightBottom"
            when: (plasmoid.location === PlasmaCore.Types.RightEdge)&&(barLine.visualAlignment === LatteCore.types.Bottom)

            AnchorChanges {
                target: barLine
                anchors{ top:undefined; bottom:parent.bottom; left:undefined; right:parent.right; horizontalCenter:undefined; verticalCenter:undefined }
            }
            AnchorChanges {
                target: shadowsSvgItem
                anchors{ top:undefined; bottom:parent.bottom; left:undefined; right:parent.right; horizontalCenter:undefined; verticalCenter:undefined}
            }
            PropertyChanges{
                barLine.anchors.leftMargin: 0;    barLine.anchors.rightMargin: barLine.screenEdgeMargin;     barLine.anchors.topMargin: 0;    barLine.anchors.bottomMargin: background.offset;
                barLine.anchors.horizontalCenterOffset: 0; barLine.anchors.verticalCenterOffset: 0;
            }
        },
        ///Bottom
        State {
            name: "bottomCenter"
            when: (plasmoid.location === PlasmaCore.Types.BottomEdge)&&(barLine.visualAlignment === LatteCore.types.Center)

            AnchorChanges {
                target: barLine
                anchors{ top:undefined; bottom:parent.bottom; left:undefined; right:undefined; horizontalCenter:parent.horizontalCenter; verticalCenter:undefined}
            }
            AnchorChanges {
                target: shadowsSvgItem
                anchors{ top:undefined; bottom:parent.bottom; left:undefined; right:undefined; horizontalCenter:parent.horizontalCenter; verticalCenter:undefined}
            }
            PropertyChanges{
                barLine.anchors.leftMargin: 0;    barLine.anchors.rightMargin: 0;     barLine.anchors.topMargin: 0;    barLine.anchors.bottomMargin: barLine.screenEdgeMargin;
                barLine.anchors.horizontalCenterOffset: background.offset; barLine.anchors.verticalCenterOffset: 0;
            }
        },
        State {
            name: "bottomJustify"
            when: (plasmoid.location === PlasmaCore.Types.BottomEdge)&&(barLine.visualAlignment === LatteCore.types.Justify)

            AnchorChanges {
                target: barLine
                anchors{ top:undefined; bottom:parent.bottom; left:undefined; right:undefined; horizontalCenter:parent.horizontalCenter; verticalCenter:undefined}
            }
            AnchorChanges {
                target: shadowsSvgItem
                anchors{ top:undefined; bottom:parent.bottom; left:undefined; right:undefined; horizontalCenter:parent.horizontalCenter; verticalCenter:undefined}
            }
            PropertyChanges{
                barLine.anchors.leftMargin: 0;    barLine.anchors.rightMargin: 0;     barLine.anchors.topMargin: 0;    barLine.anchors.bottomMargin: barLine.screenEdgeMargin;
                barLine.anchors.horizontalCenterOffset: 0; barLine.anchors.verticalCenterOffset: 0;
            }
        },
        State {
            name: "bottomLeft"
            when: (plasmoid.location === PlasmaCore.Types.BottomEdge)
                  &&(((barLine.visualAlignment === LatteCore.types.Left)&&(Qt.application.layoutDirection !== Qt.RightToLeft))
                     || ((barLine.visualAlignment === LatteCore.types.Right)&&(Qt.application.layoutDirection === Qt.RightToLeft)))

            AnchorChanges {
                target: barLine
                anchors{ top:undefined; bottom:parent.bottom; left:parent.left; right:undefined; horizontalCenter:undefined; verticalCenter:undefined}
            }
            AnchorChanges {
                target: shadowsSvgItem
                anchors{ top:undefined; bottom:parent.bottom; left:parent.left; right:undefined; horizontalCenter:undefined; verticalCenter:undefined}
            }
            PropertyChanges{
                barLine.anchors.leftMargin: background.offset;    barLine.anchors.rightMargin: 0;     barLine.anchors.topMargin: 0;    barLine.anchors.bottomMargin: barLine.screenEdgeMargin;
                barLine.anchors.horizontalCenterOffset: 0; barLine.anchors.verticalCenterOffset: 0;
            }

        },
        State {
            name: "bottomRight"
            when: (plasmoid.location === PlasmaCore.Types.BottomEdge)
                  &&(((barLine.visualAlignment === LatteCore.types.Right)&&(Qt.application.layoutDirection !== Qt.RightToLeft))
                     ||((barLine.visualAlignment === LatteCore.types.Left)&&(Qt.application.layoutDirection === Qt.RightToLeft)))

            AnchorChanges {
                target: barLine
                anchors{ top:undefined; bottom:parent.bottom; left:undefined; right:parent.right; horizontalCenter:undefined; verticalCenter:undefined}
            }
            AnchorChanges {
                target: shadowsSvgItem
                anchors{ top:undefined; bottom:parent.bottom; left:undefined; right:parent.right; horizontalCenter:undefined; verticalCenter:undefined}
            }
            PropertyChanges{
                barLine.anchors.leftMargin: 0;    barLine.anchors.rightMargin: background.offset;     barLine.anchors.topMargin: 0;    barLine.anchors.bottomMargin: barLine.screenEdgeMargin;
                barLine.anchors.horizontalCenterOffset: 0; barLine.anchors.verticalCenterOffset: 0;
            }
        },
        ///Top
        State {
            name: "topCenter"
            when: (plasmoid.location === PlasmaCore.Types.TopEdge)&&(barLine.visualAlignment === LatteCore.types.Center)

            AnchorChanges {
                target: barLine
                anchors{ top:parent.top; bottom:undefined; left:undefined; right:undefined; horizontalCenter:parent.horizontalCenter; verticalCenter:undefined}
            }
            AnchorChanges {
                target: shadowsSvgItem
                anchors{ top:parent.top; bottom:undefined; left:undefined; right:undefined; horizontalCenter:parent.horizontalCenter; verticalCenter:undefined}
            }
            PropertyChanges{
                barLine.anchors.leftMargin: 0;    barLine.anchors.rightMargin: 0;     barLine.anchors.topMargin: barLine.screenEdgeMargin;    barLine.anchors.bottomMargin: 0;
                barLine.anchors.horizontalCenterOffset: background.offset; barLine.anchors.verticalCenterOffset: 0;
            }
        },
        State {
            name: "topJustify"
            when: (plasmoid.location === PlasmaCore.Types.TopEdge)&&(barLine.visualAlignment === LatteCore.types.Justify)

            AnchorChanges {
                target: barLine
                anchors{ top:parent.top; bottom:undefined; left:undefined; right:undefined; horizontalCenter:parent.horizontalCenter; verticalCenter:undefined}
            }
            AnchorChanges {
                target: shadowsSvgItem
                anchors{ top:parent.top; bottom:undefined; left:undefined; right:undefined; horizontalCenter:parent.horizontalCenter; verticalCenter:undefined}
            }
            PropertyChanges{
                barLine.anchors.leftMargin: 0;    barLine.anchors.rightMargin: 0;     barLine.anchors.topMargin: barLine.screenEdgeMargin;    barLine.anchors.bottomMargin: 0;
                barLine.anchors.horizontalCenterOffset: 0; barLine.anchors.verticalCenterOffset: 0;
            }
        },
        State {
            name: "topLeft"
            when: (plasmoid.location === PlasmaCore.Types.TopEdge)
                  &&(((barLine.visualAlignment === LatteCore.types.Left)&&(Qt.application.layoutDirection !== Qt.RightToLeft))
                     || ((barLine.visualAlignment === LatteCore.types.Right)&&(Qt.application.layoutDirection === Qt.RightToLeft)))

            AnchorChanges {
                target: barLine
                anchors{ top:parent.top; bottom:undefined; left:parent.left; right:undefined; horizontalCenter:undefined; verticalCenter:undefined}
            }
            AnchorChanges {
                target: shadowsSvgItem
                anchors{ top:parent.top; bottom:undefined; left:parent.left; right:undefined; horizontalCenter:undefined; verticalCenter:undefined}
            }
            PropertyChanges{
                barLine.anchors.leftMargin: background.offset;    barLine.anchors.rightMargin: 0;     barLine.anchors.topMargin: barLine.screenEdgeMargin;    barLine.anchors.bottomMargin: 0;
                barLine.anchors.horizontalCenterOffset: 0; barLine.anchors.verticalCenterOffset: 0;
            }
        },
        State {
            name: "topRight"
            when: (plasmoid.location === PlasmaCore.Types.TopEdge)
                  &&(((barLine.visualAlignment === LatteCore.types.Right)&&(Qt.application.layoutDirection !== Qt.RightToLeft))
                     ||((barLine.visualAlignment === LatteCore.types.Left)&&(Qt.application.layoutDirection === Qt.RightToLeft)))

            AnchorChanges {
                target: barLine
                anchors{ top:parent.top; bottom:undefined; left:undefined; right:parent.right; horizontalCenter:undefined; verticalCenter:undefined}
            }
            AnchorChanges {
                target: shadowsSvgItem
                anchors{ top:parent.top; bottom:undefined; left:undefined; right:parent.right; horizontalCenter:undefined; verticalCenter:undefined}
            }
            PropertyChanges{
                barLine.anchors.leftMargin: 0;    barLine.anchors.rightMargin: background.offset;     barLine.anchors.topMargin: barLine.screenEdgeMargin;    barLine.anchors.bottomMargin: 0;
                barLine.anchors.horizontalCenterOffset: 0; barLine.anchors.verticalCenterOffset: 0;
            }
        }
    ]
    //END states
}
