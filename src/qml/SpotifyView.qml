// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "components"

DetailScrollPage {
    id: root
    objectName: "spotifyRoot"
    themeModel: presentationModel
    attributionText: presentationModel ? presentationModel.attribution : ""

    RowLayout {
        Layout.fillWidth: true
        spacing: 12

        ArtworkFrame {
            themeModel: presentationModel
            frameWidth: 128
            frameHeight: 128
            blockedLabel: qsTr("Spotify artwork blocked for privacy")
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
        title: qsTr("Overview")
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

    SectionCard {
        themeModel: presentationModel
        title: qsTr("Tracks (%1)").arg(presentationModel && presentationModel.viewData.tracks ? presentationModel.viewData.tracks.length : 0)
        collapsible: true
        expanded: false
        visible: presentationModel && presentationModel.viewData.tracks && presentationModel.viewData.tracks.length > 0

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 3
            Repeater {
                model: (presentationModel && presentationModel.viewData.tracks) ? presentationModel.viewData.tracks : []
                delegate: Label {
                    Layout.fillWidth: true
                    text: String(modelData || "")
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                    color: presentationModel ? presentationModel.colorText : "#111111"
                    font.pixelSize: 12
                }
            }
        }
    }

    ExternalLinksCard {
        themeModel: presentationModel
        links: presentationModel ? presentationModel.externalLinks : []
    }
}
