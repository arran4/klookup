// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: grid
    property var themeModel: null
    property var items: []

    Layout.fillWidth: true
    spacing: 4
    visible: grid.items && grid.items.length > 0

    Repeater {
        model: grid.items ? grid.items : []
        delegate: RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Label {
                Layout.preferredWidth: Math.min(160, Math.max(90, grid.width * 0.28))
                Layout.alignment: Qt.AlignTop
                text: String(modelData.label || "")
                textFormat: Text.PlainText
                font.bold: true
                font.pixelSize: 12
                color: grid.themeModel ? grid.themeModel.colorMutedText : "#555555"
                wrapMode: Text.WordWrap
            }

            Label {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                text: String(modelData.value || "")
                textFormat: Text.PlainText
                font.pixelSize: 12
                color: grid.themeModel ? grid.themeModel.colorText : "#111111"
                wrapMode: Text.WordWrap
            }
        }
    }
}
