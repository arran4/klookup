// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    property var themeModel: null
    property var groups: []
    property var items: []

    Layout.fillWidth: true
    spacing: 8
    visible: (root.groups && root.groups.length > 0) || (root.items && root.items.length > 0)

    Repeater {
        model: root.groups ? root.groups : []
        delegate: ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            visible: modelData.tags && modelData.tags.length > 0

            Label {
                Layout.fillWidth: true
                text: String(modelData.category || "") + " (" + (modelData.tags ? modelData.tags.length : 0) + ")"
                textFormat: Text.PlainText
                font.bold: true
                font.pixelSize: 12
                color: root.themeModel ? root.themeModel.colorMutedText : "#555555"
            }

            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: modelData.tags ? modelData.tags : []
                    delegate: Rectangle {
                        radius: 4
                        color: root.themeModel ? root.themeModel.colorAlternateBase : "#efefef"
                        border.color: root.themeModel ? root.themeModel.colorMid : "#aaaaaa"
                        border.width: 1
                        implicitWidth: Math.min(root.width > 0 ? root.width : 600, chipLbl.implicitWidth + 14)
                        implicitHeight: chipLbl.implicitHeight + 6
                        Label {
                            id: chipLbl
                            anchors.centerIn: parent
                            width: Math.min(implicitWidth, parent.width - 10)
                            text: String(modelData || "")
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            font.pixelSize: 11
                            color: root.themeModel ? root.themeModel.colorText : "#111111"
                        }
                    }
                }
            }
        }
    }

    Flow {
        Layout.fillWidth: true
        spacing: 6
        visible: root.items && root.items.length > 0

        Repeater {
            model: root.items ? root.items : []
            delegate: Rectangle {
                radius: 4
                color: root.themeModel ? root.themeModel.colorAlternateBase : "#efefef"
                border.color: root.themeModel ? root.themeModel.colorMid : "#aaaaaa"
                border.width: 1
                implicitWidth: Math.min(root.width > 0 ? root.width : 600, flatLbl.implicitWidth + 14)
                implicitHeight: flatLbl.implicitHeight + 6
                Label {
                    id: flatLbl
                    anchors.centerIn: parent
                    width: Math.min(implicitWidth, parent.width - 10)
                    text: String(modelData || "")
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.pixelSize: 11
                    color: root.themeModel ? root.themeModel.colorText : "#111111"
                }
            }
        }
    }
}
