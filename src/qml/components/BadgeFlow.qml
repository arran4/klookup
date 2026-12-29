// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Flow {
    id: flow
    property var themeModel: null
    property var items: []

    Layout.fillWidth: true
    spacing: 6
    visible: flow.items && flow.items.length > 0

    Repeater {
        model: flow.items ? flow.items : []
        delegate: Rectangle {
            property bool isObj: typeof modelData === "object" && modelData !== null
            property string labelText: isObj ? String(modelData.label || "") : String(modelData || "")
            property string tone: isObj ? String(modelData.tone || "") : ""
            visible: labelText !== ""
            radius: 4
            color: tone === "accent"
                   ? (flow.themeModel ? flow.themeModel.colorHighlight : "#3584e4")
                   : (flow.themeModel ? flow.themeModel.colorAlternateBase : "#eeeeee")
            border.color: tone === "accent"
                          ? (flow.themeModel ? flow.themeModel.colorHighlight : "#3584e4")
                          : (flow.themeModel ? flow.themeModel.colorMid : "#cccccc")
            border.width: 1
            implicitWidth: Math.min(flow.width > 0 ? flow.width : 600, badgeLabel.implicitWidth + 12)
            implicitHeight: badgeLabel.implicitHeight + 6

            Label {
                id: badgeLabel
                anchors.centerIn: parent
                width: Math.min(implicitWidth, parent.width - 10)
                text: parent.labelText
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: parent.tone === "accent"
                       ? (flow.themeModel ? flow.themeModel.colorHighlightedText : "#ffffff")
                       : (flow.themeModel ? flow.themeModel.colorText : "#111111")
                font.pixelSize: 11
            }
        }
    }
}
