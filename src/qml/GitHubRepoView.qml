// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "components"

DetailScrollPage {
    id: root
    objectName: "githubRepoRoot"
    themeModel: presentationModel
    attributionText: presentationModel ? presentationModel.attribution : ""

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

    RatingRow {
        themeModel: presentationModel
        items: (presentationModel && presentationModel.viewData.metrics) ? presentationModel.viewData.metrics : []
    }

    SectionCard {
        themeModel: presentationModel
        title: qsTr("Description")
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
        title: qsTr("Repository Info")
        visible: presentationModel && presentationModel.viewData.facts && presentationModel.viewData.facts.length > 0

        KeyValueGrid {
            themeModel: presentationModel
            items: (presentationModel && presentationModel.viewData.facts) ? presentationModel.viewData.facts : []
        }
    }

    SectionCard {
        themeModel: presentationModel
        title: qsTr("Topics")
        visible: presentationModel && presentationModel.viewData.topics && presentationModel.viewData.topics.length > 0

        TagChipFlow {
            themeModel: presentationModel
            items: (presentationModel && presentationModel.viewData.topics) ? presentationModel.viewData.topics : []
        }
    }

    ExternalLinksCard {
        themeModel: presentationModel
        links: presentationModel ? presentationModel.externalLinks : []
    }
}
