/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami

Kirigami.FormLayout {
    property alias cfg_lengthType: lengthType.currentIndex
    property alias cfg_lengthPixels: pixels.value
    property alias cfg_lengthPercentage: percentage.value

    Controls.ComboBox {
        id: lengthType
        Kirigami.FormData.label: i18n("Length")
        model: [i18n("Pixels"), i18n("Percentage of icon size"), i18n("Expanding"), i18n("Icon size")]
    }

    Controls.SpinBox {
        id: pixels
        Kirigami.FormData.label: i18n("Pixels")
        from: 5
        to: 4096
        visible: lengthType.currentIndex === 0
    }

    Controls.SpinBox {
        id: percentage
        Kirigami.FormData.label: i18n("Percentage")
        from: 10
        to: 1000
        visible: lengthType.currentIndex === 1
    }
}
