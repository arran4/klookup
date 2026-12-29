// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "components"

DetailScrollPage {
    id: root
    objectName: "songSuggestionRoot"
    themeModel: presentationModel
    attributionText: presentationModel ? presentationModel.attribution : ""

    RowLayout {
        Layout.fillWidth: true
        spacing: 12

        ArtworkFrame {
            themeModel: presentationModel
            frameWidth: 116
            frameHeight: 116
            blockedLabel: qsTr("Album cover blocked for privacy")
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            Label {
                Layout.fillWidth: true
                text: presentationModel ? presentationModel.title : ""
                textFormat: Text.PlainText
                font.bold: true
                font.pixelSize: 18
                wrapMode: Text.WordWrap
                color: presentationModel ? presentationModel.colorText : "#111111"
            }

            Label {
                Layout.fillWidth: true
                visible: presentationModel && presentationModel.subtitle !== ""
                text: presentationModel ? presentationModel.subtitle : ""
                textFormat: Text.PlainText
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                color: presentationModel ? presentationModel.colorMutedText : "#555555"
            }

            BadgeFlow {
                themeModel: presentationModel
                items: (presentationModel && presentationModel.viewData.badges) ? presentationModel.viewData.badges : []
            }
        }
    }

    SectionCard {
        themeModel: presentationModel
        title: qsTr("Track Details")
        visible: presentationModel && presentationModel.viewData.facts && presentationModel.viewData.facts.length > 0

        KeyValueGrid {
            themeModel: presentationModel
            items: (presentationModel && presentationModel.viewData.facts) ? presentationModel.viewData.facts : []
        }
    }

    ExternalLinksCard {
        themeModel: presentationModel
        links: presentationModel ? presentationModel.externalLinks : []
    }
}
