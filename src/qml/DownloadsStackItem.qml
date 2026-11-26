// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import com.thicking.kdockw 1.0

/**
 * Dock icon for the built-in Downloads Stack widget.
 *
 * The icon is deliberately independent of FolderStackItem: Folder Stacks
 * show one folder, while Downloads can show a macOS-like stack of real
 * thumbnails with the newest file in front. The popup itself is owned once by
 * main.qml so a Downloads Stack hidden in Overflow Stack keeps working.
 */
Item {
    id: downloadsItem
    objectName: "downloadsStackItem"

    property real iconSize: 48
    property real maxZoomFactor: 1.6
    property bool verticalDock: false
    property int dockEdge: 3
    property bool indicatorAfterIcon: true
    property string entryId: ""

    readonly property bool stackStyle: DockSettings.downloadsStackIconStyle === 1
    readonly property var stackItems: DownloadsStack.stackItems
    readonly property bool hasStackContent: stackStyle && stackItems.length > 0
    readonly property bool progressVisible: DockSettings.downloadsStackShowProgress
        && DownloadsStack.activeDownload
    readonly property bool completionAnimationRunning: completionBounce.running

    readonly property real iconX: verticalDock
        ? (indicatorAfterIcon ? 0 : width - iconSize)
        : (width - iconSize) / 2
    readonly property real iconY: verticalDock
        ? (height - iconSize) / 2
        : (indicatorAfterIcon ? 0 : height - iconSize)

    function openContextMenu() {
        downloadsContextMenu.popup()
    }

    Item {
        id: iconContainer
        x: downloadsItem.iconX
        y: downloadsItem.iconY
        width: downloadsItem.iconSize
        height: downloadsItem.iconSize
        opacity: DockSettings.iconOpacity
        transform: Translate {
            id: completionTranslate
        }

        Kirigami.Icon {
            id: folderIcon
            objectName: "downloadsStackFolderIcon"
            anchors.fill: parent
            visible: !downloadsItem.hasStackContent
            source: "folder-download"
            fallback: "folder"
            Accessible.ignored: true
        }

        Item {
            id: stackContainer
            anchors.fill: parent
            visible: downloadsItem.hasStackContent
            Accessible.ignored: true

            Repeater {
                model: downloadsItem.stackItems

                delegate: Item {
                    id: stackCard
                    required property var modelData
                    required property int index

                    readonly property bool front: index === 0
                    readonly property real cardSize: downloadsItem.iconSize
                        * (front ? 0.9 : 0.86 - (index - 1) * 0.05)
                    readonly property real spread: downloadsItem.iconSize * 0.055

                    x: downloadsItem.stackItems.length === 1
                        ? (downloadsItem.iconSize - cardSize) / 2
                        : downloadsItem.iconSize * 0.07 - index * spread
                    y: downloadsItem.stackItems.length === 1
                        ? (downloadsItem.iconSize - cardSize) / 2
                        : downloadsItem.iconSize * 0.07 - index * spread
                    width: cardSize
                    height: cardSize
                    z: 10 - index
                    rotation: index === 0 ? 0 : (index % 2 === 0 ? 4 : -4)
                    opacity: 1 - index * 0.08

                    Kirigami.ShadowedRectangle {
                        anchors.fill: parent
                        radius: Math.max(4, stackCard.width * 0.18)
                        color: Kirigami.Theme.backgroundColor
                        border.width: 1
                        border.color: Qt.alpha(Kirigami.Theme.textColor, 0.22)
                        shadow.size: index === 0 ? 6 : 3
                        shadow.color: Qt.alpha(Qt.black, index === 0 ? 0.3 : 0.18)
                        shadow.yOffset: index === 0 ? 2 : 1
                    }

                    Image {
                        id: stackThumbnail
                        anchors.fill: parent
                        anchors.margins: Math.max(2, stackCard.width * 0.07)
                        source: stackCard.modelData.thumbnailUrl || ""
                        sourceSize: Qt.size(
                            Math.ceil(width * downloadsItem.maxZoomFactor * Screen.devicePixelRatio),
                            Math.ceil(height * downloadsItem.maxZoomFactor * Screen.devicePixelRatio))
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        cache: true
                        smooth: true
                        visible: status === Image.Ready
                    }

                    Kirigami.Icon {
                        anchors.centerIn: parent
                        width: parent.width * 0.52
                        height: width
                        visible: stackThumbnail.status !== Image.Ready
                        source: stackCard.modelData.isDirectory
                            ? "folder" : (stackCard.modelData.iconName || "application-octet-stream")
                        fallback: "application-octet-stream"
                        Accessible.ignored: true
                    }

                    // A downloaded image or document should read as a real
                    // object, not as a generic MIME glyph.
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 1
                        radius: Math.max(3, width * 0.17)
                        color: "transparent"
                        border.width: 1
                        border.color: Qt.alpha(Qt.white, 0.18)
                    }
                }
            }
        }

        // Vertical download indicator at the outer side of the icon.
        Item {
            id: progressIndicator
            objectName: "downloadsStackProgress"
            visible: downloadsItem.progressVisible
            x: downloadsItem.iconSize - width - Math.max(1, downloadsItem.iconSize * 0.02)
            y: downloadsItem.iconSize * 0.12
            width: Math.max(3, downloadsItem.iconSize * 0.06)
            height: downloadsItem.iconSize * 0.76
            Accessible.ignored: true

            Rectangle {
                anchors.fill: parent
                radius: width / 2
                color: Qt.alpha(Qt.black, 0.35)
            }

            Rectangle {
                id: knownProgressFill
                visible: DownloadsStack.progressKnown
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: parent.height * Math.max(0, Math.min(1, DownloadsStack.progress))
                radius: parent.width / 2
                color: Kirigami.Theme.highlightColor
            }

            Rectangle {
                id: unknownProgressFill
                visible: !DownloadsStack.progressKnown
                anchors.left: parent.left
                anchors.right: parent.right
                width: parent.width
                height: parent.height * 0.28
                radius: parent.width / 2
                color: Kirigami.Theme.highlightColor

                SequentialAnimation on y {
                    running: unknownProgressFill.visible && downloadsItem.progressVisible
                    loops: Animation.Infinite
                    NumberAnimation {
                        from: 0
                        to: unknownProgressFill.parent.height - unknownProgressFill.height
                        duration: 1100
                        easing.type: Easing.InOutSine
                    }
                    NumberAnimation {
                        from: unknownProgressFill.parent.height - unknownProgressFill.height
                        to: 0
                        duration: 1100
                        easing.type: Easing.InOutSine
                    }
                }
            }
        }
    }

    SequentialAnimation {
        id: completionBounce
        running: false

        NumberAnimation {
            target: completionTranslate
            property: DockView.isVertical ? "x" : "y"
            to: {
                const distance = downloadsItem.iconSize * 0.16
                switch (DockView.edge) {
                case 0: return distance
                case 1: return -distance
                case 2: return distance
                case 3: return -distance
                }
                return -distance
            }
            duration: Kirigami.Units.longDuration
            easing.type: Easing.OutQuad
        }
        NumberAnimation {
            target: completionTranslate
            property: DockView.isVertical ? "x" : "y"
            to: 0
            duration: Kirigami.Units.longDuration
            easing.type: Easing.OutBounce
        }
        NumberAnimation {
            target: completionTranslate
            property: DockView.isVertical ? "x" : "y"
            to: {
                const distance = downloadsItem.iconSize * 0.08
                switch (DockView.edge) {
                case 0: return distance
                case 1: return -distance
                case 2: return distance
                case 3: return -distance
                }
                return -distance
            }
            duration: Kirigami.Units.shortDuration
            easing.type: Easing.OutQuad
        }
        NumberAnimation {
            target: completionTranslate
            property: DockView.isVertical ? "x" : "y"
            to: 0
            duration: Kirigami.Units.longDuration
            easing.type: Easing.OutBounce
        }
    }

    Connections {
        target: DownloadsStack
        function onDownloadCompleted(fileName) {
            if (DockSettings.downloadsStackCompletionAnimation)
                completionBounce.restart()
        }
    }

    QQC2.Menu {
        id: downloadsContextMenu
        objectName: "downloadsStackContextMenu"
        popupType: QQC2.Popup.Window
        modal: false
        focus: true
        closePolicy: QQC2.Popup.CloseOnEscape | QQC2.Popup.CloseOnPressOutside

        QQC2.MenuItem {
            objectName: "downloadsStackOpenFolder"
            text: i18n("Open Downloads")
            enabled: DownloadsStack.directoryExists
            onTriggered: DownloadsStack.openDownloadsFolder()
        }
        QQC2.MenuItem {
            text: i18n("Refresh")
            onTriggered: DownloadsStack.refresh()
        }
        QQC2.MenuSeparator {}
        QQC2.MenuItem {
            text: i18n("Remove from dock")
            onTriggered: DockModel.dockEntriesModel.removeBuiltInWidget(downloadsItem.entryId)
        }
    }
}
