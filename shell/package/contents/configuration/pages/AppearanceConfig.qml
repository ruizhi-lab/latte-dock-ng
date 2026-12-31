pragma ComponentBehavior: Bound
/*
    SPDX-FileCopyrightText: 2016 Smith AR <audoban@openmailbox.org>
    SPDX-FileCopyrightText: 2016 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Layouts
import QtQuick.Dialogs as QtDialogs
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.kde.plasma.components as PlasmaComponents

import org.kde.latte.core as LatteCore
import org.kde.latte.components as LatteComponents
import org.kde.latte.private.containment as LatteContainment

import "../../controls" as LatteExtraControls

PlasmaComponents.Page {
    id: page
    required property var dialog
    required property var latteView
    required property var viewConfig
    required property var universalSettings
    required property var themeExtended
    readonly property var units: page.dialog.units
    width: content.width + content.Layout.leftMargin * 2
    height: content.height + units.smallSpacing * 2

    // The containment configuration map remains the single authority for the
    // appearance controls; inline controls receive it explicitly rather than
    // relying on the editor's legacy plasmoid context inside their component scope.
    readonly property var dockConfiguration: plasmoid.configuration

    component BackgroundColorButton: LatteExtraControls.ColorButton {
        id: colorButton
        Layout.fillWidth: true
        required property var configuration
        required property string setting
        selectedColor: colorButton.configuration[colorButton.setting]
        onClicked: {
            backgroundColorDialog.setting = colorButton.setting;
            backgroundColorDialog.selectedColor = colorButton.configuration[colorButton.setting];
            page.viewConfig.setSticker(true);
            backgroundColorDialog.open();
        }
    }

    component ScheduleTime: QQC2.SpinBox {
        id: timeField
        required property var configuration
        required property string setting
        from: 0
        to: 1439
        stepSize: 30
        editable: true
        value: timeField.configuration[timeField.setting]
        validator: RegularExpressionValidator { regularExpression: /([01][0-9]|2[0-3]):[0-5][0-9]/ }
        textFromValue: function(value, locale) {
            return String(Math.floor(value / 60)).padStart(2, "0") + ":" + String(value % 60).padStart(2, "0");
        }
        valueFromText: function(text, locale) {
            var parts = text.split(":");
            return Number(parts[0]) * 60 + Number(parts[1]);
        }
        onValueModified: timeField.configuration[timeField.setting] = timeField.value
    }

    QtDialogs.ColorDialog {
        id: backgroundColorDialog
        property string setting: "customBackgroundColor"
        title: i18n("Choose dock background color")
        onAccepted: {
            page.dockConfiguration[backgroundColorDialog.setting] = backgroundColorDialog.selectedColor;
            page.viewConfig.setSticker(false);
        }
        onRejected: page.viewConfig.setSticker(false)
    }

    Timer {
        id: syncGeometry

        running: false
        repeat: false
        interval: 400
        onTriggered: page.viewConfig.syncGeometry()
    }

    Timer {
        id: customStyleTimer

        interval: 180
        repeat: false
        onTriggered: content.syncStylePresetFromValues()
        Component.onCompleted: start()
    }

    Connections {
        target: page.dockConfiguration
        function onValueChanged(key: string, value: var): void {
            if (content.isPresetSettingKey(key)) {
                customStyleTimer.restart();
            }
        }
    }

    ColumnLayout {
        id: content

        width: (page.dialog.appliedWidth - units.smallSpacing * 2) - Layout.leftMargin * 2
        spacing: page.dialog.subGroupSpacing
        anchors.horizontalCenter: parent.horizontalCenter
        Layout.leftMargin: units.smallSpacing * 2

        function styleIndex(styleValue) {
            if (styleValue === "Modern") {
                return 1;
            }

            if (styleValue === "Custom") {
                return 2;
            }

            var numericStyle = Number(styleValue);
            if (numericStyle === 1) {
                return 1;
            }
            if (numericStyle === 2) {
                return 2;
            }
            return 0;
        }

        // dockStyle is a KConfig Enum whose skeleton property is an int index;
        // writing a display name string makes ItemEnum toInt() fall back to 0.
        function dockStyleEnumValue(styleIdx) {
            return styleIdx === 1 ? 1 : (styleIdx === 2 ? 2 : 0);
        }

        property bool applyingPreset: false
        readonly property int classicPanelSize: 6
        readonly property int modernPanelSize: 100
        // Panel type needs full panelSize to keep isGreaterThanItemThickness.
        readonly property int expectedClassicPanelSize: page.dockConfiguration.panelBehaviorEnabled ? modernPanelSize : classicPanelSize

        readonly property var presetOptions: [
            {key: "singleRowLayout", label: i18n("Keep dock items together")},
            {key: "roundedBackground", label: i18n("Use the inset background with an outline")},
            {key: "adaptiveItemSpacing", label: i18n("Use wider minimum item spacing")},
            {key: "automaticFloatingGap", label: i18n("Use an automatic floating gap")},
            {key: "compactIndicators", label: i18n("Use compact task indicators")}
        ]

        function applyDockStylePreset(styleValue) {
            var idx = styleIndex(styleValue);
            applyingPreset = true;
            if (idx !== 2) {
                // Write each option before changing the preset label so old layouts
                // never briefly inherit a different arrangement during the switch.
                for (var option of presetOptions) {
                    page.dockConfiguration[option.key] = idx;
                }
                if (idx === 1) {
                    page.dockConfiguration.panelSize = modernPanelSize;
                } else {
                    // v1.1.15 Classic profile: slim non-floating background flush
                    // to the screen edge, default zoom and theme roundness.
                    page.dockConfiguration.panelSize = expectedClassicPanelSize;
                    page.dockConfiguration.screenEdgeMargin = -1;
                    page.dockConfiguration.proportionIconSize = -1;
                    page.dockConfiguration.zoomLevel = 10;
                    const cfgIcon = Number(page.dockConfiguration.iconSize);
                    if (!isNaN(cfgIcon) && cfgIcon > 160) {
                        page.dockConfiguration.iconSize = 64;
                    }
                }

                if (page.latteView && page.latteView.indicator) {
                    page.latteView.indicator.type = "org.kde.latte.default";
                    const indCfg = page.latteView.indicator.configuration;
                    if (indCfg && indCfg.activeStyle !== undefined) {
                        indCfg.activeStyle = idx === 1 ? 1 : 0;
                    }
                }
            }
            page.dockConfiguration.dockStyle = dockStyleEnumValue(idx);
            applyingPreset = false;
            customStyleTimer.restart();
        }

        function dockStyleIndex(styleValue) {
            return styleIndex(styleValue);
        }

        function effectivePresetOption(key, presetDefault) {
            var value = Number(page.dockConfiguration[key]);
            return value === -1 ? presetDefault : value;
        }

        // Modern ignores panelSize in its thickness formula, so Modern matching
        // only compares the five arrangement switches it actually controls.
        function matchesStylePreset(modern) {
            var presetValue = modern ? 1 : 0;
            for (const option of presetOptions) {
                if (effectivePresetOption(option.key, presetValue) !== presetValue) {
                    return false;
                }
            }
            if (!modern && (Number(page.dockConfiguration.panelSize) !== expectedClassicPanelSize
                            || Number(page.dockConfiguration.screenEdgeMargin) !== -1)) {
                return false;
            }
            return true;
        }

        function isPresetSettingKey(key) {
            if (key === "panelSize" || key === "screenEdgeMargin") {
                return true;
            }
            for (const option of presetOptions) {
                if (option.key === key) {
                    return true;
                }
            }
            return false;
        }

        // Only promote to Custom on mismatch; never overwrite an explicit
        // Custom selection just because values happen to match a preset.
        function syncStylePresetFromValues() {
            if (applyingPreset || !page.dockConfiguration) {
                return;
            }

            if (matchesStylePreset(false) || matchesStylePreset(true)) {
                return;
            }

            if (styleIndex(page.dockConfiguration.dockStyle) !== 2) {
                applyingPreset = true;
                page.dockConfiguration.dockStyle = dockStyleEnumValue(2);
                applyingPreset = false;
            }
        }

        //! BEGIN: Items
        ColumnLayout {
            Layout.fillWidth: true
            Layout.topMargin: units.smallSpacing

            spacing: units.smallSpacing

            LatteComponents.Header {
                text: i18n("Items")
            }

            ColumnLayout {
                Layout.leftMargin: units.smallSpacing * 2
                Layout.rightMargin: units.smallSpacing * 2
                spacing: 0

                PlasmaComponents.Label {
                    id: dockStyleLabel
                    Layout.minimumWidth: page.dialog.optionsWidth
                    Layout.maximumWidth: Layout.minimumWidth
                    text: i18nc("dock visual style selector", "Dock Style")
                    horizontalAlignment: Text.AlignLeft
                }

                QQC2.ComboBox {
                    id: dockStyleCombo
                    Layout.fillWidth: true
                    Layout.minimumWidth: Math.max(page.dialog.optionsWidth, units.gridUnit * 16)
                    Layout.preferredWidth: Layout.minimumWidth
                    Layout.minimumHeight: Math.max(30, Math.round(units.gridUnit * 2.1))
                    model: [
                        {
                            "name": i18nc("classic dock visual style", "Classic"),
                            "value": 0
                        },
                        {
                            "name": i18nc("modern dock visual style", "Modern"),
                            "value": 1
                        },
                        {
                            "name": i18n("Custom"), // qmllint disable unqualified
                            "value": 2
                        }
                    ]
                    textRole: "name"
                    currentIndex: content.dockStyleIndex(plasmoid.configuration.dockStyle)

                    delegate: QQC2.ItemDelegate {
                        id: dockStyleDelegate
                        required property int index
                        required property var modelData
                        width: dockStyleCombo.popup.width
                        height: Math.max(30, Math.round(units.gridUnit * 2.2))
                        text: modelData.name
                        highlighted: dockStyleCombo.highlightedIndex === index

                        contentItem: QQC2.Label {
                            text: dockStyleDelegate.text
                            color: dockStyleDelegate.highlighted
                                   ? dockStyleDelegate.palette.highlightedText
                                   : dockStyleDelegate.palette.text
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                        }
                    }

                    onActivated: {
                        if (currentIndex < 0) {
                            return;
                        }

                        content.applyDockStylePreset(model[currentIndex]["value"]);
                        syncGeometry.restart();
                    }
                }

                LatteComponents.CheckBoxesColumn {
                    Layout.fillWidth: true

                    Repeater {
                        model: content.presetOptions

                        delegate: LatteComponents.CheckBox {
                            id: presetOption
                            required property var modelData
                            Layout.maximumWidth: page.dialog.optionsWidth
                            text: presetOption.modelData.label
                            value: {
                                var option = page.dockConfiguration[presetOption.modelData.key];
                                return option === -1 ? content.styleIndex(page.dockConfiguration.dockStyle) === 1 : option === 1;
                            }
                            onClicked: page.dockConfiguration[presetOption.modelData.key] = presetOption.checked ? 1 : 0
                        }
                    }
                }

                RowLayout {
                    Layout.minimumWidth: page.dialog.optionsWidth
                    Layout.maximumWidth: Layout.minimumWidth
                    spacing: units.smallSpacing
                    enabled: proportionSizeSlider.value === 1

                    PlasmaComponents.Label {
                        text: i18nc("absolute size","Absolute size")
                        horizontalAlignment: Text.AlignLeft
                    }

                    LatteComponents.Slider {
                        id: appletsSizeSlider
                        Layout.fillWidth: true
                        //!round to nearest odd number
                        value: 2 * Math.round(plasmoid.configuration.iconSize / 2)
                        from: 16
                        to: 512
                        stepSize: page.dialog.advancedLevel || (plasmoid.configuration.iconSize % 8 !== 0) ? 2 : 8
                        wheelEnabled: false

                        function updateIconSize() {
                            if (!pressed) {
                                plasmoid.configuration.iconSize = value;
                                syncGeometry.restart();
                            }
                        }

                        onPressedChanged: {
                            updateIconSize()
                        }

                        Component.onCompleted: {
                            valueChanged.connect(updateIconSize);
                        }

                        Component.onDestruction: {
                            valueChanged.disconnect(updateIconSize);
                        }
                    }

                    PlasmaComponents.Label {
                        text: i18nc("number in pixels, e.g. 12 px.", "%1 px.", appletsSizeSlider.value)//.arg(appletsSizeSlider.value)
                        horizontalAlignment: Text.AlignRight
                        Layout.minimumWidth: Kirigami.Units.gridUnit * 4
                        Layout.maximumWidth: Kirigami.Units.gridUnit * 4
                    }
                }

                RowLayout {
                    Layout.minimumWidth: page.dialog.optionsWidth
                    Layout.maximumWidth: Layout.minimumWidth
                    spacing: units.smallSpacing
                    visible: page.dialog.advancedLevel || plasmoid.configuration.proportionIconSize>0

                    PlasmaComponents.Label {
                        text: i18nc("relative size", "Relative size")
                        horizontalAlignment: Text.AlignLeft
                        enabled: proportionSizeSlider.value !== proportionSizeSlider.from
                    }

                    LatteComponents.Slider {
                        id: proportionSizeSlider
                        Layout.fillWidth: true
                        value: plasmoid.configuration.proportionIconSize
                        from: 1.0
                        to: (page.latteView.visibility.mode === LatteCore.types.SidebarOnDemand || page.latteView.visibility.mode === LatteCore.types.SidebarAutoHide)  ? 25 : 12
                        stepSize: 0.1
                        wheelEnabled: false

                        function updateProportionIconSize() {
                            if (!pressed) {
                                if(value===1) {
                                    plasmoid.configuration.proportionIconSize = -1;
                                } else {
                                    plasmoid.configuration.proportionIconSize = value;
                                }
                            }
                        }

                        onPressedChanged: {
                            updateProportionIconSize();
                        }

                        Component.onCompleted: {
                            valueChanged.connect(updateProportionIconSize)
                        }

                        Component.onDestruction: {
                            valueChanged.disconnect(updateProportionIconSize)
                        }
                    }

                    PlasmaComponents.Label {
                        id: absoluteSizeLbl
                        Layout.minimumWidth: Kirigami.Units.gridUnit * 4
                        Layout.maximumWidth: Kirigami.Units.gridUnit * 4

                        text: proportionSizeSlider.value !== proportionSizeSlider.from ?
                                  (absoluteSizeLblMouseArea.containsMouse ?
                                       i18nc("number in pixels, e.g. 64 px.","%1 px.", page.latteView.metrics.maxIconSize) :
                                       i18nc("number in percentage, e.g. 85 %","%1 %", proportionSizeSlider.value.toFixed(1))) :
                                  i18nc("no value in percentage","--- %")
                        horizontalAlignment: Text.AlignRight
                        enabled: proportionSizeSlider.value !== proportionSizeSlider.from

                        MouseArea {
                            id: absoluteSizeLblMouseArea
                            anchors.fill: parent
                            hoverEnabled: true
                        }
                    }
                }

                RowLayout {
                    Layout.minimumWidth: page.dialog.optionsWidth
                    Layout.maximumWidth: Layout.minimumWidth
                    spacing: units.smallSpacing
                    enabled: plasmoid.configuration.animationsEnabled

                    PlasmaComponents.Label {
                        text: i18n("Zoom on hover")
                        horizontalAlignment: Text.AlignLeft
                    }

                    LatteComponents.Slider {
                        id: zoomSlider
                        Layout.fillWidth: true
                        value: Number(1 + plasmoid.configuration.zoomLevel / 20).toFixed(2)
                        from: 1
                        to: 3.0
                        stepSize: 0.05
                        wheelEnabled: false

                        function updateZoomLevel() {
                            if (!pressed) {
                                var result = Math.round((value - 1) * 20)
                                plasmoid.configuration.zoomLevel = result
                            }
                        }

                        onPressedChanged: {
                            updateZoomLevel()
                        }

                        Component.onCompleted: {
                            valueChanged.connect(updateZoomLevel)
                        }

                        Component.onDestruction: {
                            valueChanged.disconnect(updateZoomLevel)
                        }
                    }

                    PlasmaComponents.Label {
                        text: i18nc("number in percentage, e.g. 85 %","%1 %", Number((zoomSlider.value * 100) - 100).toFixed(0))
                        horizontalAlignment: Text.AlignRight
                        Layout.minimumWidth: Kirigami.Units.gridUnit * 4
                        Layout.maximumWidth: Kirigami.Units.gridUnit * 4
                    }
                }
            }
        }
        //! END: Items

        //! BEGIN: Length
        ColumnLayout {
            Layout.fillWidth: true

            spacing: units.smallSpacing

            LatteComponents.Header {
                text: i18n("Length")
            }

            ColumnLayout {
                id: lengthColumn
                Layout.leftMargin: units.smallSpacing * 2
                Layout.rightMargin: units.smallSpacing * 2
                spacing: 0

                readonly property int labelsMaxWidth: Math.max(maxLengthLbl.implicitWidth,
                                                               minLengthLbl.implicitWidth,
                                                               offsetLbl.implicitWidth)

                RowLayout {
                    Layout.minimumWidth: page.dialog.optionsWidth
                    Layout.maximumWidth: Layout.minimumWidth
                    spacing: units.smallSpacing

                    PlasmaComponents.Label {
                        id: maxLengthLbl
                        text: i18n("Maximum")
                        horizontalAlignment: Text.AlignLeft
                    }

                    LatteComponents.Slider {
                        id: maxLengthSlider
                        Layout.fillWidth: true

                        value: plasmoid.configuration.maxLength
                        from: 0
                        to: 100
                        stepSize: 1
                        wheelEnabled: false

                        readonly property int localMinValue: 1

                        function updateMaxLength() {
                            if (!pressed && page.viewConfig.isReady) {
                                const maximum = Math.max(value, plasmoid.configuration.minLength, localMinValue);
                                const alignment = plasmoid.configuration.alignment;
                                const centered = alignment === LatteCore.types.Center || alignment === LatteCore.types.Justify;
                                plasmoid.configuration.offset = LatteCore.Tools.boundedViewOffset(maximum, plasmoid.configuration.offset, centered);
                                plasmoid.configuration.maxLength = maximum;

                                if (plasmoid.configuration.maxLength < plasmoid.configuration.minLength) {
                                    minLengthSlider.updateMinLength();
                                }
                            } else {
                                if ((value < plasmoid.configuration.minLength) || (value < localMinValue)) {
                                    value = Math.max(plasmoid.configuration.minLength, localMinValue);
                                }
                            }
                        }

                        onPressedChanged: {
                            updateMaxLength();
                        }

                        Component.onCompleted: {
                            valueChanged.connect(updateMaxLength)
                        }

                        Component.onDestruction: {
                            valueChanged.disconnect(updateMaxLength)
                        }
                    }

                    PlasmaComponents.Label {
                        text: i18nc("number in percentage, e.g. 85 %","%1 %", maxLengthSlider.value)
                        horizontalAlignment: Text.AlignRight
                        Layout.minimumWidth: Kirigami.Units.gridUnit * 4
                        Layout.maximumWidth: Kirigami.Units.gridUnit * 4

                        LatteComponents.ScrollArea {
                            anchors.fill: parent
                            delayIsEnabled: false

                            readonly property real smallStep: 0.1

                            onScrolledUp:  {
                                var ctrlModifier = (wheel.modifiers & Qt.ControlModifier);
                                if (ctrlModifier) {
                                    plasmoid.configuration.maxLength = plasmoid.configuration.maxLength + smallStep;
                                }
                            }

                            onScrolledDown: {
                                var ctrlModifier = (wheel.modifiers & Qt.ControlModifier);
                                if (ctrlModifier) {
                                    plasmoid.configuration.maxLength = plasmoid.configuration.maxLength - smallStep;
                                }
                            }

                            onClicked: {
                                plasmoid.configuration.maxLength = Math.round(plasmoid.configuration.maxLength);
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.minimumWidth: page.dialog.optionsWidth
                    Layout.maximumWidth: Layout.minimumWidth
                    spacing: units.smallSpacing
                    visible: page.dialog.advancedLevel
                    enabled: (plasmoid.configuration.alignment !== LatteCore.types.Justify)

                    PlasmaComponents.Label {
                        id: minLengthLbl
                        text: i18n("Minimum")
                        horizontalAlignment: Text.AlignLeft
                    }

                    LatteComponents.Slider {
                        id: minLengthSlider
                        Layout.fillWidth: true

                        value: plasmoid.configuration.minLength
                        from: 0
                        to: 100
                        stepSize: 1
                        wheelEnabled: false

                        function updateMinLength() {
                            if (!pressed  && page.viewConfig.isReady) {
                                plasmoid.configuration.minLength = value; //Math.min(value, plasmoid.configuration.maxLength);

                                if (plasmoid.configuration.minLength > maxLengthSlider.value) {
                                    maxLengthSlider.updateMaxLength();
                                }
                            } else {
                                if (value > plasmoid.configuration.maxLength) {
                                    value = plasmoid.configuration.maxLength
                                }
                            }
                        }

                        onPressedChanged: {
                            updateMinLength();
                        }

                        Component.onCompleted: {
                            valueChanged.connect(updateMinLength)
                        }

                        Component.onDestruction: {
                            valueChanged.disconnect(updateMinLength)
                        }
                    }

                    PlasmaComponents.Label {
                        text: i18nc("number in percentage, e.g. 85 %","%1 %", minLengthSlider.value)
                        horizontalAlignment: Text.AlignRight
                        Layout.minimumWidth: Kirigami.Units.gridUnit * 4
                        Layout.maximumWidth: Kirigami.Units.gridUnit * 4

                        LatteComponents.ScrollArea {
                            anchors.fill: parent
                            delayIsEnabled: false

                            readonly property real smallStep: 0.1

                            onScrolledUp:  {
                                var ctrlModifier = (wheel.modifiers & Qt.ControlModifier);
                                if (ctrlModifier) {
                                    plasmoid.configuration.minLength = plasmoid.configuration.minLength + smallStep;
                                }
                            }

                            onScrolledDown: {
                                var ctrlModifier = (wheel.modifiers & Qt.ControlModifier);
                                if (ctrlModifier) {
                                    plasmoid.configuration.minLength = plasmoid.configuration.minLength - smallStep;
                                }
                            }

                            onClicked: {
                                plasmoid.configuration.minLength = Math.round(plasmoid.configuration.minLength);
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.minimumWidth: page.dialog.optionsWidth
                    Layout.maximumWidth: Layout.minimumWidth
                    spacing: units.smallSpacing
                    visible: page.dialog.advancedLevel
                    enabled: offsetSlider.to > offsetSlider.from

                    PlasmaComponents.Label {
                        id: offsetLbl
                        text: i18n("Offset")
                        horizontalAlignment: Text.AlignLeft
                    }

                    LatteComponents.Slider {
                        id: offsetSlider
                        Layout.fillWidth: true
                        stepSize: 1
                        wheelEnabled: false

                        readonly property int screenLengthMaxFactor: (100 - plasmoid.configuration.maxLength) / 2

                        //! these properties are used in order to not update view_offset incorrectly when the primary config view
                        //! is changing between different views
                        property bool userInputIsValid: false
                        readonly property bool sliderIsReady: page.viewConfig.isReady && (from===fromValue) && (to===toValue)

                        readonly property int fromValue: ((plasmoid.configuration.alignment === LatteCore.types.Center)
                                                          || (plasmoid.configuration.alignment === LatteCore.types.Justify)) ? -offsetSlider.screenLengthMaxFactor :  0

                        readonly property int toValue: ((plasmoid.configuration.alignment === LatteCore.types.Center)
                                                        || (plasmoid.configuration.alignment === LatteCore.types.Justify)) ? offsetSlider.screenLengthMaxFactor :  2*offsetSlider.screenLengthMaxFactor

                        property real offsetValue: plasmoid.configuration.offset

                        Binding {
                            target: offsetSlider
                            property: "from"
                            when: page.viewConfig.isReady
                            value: offsetSlider.fromValue
                        }

                        Binding {
                            target: offsetSlider
                            property: "to"
                            when: page.viewConfig.isReady
                            value: offsetSlider.toValue
                        }

                        function updateOffset() {
                            if (!pressed && sliderIsReady) {
                                if (userInputIsValid) {
                                    plasmoid.configuration.offset = value;
                                } else {
                                    value = Math.min(Math.max(from, plasmoid.configuration.offset), to);
                                    plasmoid.configuration.offset = value;
                                }

                                var newTotal = Math.abs(value) + plasmoid.configuration.maxLength;

                                //centered and justify alignments based on offset and get out of the screen in some cases
                                var centeredCheck = ((plasmoid.configuration.alignment === LatteCore.types.Center)
                                                     || (plasmoid.configuration.alignment === LatteCore.types.Justify))
                                        && ((Math.abs(value) + plasmoid.configuration.maxLength/2) > 50);
                                if (newTotal > 100 || centeredCheck) {
                                    plasmoid.configuration.maxLength = ((plasmoid.configuration.alignment === LatteCore.types.Center)
                                                                        || (plasmoid.configuration.alignment === LatteCore.types.Justify)) ?
                                                2*(50 - Math.abs(value)) :100 - Math.abs(value);
                                }
                            }
                        }

                        onPressedChanged: {
                            if (pressed) {
                                userInputIsValid = true;
                            } else {
                                updateOffset();
                                userInputIsValid = false;
                            }
                        }

                        Component.onCompleted: {
                            offsetValueChanged.connect(updateOffset);
                            fromChanged.connect(updateOffset);
                            toChanged.connect(updateOffset);
                            sliderIsReadyChanged.connect(updateOffset);

                            updateOffset();
                        }

                        Component.onDestruction: {
                            offsetValueChanged.disconnect(updateOffset);
                            fromChanged.disconnect(updateOffset);
                            toChanged.disconnect(updateOffset);
                            sliderIsReadyChanged.disconnect(updateOffset);
                        }
                    }

                    PlasmaComponents.Label {
                        text: i18nc("number in percentage, e.g. 85 %","%1 %", offsetSlider.value)
                        horizontalAlignment: Text.AlignRight
                        Layout.minimumWidth: Kirigami.Units.gridUnit * 4
                        Layout.maximumWidth: Kirigami.Units.gridUnit * 4

                        LatteComponents.ScrollArea {
                            anchors.fill: parent
                            delayIsEnabled: false

                            readonly property real smallStep: 0.1

                            onScrolledUp:  {
                                var ctrlModifier = (wheel.modifiers & Qt.ControlModifier);
                                if (ctrlModifier) {
                                    plasmoid.configuration.offset= plasmoid.configuration.offset + smallStep;
                                }
                            }

                            onScrolledDown: {
                                var ctrlModifier = (wheel.modifiers & Qt.ControlModifier);
                                if (ctrlModifier) {
                                    plasmoid.configuration.offset = plasmoid.configuration.offset - smallStep;
                                }
                            }

                            onClicked: {
                                plasmoid.configuration.offset = Math.round(plasmoid.configuration.offset);
                            }
                        }
                    }
                }
            }
            LatteComponents.SubHeader {
                visible: page.dialog.advancedLevel
                text: i18nc("@label dynamic length configuration", "Dynamic Length Adjustments")
                enabled: true
            }

            LatteComponents.CheckBoxesColumn {
                enabled: page.dialog.advancedLevel;
                LatteComponents.CheckBox {
                    id: maximizeWhenMaximizedChk
                    Layout.maximumWidth: page.dialog.optionsWidth
                    text: i18nc("@label", "Maximize panel length in presence of maximized windows")
                    tooltip: i18n("Change panel length to maximum screen size when there is a maximized window present on the screen")
                    enabled: showBackground.checked
                    visible: page.dialog.advancedLevel
                    value: plasmoid.configuration.maximizeWhenMaximized

                    onClicked: {
                        plasmoid.configuration.maximizeWhenMaximized = !plasmoid.configuration.maximizeWhenMaximized;
                    }
                }
            }
        }
        //! END: Length

        //! BEGIN: Margins
        ColumnLayout {
            id: marginsColumn
            Layout.fillWidth: true

            spacing: units.smallSpacing
            visible: page.dialog.advancedLevel

            readonly property int maxMargin: 25

            LatteComponents.Header {
                text: i18n("Margins")
            }

            RowLayout {
                Layout.leftMargin: units.smallSpacing * 2
                Layout.rightMargin: units.smallSpacing * 2
                PlasmaComponents.Label { text: i18n("Gap from maximized windows (px)") }
                QQC2.SpinBox {
                    from: 0
                    to: 128
                    editable: true
                    value: page.dockConfiguration.windowGap
                    enabled: page.latteView && page.latteView.visibility.mode === LatteCore.types.AlwaysVisible
                    onValueModified: page.dockConfiguration.windowGap = value
                    QQC2.ToolTip.visible: hovered
                    QQC2.ToolTip.text: i18n("Reserve extra space between windows and the dock in Always Visible mode")
                }
            }

            ColumnLayout{
                Layout.leftMargin: units.smallSpacing * 2
                Layout.rightMargin: units.smallSpacing * 2
                spacing: 0

                RowLayout {
                    Layout.minimumWidth: page.dialog.optionsWidth
                    Layout.maximumWidth: Layout.minimumWidth

                    spacing: units.smallSpacing

                    PlasmaComponents.Label {
                        text: i18n("Length")
                        horizontalAlignment: Text.AlignLeft
                    }

                    LatteComponents.Slider {
                        id: lengthExtMarginSlider
                        Layout.fillWidth: true

                        value: plasmoid.configuration.lengthExtMargin
                        from: 0
                        to: marginsColumn.maxMargin
                        stepSize: 1
                        wheelEnabled: false

                        onPressedChanged: {
                            if (!pressed) {
                                plasmoid.configuration.lengthExtMargin = value;
                            }
                        }
                    }

                    PlasmaComponents.Label {
                        text: lengthMarginLblMouseArea.containsMouse ?
                                  i18nc("number in pixels, e.g. 8 px.","%1 px.", currentValueInPixels) :
                                  i18nc("number in percentage, e.g. 85 %","%1 %", lengthExtMarginSlider.value)
                        horizontalAlignment: Text.AlignRight
                        Layout.minimumWidth: Kirigami.Units.gridUnit * 4
                        Layout.maximumWidth: Kirigami.Units.gridUnit * 4

                        readonly property int currentValueInPixels: (lengthExtMarginSlider.value/100) * page.latteView.metrics.maxIconSize

                        MouseArea {
                            id: lengthMarginLblMouseArea
                            anchors.fill: parent
                            hoverEnabled: true
                        }
                    }
                }

                RowLayout {
                    Layout.minimumWidth: page.dialog.optionsWidth
                    Layout.maximumWidth: Layout.minimumWidth
                    spacing: units.smallSpacing

                    PlasmaComponents.Label {
                        text: i18n("Thickness")
                        horizontalAlignment: Text.AlignLeft
                    }

                    LatteComponents.Slider {
                        id: thickMarginSlider
                        Layout.fillWidth: true

                        value: plasmoid.configuration.thickMargin
                        from: 0
                        to: 60
                        stepSize: 1
                        wheelEnabled: false
                        minimumInternalValue: page.latteView.indicator.info.minThicknessPadding * 100

                        onPressedChanged: {
                            if (!pressed) {
                                plasmoid.configuration.thickMargin = value;
                            }
                        }
                    }

                    PlasmaComponents.Label {
                        text: thickMarginLblMouseArea.containsMouse ?
                                  i18nc("number in pixels, e.g. 8 px.","%1 px.", currentValueInPixels) :
                                  i18nc("number in percentage, e.g. 85 %","%1 %", currentValue)
                        horizontalAlignment: Text.AlignRight
                        Layout.minimumWidth: Kirigami.Units.gridUnit * 4
                        Layout.maximumWidth: Kirigami.Units.gridUnit * 4

                        readonly property int currentValue: Math.max(thickMarginSlider.minimumInternalValue, thickMarginSlider.value)
                        readonly property int currentValueInPixels: (currentValue/100) * page.latteView.metrics.maxIconSize

                        MouseArea {
                            id: thickMarginLblMouseArea
                            anchors.fill: parent
                            hoverEnabled: true
                        }
                    }
                }

                RowLayout {
                    Layout.minimumWidth: page.dialog.optionsWidth
                    Layout.maximumWidth: Layout.minimumWidth
                    spacing: units.smallSpacing

                    PlasmaComponents.Label {
                        text: i18n("Floating gap")
                        horizontalAlignment: Text.AlignLeft
                    }

                    LatteComponents.Slider {
                        id: screenEdgeMarginSlider
                        Layout.fillWidth: true

                        value: plasmoid.configuration.screenEdgeMargin
                        from: -1
                        to: 256
                        stepSize: 1
                        wheelEnabled: false

                        onPressedChanged: {
                            if (!pressed) {
                                plasmoid.configuration.screenEdgeMargin = value;
                            }
                        }
                    }

                    PlasmaComponents.Label {
                        text: currentValue < 0 ? "---" : i18nc("number in pixels, e.g. 85 px.","%1 px.", currentValue)
                        horizontalAlignment: Text.AlignRight
                        Layout.minimumWidth: Kirigami.Units.gridUnit * 4
                        Layout.maximumWidth: Kirigami.Units.gridUnit * 4

                        readonly property int currentValue: screenEdgeMarginSlider.value
                    }
                }
            }
        }
        //! END: Margins

        //! BEGIN: Colors
        ColumnLayout {
            spacing: units.smallSpacing
            visible: page.dialog.advancedLevel

            LatteComponents.Header {
                Layout.columnSpan: 4
                text: i18n("Colors")
            }

            GridLayout {
                id: colorsGridLayout
                Layout.minimumWidth: page.dialog.optionsWidth
                Layout.maximumWidth: Layout.minimumWidth
                Layout.leftMargin: units.smallSpacing * 2
                Layout.rightMargin: units.smallSpacing * 2
                Layout.topMargin: units.smallSpacing
                columnSpacing: units.smallSpacing
                rowSpacing: units.smallSpacing
                columns: 2

                readonly property bool colorsScriptIsPresent: !!page.universalSettings && page.universalSettings.colorsScriptIsPresent

                PlasmaComponents.Label {
                    text: i18n("Palette")
                }

                QQC2.ComboBox {
                    Layout.fillWidth: true
                    model: [
                        {
                            name: i18nc("plasma theme colors", "Plasma Theme Colors"),
                            value: LatteContainment.types.PlasmaThemeColors
                        },{
                            name: i18nc("dark theme colors", "Dark Colors"),
                            value: LatteContainment.types.DarkThemeColors
                        },{
                            name: i18nc("light theme colors", "Light Colors"),
                            value: LatteContainment.types.LightThemeColors
                        },{
                            name: i18nc("layout custom colors", "Layout Custom Colors"),
                            value: LatteContainment.types.LayoutThemeColors
                        },{
                            name: i18nc("reverse plasma theme colors", "Reverse"),
                            value: LatteContainment.types.ReverseThemeColors
                        },{
                            name: i18nc("smart theme colors", "Smart Colors Based On Desktop Background"),
                            value: LatteContainment.types.SmartThemeColors
                        }
                    ]

                    currentIndex: colorsToIndex(plasmoid.configuration.themeColors)
                    textRole: "name"
                    onCurrentIndexChanged: plasmoid.configuration.themeColors = model[currentIndex].value

                    function colorsToIndex(colors) {
                        if (colors === LatteContainment.types.PlasmaThemeColors) {
                            return 0;
                        } else if (colors === LatteContainment.types.DarkThemeColors) {
                            return 1;
                        } else if (colors === LatteContainment.types.LightThemeColors) {
                            return 2;
                        } else if (colors === LatteContainment.types.ReverseThemeColors) {
                            return 4;
                        } else if (colors === LatteContainment.types.LayoutThemeColors) {
                            return 3;
                        } else if (colors === LatteContainment.types.SmartThemeColors) {
                            return 5;
                        }
                    }
                }

                PlasmaComponents.Label {
                    text: i18n("From Window")
                }

                LatteComponents.ComboBox {
                    Layout.fillWidth: true
                    model: [
                        {
                            name: i18n("Disabled"),
                            icon: "",
                            toolTip: i18n("Colors are not going to take into account any windows")
                        },{
                            name: i18n("Current Active Window"),
                            icon: !colorsGridLayout.colorsScriptIsPresent ? "state-warning" : "",
                            toolTip: colorsGridLayout.colorsScriptIsPresent ?
                                         i18n("Colors are going to be based on the active window") :
                                         i18n("Colors are going to be based on the active window.\nWarning: The Latte Window Colors KWin script is not running. Normal palette colors are used until it is available.")
                        },{
                            name: i18n("Any Touching Window"),
                            icon: !colorsGridLayout.colorsScriptIsPresent ? "state-warning" : "",
                            toolTip: colorsGridLayout.colorsScriptIsPresent ?
                                         i18n("Colors are going to be based on windows that are touching the view") :
                                         i18n("Colors are going to be based on windows that are touching the view.\nWarning: The Latte Window Colors KWin script is not running. Normal palette colors are used until it is available.")
                        }
                    ]

                    textRole: "name"
                    iconRole: "icon"
                    toolTipRole: "toolTip"
                    blankSpaceForEmptyIcons: !colorsGridLayout.colorsScriptIsPresent
                    popUpAlignRight: Qt.application.layoutDirection !== Qt.RightToLeft

                    currentIndex: plasmoid.configuration.windowColors
                    onCurrentIndexChanged: plasmoid.configuration.windowColors = currentIndex
                }

                QQC2.CheckBox {
                    Layout.columnSpan: 2
                    text: i18n("Use custom background color")
                    checked: page.dockConfiguration.customBackgroundColorEnabled
                    onToggled: page.dockConfiguration.customBackgroundColorEnabled = checked
                }
                PlasmaComponents.Label { text: i18n("Day color") }
                BackgroundColorButton {
                    configuration: page.dockConfiguration
                    setting: "customBackgroundColor"
                    enabled: page.dockConfiguration.customBackgroundColorEnabled
                }
                QQC2.CheckBox {
                    Layout.columnSpan: 2
                    text: i18n("Switch background colors by time of day")
                    enabled: page.dockConfiguration.customBackgroundColorEnabled
                    checked: page.dockConfiguration.backgroundColorScheduleEnabled
                    onToggled: page.dockConfiguration.backgroundColorScheduleEnabled = checked
                }
                PlasmaComponents.Label { text: i18n("Night color") }
                BackgroundColorButton {
                    configuration: page.dockConfiguration
                    setting: "customNightBackgroundColor"
                    enabled: page.dockConfiguration.customBackgroundColorEnabled && page.dockConfiguration.backgroundColorScheduleEnabled
                }
                PlasmaComponents.Label { text: i18n("Day starts (local time)") }
                ScheduleTime {
                    configuration: page.dockConfiguration
                    setting: "backgroundDayStart"
                    enabled: page.dockConfiguration.customBackgroundColorEnabled && page.dockConfiguration.backgroundColorScheduleEnabled
                }
                PlasmaComponents.Label { text: i18n("Night starts (local time)") }
                ScheduleTime {
                    configuration: page.dockConfiguration
                    setting: "backgroundNightStart"
                    enabled: page.dockConfiguration.customBackgroundColorEnabled && page.dockConfiguration.backgroundColorScheduleEnabled
                }


            }
        }
        //! END: Colors

        //! BEGIN: Background
        ColumnLayout {
            Layout.fillWidth: true
            spacing: units.smallSpacing

            LatteComponents.HeaderSwitch {
                id: showBackground
                Layout.minimumWidth: page.dialog.optionsWidth + 2 *units.smallSpacing
                Layout.maximumWidth: Layout.minimumWidth
                Layout.minimumHeight: implicitHeight
                Layout.bottomMargin: units.smallSpacing
                checked: plasmoid.configuration.useThemePanel
                text: i18n("Background")
                tooltip: i18n("Enable/disable background")

                onPressed: {
                    plasmoid.configuration.useThemePanel = !plasmoid.configuration.useThemePanel;
                }
            }

            ColumnLayout {
                Layout.leftMargin: units.smallSpacing * 2
                Layout.rightMargin: units.smallSpacing * 2
                spacing: 0

                RowLayout {
                    Layout.minimumWidth: page.dialog.optionsWidth
                    Layout.maximumWidth: Layout.minimumWidth

                    PlasmaComponents.Label {
                        enabled: showBackground.checked
                        text: i18n("Thickness")
                        horizontalAlignment: Text.AlignLeft
                    }

                    LatteComponents.Slider {
                        id: panelSizeSlider
                        Layout.fillWidth: true
                        enabled: showBackground.checked

                        value: plasmoid.configuration.panelSize
                        from: 0
                        to: 100
                        stepSize: 1
                        wheelEnabled: false

                        function updatePanelSize() {
                            if (!pressed)
                                plasmoid.configuration.panelSize = value
                        }

                        onPressedChanged: {
                            updatePanelSize();
                        }

                        Component.onCompleted: {
                            valueChanged.connect(updatePanelSize)
                        }

                        Component.onDestruction: {
                            valueChanged.disconnect(updatePanelSize)
                        }
                    }

                    PlasmaComponents.Label {
                        enabled: showBackground.checked
                        text: i18nc("number in percentage, e.g. 85 %","%1 %", panelSizeSlider.value)
                        horizontalAlignment: Text.AlignRight
                        Layout.minimumWidth: Kirigami.Units.gridUnit * 4
                        Layout.maximumWidth: Kirigami.Units.gridUnit * 4
                    }
                }

                RowLayout {
                    Layout.minimumWidth: page.dialog.optionsWidth
                    Layout.maximumWidth: Layout.minimumWidth

                    PlasmaComponents.Label {
                        text: plasmoid.configuration.backgroundOnlyOnMaximized && plasmoid.configuration.solidBackgroundForMaximized ?
                                  i18nc("opacity when desktop background is busy from contrast point of view","Busy Opacity") : i18n("Opacity")
                        horizontalAlignment: Text.AlignLeft
                        enabled: transparencySlider.enabled
                    }

                    LatteComponents.Slider {
                        id: transparencySlider
                        Layout.fillWidth: true
                        enabled: showBackground.checked //&& !blockOpacityAdjustment

                        value: plasmoid.configuration.panelTransparency
                        from: -1
                        to: 100
                        stepSize: 1
                        wheelEnabled: false

                        function updatePanelTransparency() {
                            if (!pressed)
                                plasmoid.configuration.panelTransparency = value
                        }

                        onPressedChanged: {
                            updatePanelTransparency();
                        }

                        Component.onCompleted: {
                            valueChanged.connect(updatePanelTransparency);
                        }

                        Component.onDestruction: {
                            valueChanged.disconnect(updatePanelTransparency);
                        }
                    }

                    PlasmaComponents.Label {
                        enabled: transparencySlider.enabled
                        text: transparencySlider.value >= 0 ? i18nc("number in percentage, e.g. 85 %","%1 %", transparencySlider.value) : i18nc("Default word abbreviation", "Def.")
                        horizontalAlignment: Text.AlignRight
                        Layout.minimumWidth: Kirigami.Units.gridUnit * 4
                        Layout.maximumWidth: Kirigami.Units.gridUnit * 4
                    }
                }

                RowLayout {
                    Layout.minimumWidth: page.dialog.optionsWidth
                    Layout.maximumWidth: Layout.minimumWidth
                    visible: page.dialog.advancedLevel && page.dialog.kirigamiLibraryIsFound

                    PlasmaComponents.Label {
                        text: i18n("Radius")
                        horizontalAlignment: Text.AlignLeft
                        enabled: radiusSlider.enabled
                    }

                    LatteComponents.Slider {
                        id: radiusSlider
                        Layout.fillWidth: true
                        enabled: showBackground.checked && allCorners.checked

                        value: plasmoid.configuration.backgroundRadius
                        from: -1
                        to: 50
                        stepSize: 1
                        wheelEnabled: false

                        function updateBackgroundRadius() {
                            if (!pressed) {
                                plasmoid.configuration.backgroundRadius = value
                            }
                        }

                        onPressedChanged: updateBackgroundRadius();
                        Component.onCompleted: valueChanged.connect(updateBackgroundRadius);
                        Component.onDestruction: valueChanged.disconnect(updateBackgroundRadius);
                    }

                    PlasmaComponents.Label {
                        enabled: radiusSlider.enabled
                        text: radiusSlider.value >= 0 ? i18nc("number in percentage, e.g. 85 %","%1 %", radiusSlider.value) : i18nc("Default word abbreviation", "Def.")
                        horizontalAlignment: Text.AlignRight
                        Layout.minimumWidth: Kirigami.Units.gridUnit * 4
                        Layout.maximumWidth: Kirigami.Units.gridUnit * 4
                    }
                }

                RowLayout {
                    Layout.minimumWidth: page.dialog.optionsWidth
                    Layout.maximumWidth: Layout.minimumWidth
                    visible: page.dialog.advancedLevel && page.dialog.kirigamiLibraryIsFound

                    PlasmaComponents.Label {
                        text: i18n("Shadow")
                        horizontalAlignment: Text.AlignLeft
                        enabled: shadowSlider.enabled
                    }

                    LatteComponents.Slider {
                        id: shadowSlider
                        Layout.fillWidth: true
                        enabled: showBackground.checked && panelShadows.checked

                        value: plasmoid.configuration.backgroundShadowSize
                        from: -1
                        to: 50
                        stepSize: 1
                        wheelEnabled: false

                        function updateBackgroundShadowSize() {
                            if (!pressed) {
                                plasmoid.configuration.backgroundShadowSize = value
                            }
                        }

                        onPressedChanged: updateBackgroundShadowSize();
                        Component.onCompleted: valueChanged.connect(updateBackgroundShadowSize);
                        Component.onDestruction: valueChanged.disconnect(updateBackgroundShadowSize);
                    }

                    PlasmaComponents.Label {
                        enabled: shadowSlider.enabled
                        text: shadowSlider.value >= 0 ? i18nc("number in pixels, e.g. 12 px.", "%1 px.", shadowSlider.value ) : i18nc("Default word abbreviation", "Def.")
                        horizontalAlignment: Text.AlignRight
                        Layout.minimumWidth: Kirigami.Units.gridUnit * 4
                        Layout.maximumWidth: Kirigami.Units.gridUnit * 4
                    }
                }

                RowLayout {
                    Layout.minimumWidth: page.dialog.optionsWidth
                    Layout.maximumWidth: Layout.minimumWidth
                    Layout.topMargin: units.smallSpacing
                    spacing: 2
                    visible: page.dialog.advancedLevel

                    readonly property int buttonSize: (page.dialog.optionsWidth - (2 * spacing)) / children.length

                    LatteComponents.Button {
                        id: panelBlur
                        Layout.minimumWidth: parent.buttonSize
                        Layout.maximumWidth: Layout.minimumWidth
                        text: i18n("Blur")
                        tooltip: i18n("Background is blurred underneath")
                        checkable: true
                        enabled: showBackground.checked

                        readonly property int blurEnabled: plasmoid.configuration.blurEnabled

                        onBlurEnabledChanged: checked = blurEnabled;

                        onClicked: {
                            plasmoid.configuration.blurEnabled  = checked
                        }
                    }

                    LatteComponents.Button {
                        id: panelShadows
                        Layout.minimumWidth: parent.buttonSize
                        Layout.maximumWidth: Layout.minimumWidth
                        text: i18n("Shadows")
                        tooltip: i18n("Background shows its shadows")
                        checkable: true
                        enabled: showBackground.checked && page.themeExtended.hasShadow

                        readonly property int panelShadows: plasmoid.configuration.panelShadows

                        onPanelShadowsChanged: checked = panelShadows

                        onClicked: {
                            plasmoid.configuration.panelShadows  = checked
                        }
                    }

                    LatteComponents.Button {
                        id: solidBackground
                        Layout.minimumWidth: parent.buttonSize
                        Layout.maximumWidth: Layout.minimumWidth
                        text: i18n("Outline")
                        tooltip: i18n("Background draws a line for its borders. You can set the line size from Latte Preferences")
                        checkable: true
                        checked: plasmoid.configuration.panelOutline
                        enabled: showBackground.checked

                        onClicked: {
                            plasmoid.configuration.panelOutline = checked;
                        }
                    }

                    LatteComponents.Button {
                        id: allCorners
                        Layout.minimumWidth: parent.buttonSize
                        Layout.maximumWidth: Layout.minimumWidth
                        text: i18n("All Corners")
                        tooltip: i18n("Background draws all corners at all cases.")
                        checkable: true
                        checked: plasmoid.configuration.backgroundAllCorners
                        enabled: showBackground.checked
                                 && ((plasmoid.configuration.screenEdgeMargin===-1) /*no-floating*/
                                     || (plasmoid.configuration.screenEdgeMargin > -1 /*floating with justify alignment and 100% maxlength*/
                                         && plasmoid.configuration.alignment ===LatteCore.types.Justify
                                         && plasmoid.configuration.maxLength===100))

                        onClicked: {
                            plasmoid.configuration.backgroundAllCorners = checked;
                        }
                    }
                }

                PlasmaComponents.Label {
                    id: glassMaterialLabel
                    Layout.minimumWidth: page.dialog.optionsWidth
                    Layout.maximumWidth: Layout.minimumWidth
                    Layout.topMargin: page.units.smallSpacing
                    text: i18n("Glass material") // qmllint disable unqualified
                    horizontalAlignment: Text.AlignLeft
                }

                QQC2.ComboBox {
                    id: glassMaterialCombo
                    Layout.fillWidth: true
                    Layout.minimumWidth: Math.max(page.dialog.optionsWidth, page.units.gridUnit * 16)
                    Layout.preferredWidth: Layout.minimumWidth
                    Layout.minimumHeight: Math.max(30, Math.round(page.units.gridUnit * 2.1))
                    enabled: showBackground.checked
                    model: [
                        {
                            "name": i18n("Disabled"), // qmllint disable unqualified
                            "value": -1
                        },
                        {
                            "name": i18n("Liquid Glass"), // qmllint disable unqualified
                            "value": 0
                        },
                        {
                            "name": i18n("Frosted Glass"), // qmllint disable unqualified
                            "value": 1
                        }
                    ]
                    textRole: "name"
                    currentIndex: page.dockConfiguration.glassMaterial === 0 ? 1 : (page.dockConfiguration.glassMaterial === 1 ? 2 : 0)

                    delegate: QQC2.ItemDelegate {
                        id: glassMaterialDelegate
                        required property int index
                        required property var modelData
                        width: glassMaterialCombo.popup.width
                        height: Math.max(30, Math.round(page.units.gridUnit * 2.2))
                        text: glassMaterialDelegate.modelData.name
                        highlighted: glassMaterialCombo.highlightedIndex === glassMaterialDelegate.index

                        contentItem: QQC2.Label {
                            text: glassMaterialDelegate.text
                            color: glassMaterialDelegate.highlighted
                                   ? glassMaterialDelegate.palette.highlightedText
                                   : glassMaterialDelegate.palette.text
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                        }
                    }

                    onActivated: {
                        if (glassMaterialCombo.currentIndex < 0) {
                            return;
                        }

                        page.dockConfiguration.glassMaterial = glassMaterialCombo.model[glassMaterialCombo.currentIndex]["value"];
                    }
                }

                LatteComponents.SubHeader {
                    visible: page.dialog.advancedLevel
                    text: i18nc("dynamic visibility for background", "Dynamic Visibility")
                }

                LatteComponents.CheckBoxesColumn {
                    LatteComponents.CheckBox {
                        id: solidForMaximizedChk
                        Layout.maximumWidth: page.dialog.optionsWidth
                        text: i18n("Prefer opaque background when touching any window")
                        tooltip: i18n("Background removes its transparency setting when a window is touching")
                        enabled: showBackground.checked
                        visible: page.dialog.advancedLevel
                        value: plasmoid.configuration.solidBackgroundForMaximized

                        onClicked: {
                            plasmoid.configuration.solidBackgroundForMaximized = !plasmoid.configuration.solidBackgroundForMaximized;
                        }
                    }

                    LatteComponents.CheckBox {
                        id: onlyOnMaximizedChk
                        Layout.maximumWidth: page.dialog.optionsWidth
                        text: i18n("Hide background when not needed")
                        tooltip: i18n("Background becomes hidden except when a window is touching or the desktop background is busy")
                        enabled: showBackground.checked
                        visible: page.dialog.advancedLevel
                        value: plasmoid.configuration.backgroundOnlyOnMaximized

                        onClicked: {
                            plasmoid.configuration.backgroundOnlyOnMaximized = !plasmoid.configuration.backgroundOnlyOnMaximized;
                        }
                    }

                    LatteComponents.CheckBox {
                        id: hideShadowsOnMaximizedChk
                        Layout.maximumWidth: page.dialog.optionsWidth
                        text: i18n("Hide background shadow for maximized windows")
                        tooltip: i18n("Background shadows become hidden when an active maximized window is touching the view")
                        enabled: showBackground.checked
                        visible: page.dialog.advancedLevel
                        value: plasmoid.configuration.disablePanelShadowForMaximized

                        onClicked: {
                            plasmoid.configuration.disablePanelShadowForMaximized = !plasmoid.configuration.disablePanelShadowForMaximized;
                        }
                    }
                }

                LatteComponents.SubHeader {
                    visible: page.dialog.advancedLevel
                    text: i18n("Exceptions")
                }

                LatteComponents.CheckBox {
                    id: solidForPopupsChk
                    Layout.maximumWidth: page.dialog.optionsWidth
                    text: i18n("Prefer Plasma background and colors for expanded applets")
                    tooltip: i18n("Background becomes opaque in plasma style when applets are expanded")
                    enabled: showBackground.checked
                    visible: page.dialog.advancedLevel
                    value: plasmoid.configuration.plasmaBackgroundForPopups

                    onClicked: {
                        plasmoid.configuration.plasmaBackgroundForPopups = !plasmoid.configuration.plasmaBackgroundForPopups;
                    }
                }
            }
        }
        //! END: Background
    }
}
