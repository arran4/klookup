// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls

Button {
    id: tb
    property var themeModel: null
    property bool checkedHighlight: false

    implicitHeight: Math.max(28, tbLabel.implicitHeight + 10)
    implicitWidth: tbLabel.implicitWidth + 18

    contentItem: Label {
        id: tbLabel
        text: tb.text
        textFormat: Text.PlainText
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        color: tb.checkedHighlight
               ? (tb.themeModel ? tb.themeModel.colorHighlightedText : "#ffffff")
               : (tb.themeModel ? tb.themeModel.colorButtonText : "#111111")
        opacity: tb.enabled ? 1.0 : 0.5
    }

    background: Rectangle {
        radius: 4
        color: {
            if (tb.checkedHighlight)
                return tb.themeModel ? tb.themeModel.colorHighlight : "#3584e4";
            if (tb.down)
                return tb.themeModel ? tb.themeModel.colorMid : "#cccccc";
            if (tb.hovered)
                return tb.themeModel ? tb.themeModel.colorAlternateBase : "#e8e8e8";
            return tb.themeModel ? tb.themeModel.colorButton : "#e0e0e0";
        }
        border.color: (tb.activeFocus || tb.checkedHighlight)
                      ? (tb.themeModel ? tb.themeModel.colorHighlight : "#3584e4")
                      : (tb.themeModel ? tb.themeModel.colorMid : "#999999")
        border.width: 1
    }
}
