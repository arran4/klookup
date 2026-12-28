// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "components"

// Host-controlled QML detail surface for MangaBaka (#206, #230).
// Executed exclusively from compiled application Qt resources (qrc:/),
// consuming validated properties and safe invokables from MangaBakaExperimentalModel.
DetailScrollPage {
    id: root
    objectName: "mangaBakaExperimentalRoot"
    themeModel: mangaModel
    sectionSpacing: mangaModel && mangaModel.compactLayout ? 8 : 12
    contentColumnItem.objectName: "mangaBakaDetailColumn"

    // 1. Header: Canonical/Preferred Title, Original Title, Artwork & Visit Source
    RowLayout {
        Layout.fillWidth: true
        spacing: 12

        // Click-to-load remote cover artwork placeholder / frame (#146)
        ArtworkFrame {
            themeModel: mangaModel
            blockedLabel: qsTr("Cover image blocked for privacy")
            loadingLabel: qsTr("Loading cover…")
            retryButtonText: qsTr("Retry artwork")
        }

        ColumnLayout {
            Layout.fillWidth: true
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Label {
                        objectName: "experimentalBadge"
                        text: qsTr("EXPERIMENTAL")
                        font.pixelSize: 10
                        font.bold: true
                        padding: 4
                        color: mangaModel ? mangaModel.colorHighlightedText : "#ffffff"
                        background: Rectangle {
                            radius: 4
                            color: mangaModel ? mangaModel.colorHighlight : "#3584e4"
                        }
                    }

                    Label {
                        objectName: "formatTypeLabel"
                        text: mangaModel ? mangaModel.formatLabel : ""
                        font.pixelSize: 12
                        font.bold: true
                        color: mangaModel ? mangaModel.colorMutedText : "#666666"
                        visible: text !== ""
                    }

                    Item { Layout.fillWidth: true }

                    ThemedButton {
                        themeModel: mangaModel
                        objectName: "visitSourceButton"
                        text: qsTr("Visit source")
                        visible: mangaModel && mangaModel.canonicalUrl !== ""
                        onClicked: mangaModel.openCanonicalSource()
                    }

                    ThemedButton {
                        themeModel: mangaModel
                        objectName: "viewRawDataButton"
                        text: qsTr("View raw data")
                        visible: mangaModel && mangaModel.hasRawSources
                        onClicked: mangaModel.openRawData()
                    }
                }

                Label {
                    objectName: "preferredTitleLabel"
                    Layout.fillWidth: true
                    text: mangaModel ? mangaModel.preferredTitle : ""
                    textFormat: Text.PlainText
                    color: mangaModel ? mangaModel.colorText : "#111111"
                    font.pixelSize: 19
                    font.bold: true
                    wrapMode: Text.WordWrap
                }

                Label {
                    objectName: "originalTitleLabel"
                    Layout.fillWidth: true
                    text: mangaModel && mangaModel.originalTitle !== ""
                          ? (mangaModel.originalLanguage !== ""
                             ? mangaModel.originalTitle + "  [" + mangaModel.originalLanguage + "]"
                             : mangaModel.originalTitle)
                          : ""
                    textFormat: Text.PlainText
                    color: mangaModel ? mangaModel.colorMutedText : "#555555"
                    font.pixelSize: 13
                    font.italic: true
                    wrapMode: Text.WordWrap
                    visible: text !== ""
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 6

                    Repeater {
                        model: {
                            if (!mangaModel) return [];
                            var list = [];
                            if (mangaModel.ratingText !== "")
                                list.push(mangaModel.ratingCount > 0
                                    ? qsTr("Rating %1 (%2 votes)").arg(mangaModel.ratingText).arg(mangaModel.ratingCount)
                                    : qsTr("Rating %1").arg(mangaModel.ratingText));
                            if (mangaModel.status !== "") list.push(mangaModel.status);
                            if (mangaModel.publishedText !== "") list.push(mangaModel.publishedText);
                            else if (mangaModel.yearText !== "") list.push(mangaModel.yearText);
                            if (mangaModel.contentRating !== "") list.push(qsTr("Content: %1").arg(mangaModel.contentRating));
                            if (mangaModel.volumeChapterText !== "") list.push(mangaModel.volumeChapterText);
                            if (mangaModel.licensingText !== "") list.push(mangaModel.licensingText);
                            return list;
                        }
                        delegate: Rectangle {
                            radius: 4
                            color: mangaModel ? mangaModel.colorAlternateBase : "#eeeeee"
                            border.color: mangaModel ? mangaModel.colorMid : "#cccccc"
                            border.width: 1
                            implicitWidth: badgeLbl.implicitWidth + 12
                            implicitHeight: badgeLbl.implicitHeight + 6
                            Label {
                                id: badgeLbl
                                anchors.centerIn: parent
                                text: modelData
                                textFormat: Text.PlainText
                                color: mangaModel ? mangaModel.colorText : "#111111"
                                font.pixelSize: 11
                            }
                        }
                    }
                }

                // Expandable titles toggle & hide artwork (#135, #145, #146)
                RowLayout {
                    visible: mangaModel && (mangaModel.hasMoreTitles || mangaModel.artworkState === "loaded")
                    spacing: 8
                    ThemedButton {
                        themeModel: mangaModel
                        objectName: "moreTitlesButton"
                        visible: mangaModel && mangaModel.hasMoreTitles
                        text: mangaModel && mangaModel.expandAlternateTitles
                              ? qsTr("Hide alternate titles")
                              : qsTr("More titles… (%1)").arg(mangaModel ? mangaModel.allTitles.length : 0)
                        onClicked: mangaModel.expandAlternateTitles = !mangaModel.expandAlternateTitles
                    }
                    ThemedButton {
                        themeModel: mangaModel
                        objectName: "clearArtworkButton"
                        text: qsTr("Hide artwork")
                        visible: mangaModel && mangaModel.artworkState === "loaded"
                        onClicked: mangaModel.clearArtwork()
                    }
                }
            }
        }

        // Expandable Alternate Titles Card (#135)
        Rectangle {
            objectName: "alternateTitlesBox"
            Layout.fillWidth: true
            visible: mangaModel && mangaModel.expandAlternateTitles && mangaModel.allTitles.length > 0
            color: mangaModel ? mangaModel.colorBase : "#ffffff"
            border.color: mangaModel ? mangaModel.colorMid : "#cccccc"
            border.width: 1
            radius: 6
            implicitHeight: altTitlesCol.implicitHeight + 16

            ColumnLayout {
                id: altTitlesCol
                anchors.fill: parent
                anchors.margins: 8
                spacing: 4
                Label {
                    text: qsTr("All Known Titles")
                    font.bold: true
                    color: mangaModel ? mangaModel.colorText : "#111111"
                }
                Repeater {
                    model: mangaModel ? mangaModel.allTitles : []
                    delegate: Label {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        color: mangaModel ? mangaModel.colorText : "#111111"
                        wrapMode: Text.WordWrap
                        text: {
                            var s = "[" + modelData.language + "] " + modelData.title;
                            if (modelData.isPrimary) s += " (primary)";
                            if (modelData.isOriginal) s += " (original)";
                            if (modelData.traitsText) s += " — " + modelData.traitsText;
                            return s;
                        }
                    }
                }
            }
        }

        // 2. Plain-Text Synopsis Card
        Rectangle {
            Layout.fillWidth: true
            visible: mangaModel && mangaModel.synopsis !== ""
            color: mangaModel ? mangaModel.colorBase : "#ffffff"
            border.color: mangaModel ? mangaModel.colorMid : "#cccccc"
            border.width: 1
            radius: 6
            implicitHeight: synCol.implicitHeight + 16

            ColumnLayout {
                id: synCol
                anchors.fill: parent
                anchors.margins: 8
                spacing: 4
                Label {
                    text: qsTr("Synopsis")
                    font.bold: true
                    color: mangaModel ? mangaModel.colorText : "#111111"
                }
                Label {
                    objectName: "synopsisLabel"
                    Layout.fillWidth: true
                    text: mangaModel ? mangaModel.synopsis : ""
                    textFormat: Text.PlainText
                    color: mangaModel ? mangaModel.colorText : "#111111"
                    wrapMode: Text.WordWrap
                }
            }
        }

        // 3. Creators, Publishers & Upstream Source Ratings
        Rectangle {
            Layout.fillWidth: true
            visible: mangaModel && (mangaModel.authors.length > 0 || mangaModel.artists.length > 0 ||
                                    mangaModel.publishers.length > 0 || mangaModel.sourceRatings.length > 0)
            color: mangaModel ? mangaModel.colorBase : "#ffffff"
            border.color: mangaModel ? mangaModel.colorMid : "#cccccc"
            border.width: 1
            radius: 6
            implicitHeight: metaCol.implicitHeight + 16

            ColumnLayout {
                id: metaCol
                anchors.fill: parent
                anchors.margins: 8
                spacing: 4

                Label {
                    text: qsTr("Publishing & Source Ratings")
                    font.bold: true
                    color: mangaModel ? mangaModel.colorText : "#111111"
                }
                Label {
                    Layout.fillWidth: true
                    visible: mangaModel && mangaModel.authors.length > 0
                    text: qsTr("Authors: %1").arg(mangaModel ? mangaModel.authors.join(", ") : "")
                    textFormat: Text.PlainText
                    color: mangaModel ? mangaModel.colorText : "#111111"
                    wrapMode: Text.WordWrap
                }
                Label {
                    Layout.fillWidth: true
                    visible: mangaModel && mangaModel.artists.length > 0
                    text: qsTr("Artists: %1").arg(mangaModel ? mangaModel.artists.join(", ") : "")
                    textFormat: Text.PlainText
                    color: mangaModel ? mangaModel.colorText : "#111111"
                    wrapMode: Text.WordWrap
                }
                Label {
                    Layout.fillWidth: true
                    visible: mangaModel && mangaModel.publishers.length > 0
                    text: {
                        if (!mangaModel) return "";
                        var items = [];
                        for (var i = 0; i < mangaModel.publishers.length; ++i) {
                            var p = mangaModel.publishers[i];
                            items.push(p.language ? (p.name + " [" + p.language + "]") : p.name);
                        }
                        return qsTr("Publishers: %1").arg(items.join(", "));
                    }
                    textFormat: Text.PlainText
                    color: mangaModel ? mangaModel.colorText : "#111111"
                    wrapMode: Text.WordWrap
                }
                Label {
                    objectName: "sourceRatingsLabel"
                    Layout.fillWidth: true
                    visible: mangaModel && mangaModel.sourceRatings.length > 0
                    text: {
                        if (!mangaModel) return "";
                        var parts = [];
                        for (var i = 0; i < mangaModel.sourceRatings.length; ++i) {
                            var s = mangaModel.sourceRatings[i];
                            parts.push(s.rating ? (s.source + ": " + s.rating) : (s.source + " (#" + s.id + ")"));
                        }
                        return qsTr("Upstream sources: %1").arg(parts.join(" · "));
                    }
                    textFormat: Text.PlainText
                    color: mangaModel ? mangaModel.colorText : "#111111"
                    wrapMode: Text.WordWrap
                }
            }
        }

        // 4. Hierarchical Weighted Tags, Explicit/Implied Filters & Spoiler Reveal (#135)
        Rectangle {
            objectName: "tagsCard"
            Layout.fillWidth: true
            visible: mangaModel && mangaModel.totalTagCount > 0
            color: mangaModel ? mangaModel.colorBase : "#ffffff"
            border.color: mangaModel ? mangaModel.colorMid : "#cccccc"
            border.width: 1
            radius: 6
            implicitHeight: tagCol.implicitHeight + 16

            ColumnLayout {
                id: tagCol
                anchors.fill: parent
                anchors.margins: 8
                spacing: 8

                Flow {
                    Layout.fillWidth: true
                    spacing: 6

                    Label {
                        objectName: "tagsSummaryLabel"
                        text: qsTr("Tags (showing %1 of %2)")
                                  .arg(mangaModel ? mangaModel.visibleTagCount : 0)
                                  .arg(mangaModel ? mangaModel.totalTagCount : 0)
                        font.bold: true
                        color: mangaModel ? mangaModel.colorText : "#111111"
                        height: 28
                        verticalAlignment: Text.AlignVCenter
                    }

                    ThemedButton {
                        themeModel: mangaModel
                        objectName: "weightFilter_core"
                        checkedHighlight: mangaModel && mangaModel.minimumTagWeight === "core"
                        text: qsTr("Core")
                        onClicked: mangaModel.minimumTagWeight = "core"
                    }
                    ThemedButton {
                        themeModel: mangaModel
                        objectName: "weightFilter_defining"
                        checkedHighlight: mangaModel && mangaModel.minimumTagWeight === "defining"
                        text: qsTr("Defining+")
                        onClicked: mangaModel.minimumTagWeight = "defining"
                    }
                    ThemedButton {
                        themeModel: mangaModel
                        objectName: "weightFilter_recurrent"
                        checkedHighlight: mangaModel && mangaModel.minimumTagWeight === "recurrent"
                        text: qsTr("Recurrent+")
                        onClicked: mangaModel.minimumTagWeight = "recurrent"
                    }
                    ThemedButton {
                        themeModel: mangaModel
                        objectName: "weightFilter_incidental"
                        checkedHighlight: mangaModel && mangaModel.minimumTagWeight === "incidental"
                        text: qsTr("Incidental+")
                        onClicked: mangaModel.minimumTagWeight = "incidental"
                    }
                    ThemedButton {
                        themeModel: mangaModel
                        objectName: "weightFilter_all"
                        checkedHighlight: mangaModel && mangaModel.minimumTagWeight === "all"
                        text: qsTr("All")
                        onClicked: mangaModel.minimumTagWeight = "all"
                    }
                    ThemedButton {
                        themeModel: mangaModel
                        objectName: "includeUnweightedButton"
                        visible: mangaModel && mangaModel.unweightedTagCount > 0
                        checkedHighlight: mangaModel && mangaModel.includeUnweightedTags
                        text: {
                            if (!mangaModel) return "";
                            return mangaModel.includeUnweightedTags
                                   ? qsTr("Unweighted (%1) ✓").arg(mangaModel.unweightedTagCount)
                                   : qsTr("Unweighted (%1)").arg(mangaModel.unweightedTagCount);
                        }
                        onClicked: mangaModel.includeUnweightedTags = !mangaModel.includeUnweightedTags
                    }
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 6

                    TextField {
                        id: tagFilterInput
                        objectName: "tagFilterInput"
                        width: Math.min(260, Math.max(150, tagCol.width * 0.35))
                        placeholderText: qsTr("Filter visible tags…")
                        color: mangaModel ? mangaModel.colorText : "#111111"
                        placeholderTextColor: mangaModel ? mangaModel.colorMutedText : "#666666"
                        background: Rectangle {
                            radius: 4
                            color: mangaModel ? mangaModel.colorBase : "#ffffff"
                            border.color: parent.activeFocus
                                          ? (mangaModel ? mangaModel.colorHighlight : "#3584e4")
                                          : (mangaModel ? mangaModel.colorMid : "#999999")
                            border.width: 1
                        }
                        text: mangaModel ? mangaModel.tagFilterText : ""
                        onTextChanged: if (mangaModel) mangaModel.tagFilterText = text
                    }
                    ThemedButton {
                        themeModel: mangaModel
                        objectName: "clearTagFilterButton"
                        visible: tagFilterInput.text !== ""
                        text: qsTr("Clear")
                        onClicked: tagFilterInput.text = ""
                    }
                    ThemedButton {
                        themeModel: mangaModel
                        objectName: "genresFilterButton"
                        checkedHighlight: mangaModel && mangaModel.tagFilterMode === "genres"
                        text: mangaModel && mangaModel.tagFilterMode === "genres" ? qsTr("Genres ✓") : qsTr("Genres")
                        onClicked: mangaModel.tagFilterMode = (mangaModel.tagFilterMode === "genres" ? "all" : "genres")
                    }
                    ThemedButton {
                        themeModel: mangaModel
                        objectName: "explicitFilterButton"
                        checkedHighlight: mangaModel && mangaModel.tagFilterMode === "explicit"
                        text: mangaModel && mangaModel.tagFilterMode === "explicit" ? qsTr("Explicit ✓") : qsTr("Explicit")
                        onClicked: mangaModel.tagFilterMode = (mangaModel.tagFilterMode === "explicit" ? "all" : "explicit")
                    }
                    ThemedButton {
                        themeModel: mangaModel
                        objectName: "toggleImpliedTagsButton"
                        visible: mangaModel && (mangaModel.totalImpliedCount > 0 || mangaModel.showImpliedTags)
                        checkedHighlight: mangaModel && mangaModel.showImpliedTags
                        text: {
                            if (!mangaModel) return "";
                            if (mangaModel.showImpliedTags) return qsTr("Implied ✓");
                            if (mangaModel.hiddenImpliedCount > 0)
                                return qsTr("Show implied (+%1)").arg(mangaModel.hiddenImpliedCount);
                            return qsTr("Implied off (%1 at All)").arg(mangaModel.totalImpliedCount);
                        }
                        onClicked: mangaModel.showImpliedTags = !mangaModel.showImpliedTags
                    }
                    ThemedButton {
                        themeModel: mangaModel
                        objectName: "toggleSpoilersButton"
                        visible: mangaModel && mangaModel.spoilerTagCount > 0
                        checkedHighlight: mangaModel && mangaModel.revealSpoilers
                        text: mangaModel && mangaModel.revealSpoilers
                              ? qsTr("Mask spoilers")
                              : qsTr("Reveal spoilers (%1)").arg(mangaModel ? mangaModel.spoilerTagCount : 0)
                        onClicked: mangaModel.revealSpoilers = !mangaModel.revealSpoilers
                    }
                }

                // Grouped hierarchical tags (Genres + sorted taxonomy categories)
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    visible: mangaModel && mangaModel.visibleTagGroups.length > 0

                    Repeater {
                        model: mangaModel ? mangaModel.visibleTagGroups : []
                        delegate: ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4

                            Label {
                                Layout.fillWidth: true
                                text: modelData.category + " (" + modelData.count + ")"
                                textFormat: Text.PlainText
                                font.bold: true
                                font.pixelSize: 12
                                color: mangaModel ? mangaModel.colorMutedText : "#555555"
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 6

                                Repeater {
                                    model: modelData.tags
                                    delegate: Rectangle {
                                        id: tagChip
                                        property bool isSpoilerMasked: modelData.isSpoiler && !modelData.isRevealed
                                        property bool isImplied: !modelData.isExplicit
                                        property bool isSelected: mangaModel && mangaModel.selectedTagIndex === modelData.index
                                        activeFocusOnTab: true
                                        radius: 4
                                        color: {
                                            if (isSelected)
                                                return mangaModel ? mangaModel.colorHighlight : "#3584e4";
                                            if (isSpoilerMasked)
                                                return mangaModel ? mangaModel.colorAlternateBase : "#dddddd";
                                            if (tagMouse.containsMouse || activeFocus)
                                                return mangaModel ? mangaModel.colorHighlight : "#3584e4";
                                            return modelData.isGenre
                                                ? (mangaModel ? mangaModel.colorButton : "#e4e4e4")
                                                : (mangaModel ? mangaModel.colorAlternateBase : "#efefef");
                                        }
                                        border.color: {
                                            if (isSelected)
                                                return mangaModel ? mangaModel.colorHighlight : "#3584e4";
                                            if (isImplied && !isSpoilerMasked)
                                                return mangaModel ? mangaModel.colorLink : "#1c71d8";
                                            return mangaModel ? mangaModel.colorMid : "#aaaaaa";
                                        }
                                        border.width: 1
                                        implicitWidth: Math.min(tagCol.width, chipRow.implicitWidth + 14)
                                        implicitHeight: chipRow.implicitHeight + 8

                                        RowLayout {
                                            id: chipRow
                                            anchors.centerIn: parent
                                            spacing: 4

                                            Label {
                                                visible: !tagChip.isSpoilerMasked && modelData.subPath !== ""
                                                text: modelData.subPath + " ›"
                                                textFormat: Text.PlainText
                                                font.pixelSize: 10
                                                color: (tagChip.isSelected || tagMouse.containsMouse || tagChip.activeFocus)
                                                       ? (mangaModel ? mangaModel.colorHighlightedText : "#ffffff")
                                                       : (mangaModel ? mangaModel.colorMutedText : "#666666")
                                            }
                                            Label {
                                                text: modelData.displayText
                                                textFormat: Text.PlainText
                                                font.pixelSize: 11
                                                font.bold: !tagChip.isSpoilerMasked && modelData.weightRank === 5
                                                font.italic: (!modelData.isExplicit && !tagChip.isSpoilerMasked) || tagChip.isSpoilerMasked
                                                color: ((!tagChip.isSpoilerMasked && (tagMouse.containsMouse || tagChip.activeFocus)) || tagChip.isSelected)
                                                       ? (mangaModel ? mangaModel.colorHighlightedText : "#ffffff")
                                                       : (mangaModel ? mangaModel.colorText : "#111111")
                                            }
                                            Label {
                                                visible: !tagChip.isSpoilerMasked && modelData.weightDisplay !== ""
                                                text: "[" + modelData.weightDisplay + (!modelData.isExplicit ? "·implied" : "") + "]"
                                                textFormat: Text.PlainText
                                                font.pixelSize: 10
                                                color: (tagChip.isSelected || tagMouse.containsMouse || tagChip.activeFocus)
                                                       ? (mangaModel ? mangaModel.colorHighlightedText : "#ffffff")
                                                       : (mangaModel ? mangaModel.colorMutedText : "#666666")
                                            }
                                            Label {
                                                visible: !tagChip.isSpoilerMasked && modelData.isContentAdvisory
                                                text: "⚠ " + modelData.contentRating
                                                textFormat: Text.PlainText
                                                font.pixelSize: 10
                                                font.bold: true
                                                color: (tagChip.isSelected || tagMouse.containsMouse || tagChip.activeFocus)
                                                       ? (mangaModel ? mangaModel.colorHighlightedText : "#ffffff")
                                                       : (mangaModel ? mangaModel.colorLink : "#c01c28")
                                            }
                                        }

                                        Keys.onSpacePressed: {
                                            if (mangaModel) {
                                                if (modelData.isSpoiler && (!modelData.isRevealed || !mangaModel.revealSpoilers))
                                                    mangaModel.toggleSpoilerTag(modelData.index);
                                                mangaModel.selectTag(modelData.index);
                                            }
                                        }
                                        Keys.onReturnPressed: {
                                            if (mangaModel) {
                                                if (modelData.isSpoiler && (!modelData.isRevealed || !mangaModel.revealSpoilers))
                                                    mangaModel.toggleSpoilerTag(modelData.index);
                                                mangaModel.selectTag(modelData.index);
                                            }
                                        }

                                        MouseArea {
                                            id: tagMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: {
                                                if (mangaModel) {
                                                    if (modelData.isSpoiler && !modelData.isRevealed)
                                                        mangaModel.toggleSpoilerTag(modelData.index);
                                                    mangaModel.selectTag(modelData.index);
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Empty state / below-weight hint
                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    visible: mangaModel && mangaModel.totalTagCount > 0 && mangaModel.visibleTagGroups.length === 0

                    Label {
                        objectName: "emptyTagsHintLabel"
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        color: mangaModel ? mangaModel.colorMutedText : "#666666"
                        text: mangaModel && mangaModel.hiddenMatchesBelowWeightCount > 0
                              ? qsTr("%1 matching tag(s) exist below the current minimum weight threshold.")
                                    .arg(mangaModel.hiddenMatchesBelowWeightCount)
                              : qsTr("No tags match the current weight, implied, or text filters.")
                    }
                    ThemedButton {
                        themeModel: mangaModel
                        objectName: "showAllWeightsHintButton"
                        visible: mangaModel && mangaModel.hiddenMatchesBelowWeightCount > 0
                        text: qsTr("Show all weights")
                        onClicked: mangaModel.minimumTagWeight = "all"
                    }
                }

                // Selected Tag Detail Panel
                Rectangle {
                    objectName: "selectedTagPanel"
                    Layout.fillWidth: true
                    visible: mangaModel && mangaModel.selectedTagIndex >= 0
                    color: mangaModel ? mangaModel.colorAlternateBase : "#f0f0f0"
                    border.color: mangaModel ? mangaModel.colorMid : "#bbbbbb"
                    border.width: 1
                    radius: 4
                    implicitHeight: selectedTagCol.implicitHeight + 14

                    ColumnLayout {
                        id: selectedTagCol
                        anchors.fill: parent
                        anchors.margins: 7
                        spacing: 4

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Label {
                                objectName: "selectedTagNameLabel"
                                Layout.fillWidth: true
                                text: mangaModel ? mangaModel.selectedTagName : ""
                                textFormat: Text.PlainText
                                font.bold: true
                                color: mangaModel ? mangaModel.colorText : "#111111"
                                wrapMode: Text.WordWrap
                            }
                            ThemedButton {
                                themeModel: mangaModel
                                objectName: "filterByCategoryButton"
                                visible: mangaModel && mangaModel.selectedTagCategory !== "" &&
                                         (!mangaModel.selectedTagIsSpoiler || mangaModel.selectedTagIsRevealed)
                                text: qsTr("Filter category")
                                onClicked: mangaModel.filterByCategory(mangaModel.selectedTagCategory)
                            }
                            ThemedButton {
                                themeModel: mangaModel
                                objectName: "remaskSpoilerButton"
                                visible: mangaModel && mangaModel.selectedTagCanRemask
                                text: qsTr("Mask spoiler")
                                onClicked: mangaModel.toggleSpoilerTag(mangaModel.selectedTagIndex)
                            }
                            ThemedButton {
                                themeModel: mangaModel
                                objectName: "closeSelectedTagButton"
                                text: qsTr("Close")
                                onClicked: mangaModel.clearSelectedTag()
                            }
                        }

                        Label {
                            objectName: "selectedTagPathLabel"
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: mangaModel ? mangaModel.selectedTagPath : ""
                            textFormat: Text.PlainText
                            font.pixelSize: 11
                            color: mangaModel ? mangaModel.colorMutedText : "#666666"
                            wrapMode: Text.WordWrap
                        }

                        Label {
                            objectName: "selectedTagMetaLabel"
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: mangaModel ? mangaModel.selectedTagMetaLine : ""
                            textFormat: Text.PlainText
                            font.pixelSize: 11
                            color: mangaModel ? mangaModel.colorLink : "#1c71d8"
                            wrapMode: Text.WordWrap
                        }

                        Label {
                            objectName: "selectedTagDetails"
                            Layout.fillWidth: true
                            text: mangaModel ? mangaModel.selectedTagDescription : ""
                            textFormat: Text.PlainText
                            color: mangaModel ? mangaModel.colorText : "#111111"
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }
        }

        // 4b. External Links Card
        ExternalLinksCard {
            objectName: "externalLinksCard"
            themeModel: mangaModel
            links: mangaModel ? mangaModel.externalLinks : []
        }

        // 5. Per-Result & Default Display Preferences Bar (#144)
        Rectangle {
            Layout.fillWidth: true
            color: mangaModel ? mangaModel.colorAlternateBase : "#f0f0f0"
            border.color: mangaModel ? mangaModel.colorMid : "#bbbbbb"
            border.width: 1
            radius: 6
            implicitHeight: prefCol.implicitHeight + 16

            ColumnLayout {
                id: prefCol
                anchors.fill: parent
                anchors.margins: 8
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        text: qsTr("Display Preferences (#144)")
                        font.bold: true
                        color: mangaModel ? mangaModel.colorText : "#111111"
                    }
                    Label {
                        text: mangaModel ? mangaModel.preferenceScopeNote : ""
                        color: mangaModel ? mangaModel.colorMutedText : "#666666"
                        font.pixelSize: 11
                    }
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 6
                    ThemedButton {
                        themeModel: mangaModel
                        objectName: "prefSaveProviderButton"
                        text: qsTr("Save as MangaBaka default")
                        onClicked: mangaModel.saveAsProviderDefault()
                    }
                    ThemedButton {
                        themeModel: mangaModel
                        objectName: "prefSaveGlobalButton"
                        text: qsTr("Save as global default")
                        onClicked: mangaModel.saveAsGlobalDefault()
                    }
                    ThemedButton {
                        themeModel: mangaModel
                        objectName: "prefClearProviderDefaultButton"
                        text: qsTr("Clear provider default")
                        onClicked: mangaModel.clearProviderDefault()
                    }
                    ThemedButton {
                        themeModel: mangaModel
                        objectName: "prefResetButton"
                        text: qsTr("Reset overrides")
                        onClicked: mangaModel.resetPerResultOverrides()
                    }
                }

                Label {
                    objectName: "prefFeedbackLabel"
                    visible: mangaModel && mangaModel.statusFeedback !== ""
                    text: mangaModel ? mangaModel.statusFeedback : ""
                    textFormat: Text.PlainText
                    color: mangaModel ? mangaModel.colorLink : "#1c71d8"
                    font.pixelSize: 11
                }
            }
        }

        // Attribution footer
        Label {
            objectName: "mangaBakaAttributionFooter"
            Layout.fillWidth: true
            text: qsTr("Data provided by MangaBaka and upstream sources; third-party terms apply.")
            font.pixelSize: 11
            color: mangaModel ? mangaModel.colorMutedText : "#666666"
            wrapMode: Text.WordWrap
        }
}
