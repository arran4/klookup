// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Flow {
    id: row
    property var themeModel: null
    property var items: []

    Layout.fillWidth: true
    spacing: 8
    visible: row.items && row.items.length > 0

    Repeater {
        model: row.items ? row.items : []
        delegate: Rectangle {
            radius: 6
            color: row.themeModel ? row.themeModel.colorAlternateBase : "#f0f0f0"
            border.color: row.themeModel ? row.themeModel.colorMid : "#cccccc"
            border.width: 1
            implicitWidth: Math.max(92, tileCol.implicitWidth + 20)
            implicitHeight: tileCol.implicitHeight + 14

            ColumnLayout {
                id: tileCol
                anchors.centerIn: parent
                spacing: 2

                Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: String(modelData.label || "")
                    textFormat: Text.PlainText
                    font.pixelSize: 10
                    color: row.themeModel ? row.themeModel.colorMutedText : "#666666"
                }
                Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: String(modelData.value || "")
                    textFormat: Text.PlainText
                    font.bold: true
                    font.pixelSize: 15
                    color: row.themeModel ? row.themeModel.colorText : "#111111"
                }
                Label {
                    Layout.alignment: Qt.AlignHCenter
                    visible: modelData.detail !== undefined && String(modelData.detail) !== ""
                    text: String(modelData.detail || "")
                    textFormat: Text.PlainText
                    font.pixelSize: 10
                    color: row.themeModel ? row.themeModel.colorMutedText : "#666666"
                }
            }
        }
    }
}
