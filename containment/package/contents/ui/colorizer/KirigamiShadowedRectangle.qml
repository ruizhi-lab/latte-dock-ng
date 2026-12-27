/*
    SPDX-FileCopyrightText: 2020 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

import org.kde.kirigami as Kirigami

Kirigami.ShadowedRectangle {
    radius: painter.radius
    color: "transparent"
    shadow.size: main.shadowSize
    //! Default alpha offset matches Plasma theme SVG shadows; Modern sets it to 0 for its explicit soft alpha.
    shadow.color: main.effectiveShadowColor
}
