// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "components"

DetailScrollPage {
    id: root
    objectName: "animeDetailRoot"
    themeModel: presentationModel
    attributionText: presentationModel ? presentationModel.attribution : ""

    // Warning banner for partial GraphQL responses (e.g. AniList)
    SectionCard {
        themeModel: presentationModel
        visible: presentationModel && presentationModel.viewData.warning && presentationModel.viewData.warning !== ""
        color: presentationModel ? presentationModel.colorAlternateBase : "#fff4e5"

        Label {
            Layout.fillWidth: true
            text: (presentationModel && presentationModel.viewData.warning) ? String(presentationModel.viewData.warning) : ""
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            font.bold: true
            color: presentationModel ? presentationModel.colorLink : "#b45309"
        }
    }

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
        title: qsTr("Synopsis")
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
        title: qsTr("Details")
        visible: presentationModel && presentationModel.viewData.facts && presentationModel.viewData.facts.length > 0

        KeyValueGrid {
            themeModel: presentationModel
            items: (presentationModel && presentationModel.viewData.facts) ? presentationModel.viewData.facts : []
        }
    }

    SectionCard {
        themeModel: presentationModel
        title: qsTr("Classifications")
        visible: presentationModel && presentationModel.viewData.tagGroups && presentationModel.viewData.tagGroups.length > 0

        TagChipFlow {
            themeModel: presentationModel
            groups: (presentationModel && presentationModel.viewData.tagGroups) ? presentationModel.viewData.tagGroups : []
        }
    }

    ExternalLinksCard {
        themeModel: presentationModel
        links: presentationModel ? presentationModel.externalLinks : []
    }
}
