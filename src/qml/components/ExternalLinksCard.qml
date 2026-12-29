// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SectionCard {
    id: card
    property var links: []
    title: qsTr("External Links")
    visible: card.links && card.links.length > 0

    Flow {
        Layout.fillWidth: true
        spacing: 6

        Repeater {
            model: card.links ? card.links : []
            delegate: ThemedButton {
                themeModel: card.themeModel
                text: (modelData.language && String(modelData.language) !== "")
                      ? (String(modelData.label || modelData.url) + " [" + String(modelData.language) + "]")
                      : String(modelData.label || modelData.url)
                onClicked: if (card.themeModel) card.themeModel.openSafeLink(String(modelData.url || ""))
            }
        }
    }
}
