// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "components"

DetailScrollPage {
    id: root
    objectName: "dealPricingRoot"
    themeModel: presentationModel
    attributionText: presentationModel ? presentationModel.attribution : ""

    RowLayout {
        Layout.fillWidth: true
        spacing: 12

        ArtworkFrame {
            themeModel: presentationModel
            frameWidth: 140
            frameHeight: 80
            blockedLabel: qsTr("Game art blocked for privacy")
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

            BadgeFlow {
                themeModel: presentationModel
                items: (presentationModel && presentationModel.viewData.badges) ? presentationModel.viewData.badges : []
            }
        }
    }

    RatingRow {
        themeModel: presentationModel
        items: (presentationModel && presentationModel.viewData.metrics) ? presentationModel.viewData.metrics : []
    }

    SectionCard {
        themeModel: presentationModel
        title: qsTr("Deal Details")
        visible: presentationModel && presentationModel.viewData.facts && presentationModel.viewData.facts.length > 0

        KeyValueGrid {
            themeModel: presentationModel
            items: (presentationModel && presentationModel.viewData.facts) ? presentationModel.viewData.facts : []
        }
    }

    Label {
        Layout.fillWidth: true
        text: qsTr("All prices shown in US dollars (USD). Verify final checkout price on the store page.")
        textFormat: Text.PlainText
        font.pixelSize: 11
        color: presentationModel ? presentationModel.colorMutedText : "#666666"
        wrapMode: Text.WordWrap
    }

    ExternalLinksCard {
        themeModel: presentationModel
        links: presentationModel ? presentationModel.externalLinks : []
    }
}
