// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Privacy-first click-to-load artwork container shared across all QML detail views.
Rectangle {
    id: frame
    property var themeModel: null
    property string artworkState: themeModel ? themeModel.artworkState : "none"
    property string artworkSource: themeModel ? themeModel.artworkSource : ""
    property string artworkError: themeModel ? themeModel.artworkError : ""
    property int frameWidth: 112
    property int frameHeight: 158
    property string blockedLabel: qsTr("Artwork blocked for privacy")
    property string loadingLabel: qsTr("Loading artwork…")
    property string loadButtonText: qsTr("Load artwork")
    property string retryButtonText: qsTr("Retry")
    property bool showClearButton: false
    property string loadButtonObjectName: "loadArtworkButton"
    property string clearButtonObjectName: "clearArtworkButton"

    Layout.preferredWidth: frame.frameWidth
    Layout.preferredHeight: frame.frameHeight
    Layout.alignment: Qt.AlignTop
    radius: 6
    color: frame.themeModel ? frame.themeModel.colorAlternateBase : "#f0f0f0"
    border.color: frame.themeModel ? frame.themeModel.colorMid : "#bbbbbb"
    border.width: 1
    visible: frame.artworkState !== "none"

    Image {
        anchors.fill: parent
        anchors.margins: 2
        fillMode: Image.PreserveAspectFit
        source: frame.artworkSource
        visible: frame.artworkState === "loaded" && frame.artworkSource !== ""
        asynchronous: false
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 6
        visible: frame.artworkState !== "loaded"

        Label {
            Layout.fillWidth: true
            text: {
                if (frame.artworkState === "loading")
                    return frame.loadingLabel;
                if (frame.artworkState === "error")
                    return frame.artworkError;
                return frame.blockedLabel;
            }
            textFormat: Text.PlainText
            color: frame.themeModel ? frame.themeModel.colorMutedText : "#666666"
            font.pixelSize: 11
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
        }

        ThemedButton {
            objectName: frame.loadButtonObjectName
            themeModel: frame.themeModel
            Layout.alignment: Qt.AlignHCenter
            text: frame.artworkState === "error" ? frame.retryButtonText : frame.loadButtonText
            visible: frame.artworkState === "hidden" || frame.artworkState === "error"
            onClicked: if (frame.themeModel) frame.themeModel.loadArtwork()
        }
    }

    ThemedButton {
        objectName: frame.clearButtonObjectName
        themeModel: frame.themeModel
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 4
        text: qsTr("Hide")
        visible: frame.showClearButton && frame.artworkState === "loaded"
        onClicked: if (frame.themeModel) frame.themeModel.clearArtwork()
    }
}
