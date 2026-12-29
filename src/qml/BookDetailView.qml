// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "components"

DetailScrollPage {
    id: root
    objectName: "bookDetailRoot"
    themeModel: presentationModel
    attributionText: presentationModel ? presentationModel.attribution : ""

    RowLayout {
        Layout.fillWidth: true
        spacing: 12

        ArtworkFrame {
            themeModel: presentationModel
            frameWidth: 108
            frameHeight: 160
            blockedLabel: qsTr("Book cover blocked for privacy")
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
        title: qsTr("Bibliographic Details")
        visible: presentationModel && presentationModel.viewData.facts && presentationModel.viewData.facts.length > 0

        KeyValueGrid {
            themeModel: presentationModel
            items: (presentationModel && presentationModel.viewData.facts) ? presentationModel.viewData.facts : []
        }
    }

    SectionCard {
        themeModel: presentationModel
        title: qsTr("Subjects")
        visible: presentationModel && presentationModel.viewData.subjects && presentationModel.viewData.subjects.length > 0

        TagChipFlow {
            themeModel: presentationModel
            items: (presentationModel && presentationModel.viewData.subjects) ? presentationModel.viewData.subjects : []
        }
    }

    ExternalLinksCard {
        themeModel: presentationModel
        links: presentationModel ? presentationModel.externalLinks : []
    }
}
