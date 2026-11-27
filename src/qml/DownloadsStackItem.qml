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

    readonly property int iconStyle: DockSettings.downloadsStackIconStyle
    readonly property bool folderStyle: iconStyle === 0
    readonly property bool stackStyle: iconStyle === 1
    readonly property bool customStyle: iconStyle === 2
    readonly property string customIconName: DockSettings.downloadsStackCustomIconName
    readonly property string customIconPath: DockSettings.downloadsStackCustomIconPath
    readonly property bool hasCustomImage: customStyle && customIconPath.length > 0
    readonly property string resolvedThemeIconName: customStyle && customIconName.length > 0
        ? customIconName : "folder-download"
    readonly property var stackItems: DownloadsStack.stackItems
    readonly property bool hasStackContent: stackStyle && stackItems.length > 0
    readonly property string themeIconSource: "image://icon/"
        + encodeURIComponent(downloadsItem.resolvedThemeIconName)
        + "?v=" + DockView.iconCacheVersion
    readonly property string customImageSource: hasCustomImage ? customIconPath : ""
    readonly property bool progressVisible: DockSettings.downloadsStackShowProgress
        && DownloadsStack.activeDownload
    readonly property string progressBadgeText: DownloadsStack.progressKnown
        ? Math.round(Math.max(0, Math.min(1, DownloadsStack.progress)) * 100) + "%"
        : "…"
    readonly property bool progressRingVisible: progressVisible
    readonly property bool progressBadgeVisible: progressVisible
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

        Image {
            id: folderIcon
            objectName: "downloadsStackFolderIcon"
            anchors.fill: parent
            visible: !downloadsItem.hasStackContent && !downloadsItem.hasCustomImage
            source: downloadsItem.themeIconSource
            sourceSize: Qt.size(
                Math.ceil(downloadsItem.iconSize * downloadsItem.maxZoomFactor * Screen.devicePixelRatio),
                Math.ceil(downloadsItem.iconSize * downloadsItem.maxZoomFactor * Screen.devicePixelRatio))
            fillMode: Image.PreserveAspectFit
            smooth: true
            asynchronous: true
            cache: true
            Accessible.ignored: true
        }

        Image {
            id: customIcon
            objectName: "downloadsStackCustomIcon"
            anchors.fill: parent
            visible: !downloadsItem.hasStackContent && downloadsItem.hasCustomImage
            source: downloadsItem.customImageSource
            sourceSize: Qt.size(
                Math.ceil(downloadsItem.iconSize * downloadsItem.maxZoomFactor * Screen.devicePixelRatio),
                Math.ceil(downloadsItem.iconSize * downloadsItem.maxZoomFactor * Screen.devicePixelRatio))
            fillMode: Image.PreserveAspectFit
            smooth: true
            asynchronous: true
            cache: true
            Accessible.ignored: true
        }

        Kirigami.Icon {
            id: folderIconFallback
            objectName: "downloadsStackFolderFallback"
            anchors.fill: parent
            visible: !downloadsItem.hasStackContent
                && ((downloadsItem.hasCustomImage && customIcon.status === Image.Error)
                    || (!downloadsItem.hasCustomImage && folderIcon.status === Image.Error))
            source: downloadsItem.resolvedThemeIconName || "folder"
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
                        source: stackCard.modelData.iconName
                            || (stackCard.modelData.isDirectory ? "inode-directory" : "application-octet-stream")
                        fallback: stackCard.modelData.isDirectory ? "folder" : "application-octet-stream"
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

        // A ring keeps progress legible even when the icon is small or the
        // thin vertical edge bar is easy to miss.
        Canvas {
            id: progressRing
            objectName: "downloadsStackProgressRing"
            anchors.centerIn: parent
            width: downloadsItem.iconSize + Math.max(3, downloadsItem.iconSize * 0.08)
            height: width
            visible: downloadsItem.progressRingVisible
            property real indeterminateAngle: 0
            property color trackColor: Qt.alpha(Kirigami.Theme.textColor, 0.32)
            property color fillColor: Kirigami.Theme.highlightColor
            Accessible.ignored: true

            onIndeterminateAngleChanged: requestPaint()
            onVisibleChanged: if (visible) requestPaint()
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            onTrackColorChanged: requestPaint()
            onFillColorChanged: requestPaint()

            NumberAnimation on indeterminateAngle {
                running: downloadsItem.progressVisible && !DownloadsStack.progressKnown
                loops: Animation.Infinite
                from: 0
                to: 360
                duration: 1350
            }

            Connections {
                target: DownloadsStack
                function onDownloadStateChanged() {
                    progressRing.requestPaint()
                }
            }

            onPaint: {
                const ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                if (!downloadsItem.progressVisible)
                    return
                const lineWidth = Math.max(2, downloadsItem.iconSize * 0.055)
                const radius = (width - lineWidth) / 2
                const cx = width / 2
                const cy = height / 2
                ctx.lineWidth = lineWidth
                ctx.lineCap = "round"
                ctx.strokeStyle = progressRing.trackColor
                ctx.beginPath()
                ctx.arc(cx, cy, radius, 0, Math.PI * 2)
                ctx.stroke()
                ctx.strokeStyle = progressRing.fillColor
                if (DownloadsStack.progressKnown) {
                    const fraction = Math.max(0, Math.min(1, DownloadsStack.progress))
                    if (fraction <= 0.001)
                        return
                    ctx.beginPath()
                    ctx.arc(cx, cy, radius, -Math.PI / 2, -Math.PI / 2 + Math.PI * 2 * fraction)
                    ctx.stroke()
                } else {
                    const start = progressRing.indeterminateAngle * Math.PI / 180
                    ctx.beginPath()
                    ctx.arc(cx, cy, radius, start, start + Math.PI * 0.42)
                    ctx.stroke()
                }
            }
        }

        // A compact percentage is the clearest signal at normal dock sizes.
        Rectangle {
            id: progressBadge
            objectName: "downloadsStackProgressBadge"
            visible: downloadsItem.progressBadgeVisible
            x: 0
            y: parent.height - height + 1
            width: Math.max(15, progressBadgeLabel.implicitWidth + 6)
            height: Math.max(12, downloadsItem.iconSize * 0.29)
            radius: height / 2
            color: DownloadsStack.progressKnown
                ? Kirigami.Theme.highlightColor : Qt.rgba(0, 0, 0, 0.72)
            border.width: 1
            border.color: Qt.alpha(Qt.white, 0.35)
            Accessible.ignored: true

            QQC2.Label {
                id: progressBadgeLabel
                anchors.centerIn: parent
                text: downloadsItem.progressBadgeText
                color: DownloadsStack.progressKnown
                    ? Kirigami.Theme.highlightedTextColor : "white"
                font.pixelSize: Math.max(8, Math.round(downloadsItem.iconSize * 0.27))
                font.weight: Font.DemiBold
                horizontalAlignment: Text.AlignHCenter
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
