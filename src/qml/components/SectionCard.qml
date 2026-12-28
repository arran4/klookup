// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: card
    property var themeModel: null
    property string title: ""
    property bool collapsible: false
    property bool expanded: true
    property int innerPadding: 10
    default property alias body: bodyCol.data

    Layout.fillWidth: true
    color: card.themeModel ? card.themeModel.colorBase : "#ffffff"
    border.color: card.themeModel ? card.themeModel.colorMid : "#cccccc"
    border.width: 1
    radius: 6
    implicitHeight: outerCol.implicitHeight + card.innerPadding * 2

    ColumnLayout {
        id: outerCol
        anchors.fill: parent
        anchors.margins: card.innerPadding
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            visible: card.title !== "" || card.collapsible
            spacing: 8

            Label {
                Layout.fillWidth: true
                text: card.title
                textFormat: Text.PlainText
                font.bold: true
                color: card.themeModel ? card.themeModel.colorText : "#111111"
                wrapMode: Text.WordWrap
            }

            ThemedButton {
                themeModel: card.themeModel
                visible: card.collapsible
                text: card.expanded ? qsTr("Hide") : qsTr("Show")
                onClicked: card.expanded = !card.expanded
            }
        }

        ColumnLayout {
            id: bodyCol
            Layout.fillWidth: true
            visible: !card.collapsible || card.expanded
            spacing: 6
        }
    }
}
