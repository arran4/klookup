// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Shared host-level vertical scrolling container for embedded QML detail views (#229).
// Ensures a single vertical scroll area with scrollbar dragging, wheel/touchpad,
// keyboard navigation, dynamic wrapping height, and host palette background.
ScrollView {
    id: root
    property var themeModel: null
    property alias contentColumnItem: contentColumn
    property int sectionSpacing: 12
    property int pagePadding: 12
    property string attributionText: ""
    property string attributionObjectName: "attributionFooter"
    default property alias content: contentColumn.data

    contentWidth: availableWidth
    contentHeight: outerColumn.implicitHeight + pagePadding * 2
    clip: true
    activeFocusOnTab: true
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
    ScrollBar.vertical.policy: ScrollBar.AsNeeded
    ScrollBar.vertical.interactive: true

    background: Rectangle {
        color: root.themeModel ? root.themeModel.colorWindow : "#ffffff"
    }

    function scrollBy(delta) {
        if (!contentItem)
            return;
        var minY = contentItem.originY || 0;
        var maxY = Math.max(minY, minY + contentHeight - contentItem.height);
        contentItem.contentY = Math.max(minY, Math.min(maxY, contentItem.contentY + delta));
    }

    Keys.onDownPressed: function(event) {
        scrollBy(48);
        event.accepted = true;
    }
    Keys.onUpPressed: function(event) {
        scrollBy(-48);
        event.accepted = true;
    }
    Keys.onPressed: function(event) {
        var page = contentItem ? Math.max(100, contentItem.height - 32) : 240;
        if (event.key === Qt.Key_PageDown) {
            scrollBy(page);
            event.accepted = true;
        } else if (event.key === Qt.Key_PageUp) {
            scrollBy(-page);
            event.accepted = true;
        } else if (event.key === Qt.Key_Home) {
            if (contentItem) contentItem.contentY = contentItem.originY || 0;
            event.accepted = true;
        } else if (event.key === Qt.Key_End) {
            if (contentItem) {
                var minY = contentItem.originY || 0;
                contentItem.contentY = Math.max(minY, minY + contentHeight - contentItem.height);
            }
            event.accepted = true;
        }
    }

    ColumnLayout {
        id: outerColumn
        width: Math.max(0, root.availableWidth - root.pagePadding * 2)
        height: implicitHeight
        x: root.pagePadding
        y: root.pagePadding
        spacing: root.sectionSpacing

        ColumnLayout {
            id: contentColumn
            Layout.fillWidth: true
            spacing: root.sectionSpacing
        }

        Label {
            id: attributionFooter
            objectName: root.attributionObjectName
            Layout.fillWidth: true
            visible: root.attributionText !== ""
            text: root.attributionText
            textFormat: Text.PlainText
            font.pixelSize: 11
            color: root.themeModel ? root.themeModel.colorMutedText : "#666666"
            wrapMode: Text.WordWrap
        }
    }
}
