// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "components"

DetailScrollPage {
    id: root
    objectName: "screenMediaRoot"
    themeModel: presentationModel
    attributionText: presentationModel ? presentationModel.attribution : ""

    RowLayout {
        Layout.fillWidth: true
        spacing: 12

        ArtworkFrame {
            themeModel: presentationModel
            blockedLabel: qsTr("Poster blocked for privacy")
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
                font.italic: true
                wrapMode: Text.WordWrap
                color: presentationModel ? presentationModel.colorMutedText : "#555555"
            }

            BadgeFlow {
                themeModel: presentationModel
                items: (presentationModel && presentationModel.viewData.badges) ? presentationModel.viewData.badges : []
            }

            RatingRow {
                themeModel: presentationModel
                items: (presentationModel && presentationModel.viewData.metrics) ? presentationModel.viewData.metrics : []
            }
        }
    }

    SectionCard {
        themeModel: presentationModel
        title: qsTr("Overview")
        visible: presentationModel && presentationModel.description !== ""

        Label {
            Layout.fillWidth: true
            text: presentationModel ? presentationModel.description : ""
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            color: presentationModel ? presentationModel.colorText : "#111111"
        }
    }

    SectionCard {
        themeModel: presentationModel
        title: qsTr("Credits & Details")
        visible: presentationModel && presentationModel.viewData.facts && presentationModel.viewData.facts.length > 0

        KeyValueGrid {
            themeModel: presentationModel
            items: (presentationModel && presentationModel.viewData.facts) ? presentationModel.viewData.facts : []
        }
    }

    SectionCard {
        themeModel: presentationModel
        title: qsTr("Genres")
        visible: presentationModel && presentationModel.viewData.genres && presentationModel.viewData.genres.length > 0

        TagChipFlow {
            themeModel: presentationModel
            items: (presentationModel && presentationModel.viewData.genres) ? presentationModel.viewData.genres : []
        }
    }

    ExternalLinksCard {
        themeModel: presentationModel
        links: presentationModel ? presentationModel.externalLinks : []
    }
}
