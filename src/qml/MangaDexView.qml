// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "components"

DetailScrollPage {
    id: root
    objectName: "mangaDexRoot"
    themeModel: presentationModel
    attributionText: presentationModel ? presentationModel.attribution : ""

    property bool showAltTitles: false
    property int selectedSynopsisIndex: 0

    RowLayout {
        Layout.fillWidth: true
        spacing: 12

        ArtworkFrame {
            themeModel: presentationModel
            blockedLabel: qsTr("MangaDex cover blocked for privacy")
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

            Label {
                Layout.fillWidth: true
                visible: presentationModel && presentationModel.viewData.creators && presentationModel.viewData.creators.length > 0
                text: (presentationModel && presentationModel.viewData.creators)
                      ? qsTr("Creators: %1").arg(presentationModel.viewData.creators.join(", "))
                      : ""
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: presentationModel ? presentationModel.colorMutedText : "#555555"
                font.pixelSize: 12
            }

            ThemedButton {
                objectName: "mangaDexAltTitlesToggle"
                themeModel: presentationModel
                visible: presentationModel && presentationModel.viewData.altTitles && presentationModel.viewData.altTitles.length > 1
                text: root.showAltTitles
                      ? qsTr("Hide alternate titles")
                      : qsTr("Alternate titles (%1)").arg(presentationModel && presentationModel.viewData.altTitles ? presentationModel.viewData.altTitles.length : 0)
                onClicked: root.showAltTitles = !root.showAltTitles
            }
        }
    }

    SectionCard {
        themeModel: presentationModel
        title: qsTr("Titles")
        visible: root.showAltTitles && presentationModel && presentationModel.viewData.altTitles && presentationModel.viewData.altTitles.length > 0

        KeyValueGrid {
            themeModel: presentationModel
            items: {
                if (!presentationModel || !presentationModel.viewData.altTitles) return [];
                var out = [];
                var list = presentationModel.viewData.altTitles;
                for (var i = 0; i < list.length; ++i)
                    out.push({label: list[i].lang, value: list[i].text});
                return out;
            }
        }
    }

    SectionCard {
        themeModel: presentationModel
        title: qsTr("Synopsis")
        visible: {
            if (!presentationModel) return false;
            var syns = presentationModel.viewData.synopses || [];
            return syns.length > 0 || presentationModel.description !== "";
        }

        Flow {
            Layout.fillWidth: true
            spacing: 6
            visible: presentationModel && presentationModel.viewData.synopses && presentationModel.viewData.synopses.length > 1

            Repeater {
                model: (presentationModel && presentationModel.viewData.synopses) ? presentationModel.viewData.synopses : []
                delegate: ThemedButton {
                    themeModel: presentationModel
                    checkedHighlight: root.selectedSynopsisIndex === index
                    text: String(modelData.lang || "")
                    onClicked: root.selectedSynopsisIndex = index
                }
            }
        }

        Label {
            Layout.fillWidth: true
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            color: presentationModel ? presentationModel.colorText : "#111111"
            text: {
                if (!presentationModel) return "";
                var syns = presentationModel.viewData.synopses || [];
                if (syns.length > 0) {
                    var idx = Math.min(root.selectedSynopsisIndex, syns.length - 1);
                    return String(syns[idx].text || "");
                }
                return presentationModel.description;
            }
        }
    }

    SectionCard {
        themeModel: presentationModel
        title: qsTr("Tags")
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
