// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import com.thicking.kdockw 1.0
import "BadgeTextColor.js" as BadgeTextColor
import "ShadowVector.js" as ShadowVector

/**
 * The approved Overflow Stack popup.
 *
 * Hidden dock rows keep their real task/entry identities in the presentation
 * model. This popup only presents that hidden suffix; it never creates a
 * folder, changes pinned order, or writes configuration.
 */
QQC2.Popup {
    id: overflowPopup
    objectName: "overflowStackPopup"
    property QtObject popupGlass: PopupGlass {
        objectName: "popupGlass"
        targetWindow: overflowPopup.contentItem ? overflowPopup.contentItem.Window.window : null
        blurEnabled: DockView.popupBlurEnabled
        contrastEnabled: DockView.popupContrastEnabled
    }
    parent: dockRoot
    popupType: QQC2.Popup.Window
    modal: false
    focus: true
    closePolicy: QQC2.Popup.CloseOnEscape | QQC2.Popup.CloseOnPressOutside

    property Item dockRoot
    property Item anchorItem
    property var overflowModel: DockModel.overflowDockRows
    readonly property bool verticalDock: DockView.isVertical
    readonly property int dockEdge: DockView.edge
    property real screenX: 0
    property real screenY: 0
    property rect anchorScreenRect: Qt.rect(0, 0, 0, 0)
    property rect requestedScreenGeometry: Qt.rect(0, 0, 1, 1)

    signal folderStackRequested(var row)
    signal applicationLauncherRequested()
    signal downloadsStackRequested()

    readonly property real cardPadding: DockSettings.previewCardPadding
    readonly property real shadowMargin: Kirigami.Units.smallSpacing * 2
    readonly property real configuredDockGap: DockSettings.previewDockGap
    readonly property real springOverflow:
        DockView.effectiveIconSize * Math.max(0, DockSettings.maxZoomFactor - 1)
    readonly property real previewDockClearance: configuredDockGap + springOverflow
    readonly property color surfaceColor: DockView.popupBackgroundColor
    readonly property color opaqueSurfaceColor: Qt.rgba(surfaceColor.r, surfaceColor.g,
                                                          surfaceColor.b, 1.0)
    readonly property color foregroundColor: BadgeTextColor.choose(
        opaqueSurfaceColor, Kirigami.Theme.textColor)
    readonly property color outlineColor: Qt.alpha(foregroundColor, 0.27)
    readonly property color gridHoverSurfaceColor: BadgeTextColor.composite(
        Qt.alpha(Kirigami.Theme.highlightColor, 0.08), opaqueSurfaceColor)
    readonly property color gridSelectionSurfaceColor: BadgeTextColor.composite(
        Qt.alpha(Kirigami.Theme.highlightColor, 0.16), opaqueSurfaceColor)
    readonly property color gridHoverForegroundColor: BadgeTextColor.choose(
        gridHoverSurfaceColor, Kirigami.Theme.textColor)
    readonly property color gridSelectionForegroundColor: BadgeTextColor.choose(
        gridSelectionSurfaceColor, Kirigami.Theme.textColor)
    readonly property color gridSelectionBorderColor:
        Qt.alpha(Kirigami.Theme.highlightColor, 0.52)
    readonly property real gridCellRadius: Math.min(12, Math.max(10, Kirigami.Units.cornerRadius * 2))
    readonly property real gridCellInset: Math.max(6, Kirigami.Units.smallSpacing * 2)

    width: Math.max(1, Math.min(560,
        requestedScreenGeometry.width - Kirigami.Units.largeSpacing * 2))
    height: Math.max(1, Math.min(460,
        requestedScreenGeometry.height - Kirigami.Units.largeSpacing * 2))
    padding: cardPadding + shadowMargin

    function clamp(value, low, high) {
        return Math.max(low, Math.min(high, value))
    }

    function openFor(item) {
        if (!item)
            return
        if (visible) {
            close()
            return
        }
        anchorItem = item
        openPreparedPopup()
    }

    function openPreparedPopup() {
        const inset = Kirigami.Units.largeSpacing
        const gap = previewDockClearance
        const shadow = shadowMargin
        const surfaceWindow = dockRoot.Window.window
        const surfaceWidth = surfaceWindow ? surfaceWindow.width : dockRoot.width
        const surfaceHeight = surfaceWindow ? surfaceWindow.height : dockRoot.height
        const surfaceContentItem = surfaceWindow ? surfaceWindow.contentItem : null
        const rootOrigin = surfaceContentItem
            ? dockRoot.mapToItem(surfaceContentItem, 0, 0) : Qt.point(0, 0)
        const anchorOrigin = anchorItem.mapToItem(dockRoot, 0, 0)
        const anchorRect = Qt.rect(anchorOrigin.x, anchorOrigin.y, anchorItem.width, anchorItem.height)
        const anchorCenter = Qt.point(anchorRect.x + anchorRect.width / 2,
                                      anchorRect.y + anchorRect.height / 2)
        const reportedScreen = DockView.screenGeometry
        const screen = reportedScreen.width > 0 && reportedScreen.height > 0
            ? reportedScreen : Qt.rect(0, 0, surfaceWidth, surfaceHeight)
        const surfaceX = screen.x + (verticalDock && dockEdge === 3
            ? screen.width - surfaceWidth : 0)
        const surfaceY = screen.y + (!verticalDock && dockEdge === 1
            ? screen.height - surfaceHeight : 0)
        const rootSurfaceX = surfaceX + rootOrigin.x
        const rootSurfaceY = surfaceY + rootOrigin.y
        const itemX = rootSurfaceX + anchorRect.x
        const itemY = rootSurfaceY + anchorRect.y
        const itemRight = itemX + anchorRect.width
        const itemBottom = itemY + anchorRect.height
        const itemCenterX = rootSurfaceX + anchorCenter.x
        const itemCenterY = rootSurfaceY + anchorCenter.y
        anchorScreenRect = Qt.rect(itemX, itemY, anchorRect.width, anchorRect.height)
        requestedScreenGeometry = screen
        const screenRight = screen.x + screen.width
        const screenBottom = screen.y + screen.height
        const maxWidth = Math.max(1, screen.width - inset * 2)
        const maxHeight = Math.max(1, screen.height - inset * 2)

        if (verticalDock) {
            const rightSpace = Math.max(0, screenRight - itemRight - gap + shadow - inset)
            const leftSpace = Math.max(0, itemX - gap + shadow - screen.x - inset)
            const preferRight = dockEdge === 2
            const preferred = preferRight ? rightSpace : leftSpace
            const alternate = preferRight ? leftSpace : rightSpace
            const usePreferred = preferred >= Math.min(240, maxWidth) || preferred >= alternate
            const useRight = preferRight ? usePreferred : !usePreferred
            width = Math.max(1, Math.min(560, useRight ? rightSpace : leftSpace, maxWidth))
            height = Math.max(1, Math.min(460, maxHeight))
            const globalX = useRight ? itemRight + gap - shadow
                : itemX - gap + shadow - width
            const globalY = clamp(itemCenterY - height / 2,
                screen.y + inset, Math.max(screen.y + inset, screenBottom - height - inset))
            screenX = globalX
            screenY = globalY
            x = globalX - rootSurfaceX
            y = globalY - rootSurfaceY
        } else {
            const belowSpace = Math.max(0, screenBottom - itemBottom - gap + shadow - inset)
            const aboveSpace = Math.max(0, itemY - gap + shadow - screen.y - inset)
            const preferBelow = dockEdge === 0
            const preferred = preferBelow ? belowSpace : aboveSpace
            const alternate = preferBelow ? aboveSpace : belowSpace
            const usePreferred = preferred >= Math.min(220, maxHeight) || preferred >= alternate
            const useBelow = preferBelow ? usePreferred : !usePreferred
            width = Math.max(1, Math.min(560, maxWidth))
            height = Math.max(1, Math.min(460, useBelow ? belowSpace : aboveSpace, maxHeight))
            const globalX = clamp(itemCenterX - width / 2,
                screen.x + inset, Math.max(screen.x + inset, screenRight - width - inset))
            const globalY = useBelow ? itemBottom + gap - shadow
                : itemY - gap + shadow - height
            screenX = globalX
            screenY = globalY
            x = globalX - rootSurfaceX
            y = globalY - rootSurfaceY
        }
        open()
    }

    function rowFor(index) {
        if (!overflowModel)
            return ({})
        if (typeof overflowModel.rowData === "function")
            return overflowModel.rowData(index)
        return overflowModel.get ? (overflowModel.get(index) || ({})) : ({})
    }

    function activateRow(index) {
        const row = rowFor(index)
        if (!row || Object.keys(row).length === 0)
            return
        close()
        if (row.entryType === "folderStack") {
            overflowPopup.folderStackRequested(row)
            return
        }
        if (row.widgetKind === "applicationLauncher") {
            overflowPopup.applicationLauncherRequested()
            return
        }
        if (row.widgetKind === "downloadsStack") {
            overflowPopup.downloadsStackRequested()
            return
        }
        if (row.widgetKind === "mediaPlayer") {
            DockModel.mediaPlayerController.playPause()
            return
        }
        if (row.widgetKind === "trash") {
            DockModel.trashState.open()
            return
        }
        if (row.taskIndex >= 0) {
            if (row.isWindow && (row.isGroupParent
                    ? DockSettings.groupedWindowClickAction === 2
                    : DockSettings.singleWindowClickAction === 1))
                DockActions.activateOrMinimize(row.taskIndex)
            else
                DockActions.activate(row.taskIndex)
        }
    }

    function showContextMenu(index) {
        const row = rowFor(index)
        if (!row || Object.keys(row).length === 0)
            return
        if (row.entryType === "folderStack") {
            if (anchorItem && typeof anchorItem.openOverflowFolderContext === "function")
                anchorItem.openOverflowFolderContext(row)
        } else if (row.widgetKind === "trash") {
            const tile = grid.itemAtIndex(index)
            if (tile)
                trashMenu.popup(tile, 0, tile.height)
            else
                trashMenu.popup()
        } else if (row.taskIndex >= 0) {
            DockContextMenu.showForTask(row.taskIndex)
        }
    }

    onClosed: {
        grid.hoveredIndex = -1
        grid.keyboardSelectionActive = false
    }

    // The native QMenu is a separate Wayland surface and can be hidden below
    // the popup. This in-scene menu keeps the same Trash actions and dock
    // commands while remaining visible above the overflow grid.
    QQC2.Menu {
        id: trashMenu
        objectName: "overflowTrashMenu"
        title: i18n("Trash")

        QQC2.MenuItem {
            text: i18n("Open")
            icon.name: "document-open-folder"
            onTriggered: DockModel.trashState.open()
        }
        QQC2.MenuItem {
            text: i18n("Empty Trash")
            icon.name: "trash-empty"
            enabled: !DockModel.trashState.empty
            onTriggered: DockModel.trashState.emptyTrash()
        }
        QQC2.MenuSeparator {}
        QQC2.Menu {
            title: i18n("KDockW")
            icon.name: "application-x-plasma"
            QQC2.MenuItem {
                text: i18n("Manage Widgets...")
                icon.name: "preferences-system-windows"
                onTriggered: DockContextMenu.requestManageWidgets()
            }
            QQC2.MenuItem {
                text: i18n("Settings...")
                icon.name: "configure"
                onTriggered: DockContextMenu.requestSettings()
            }
            QQC2.MenuItem {
                text: i18n("About KDockW")
                icon.name: "help-about"
                onTriggered: DockContextMenu.requestAbout()
            }
            QQC2.MenuItem {
                text: i18n("Quit KDockW")
                icon.name: "application-exit"
                onTriggered: DockContextMenu.requestQuit()
            }
        }
    }

    background: Item {
        Kirigami.ShadowedRectangle {
            anchors.fill: parent
            anchors.margins: overflowPopup.shadowMargin
            radius: Math.min(DockSettings.cornerRadius, width / 2, height / 2)
            color: overflowPopup.surfaceColor
            border.width: 1
            border.color: overflowPopup.outlineColor
            shadow.size: DockSettings.shadowEnabled ? DockSettings.shadowLightRadius * 2 : 0
            shadow.xOffset: -ShadowVector.lightX(
                DockSettings.shadowLightX, DockSettings.shadowLightY, DockSettings.shadowDirectionAngle)
                * DockSettings.shadowElevation / Math.max(1, DockSettings.shadowLightZ)
            shadow.yOffset: -ShadowVector.lightY(
                DockSettings.shadowLightX, DockSettings.shadowLightY, DockSettings.shadowDirectionAngle)
                * DockSettings.shadowElevation / Math.max(1, DockSettings.shadowLightZ)
            shadow.color: Qt.alpha(DockSettings.shadowColor, DockSettings.shadowIntensity)

            Kirigami.Theme.colorSet: Kirigami.Theme.Window
            Kirigami.Theme.inherit: false
        }
    }

    contentItem: Item {
        implicitWidth: Math.max(1,
            overflowPopup.width - overflowPopup.leftPadding - overflowPopup.rightPadding)
        implicitHeight: Math.max(1,
            overflowPopup.height - overflowPopup.topPadding - overflowPopup.bottomPadding)

        ColumnLayout {
            anchors.fill: parent
            spacing: Kirigami.Units.smallSpacing

            RowLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing

                QQC2.Label {
                    text: "…"
                    color: overflowPopup.foregroundColor
                    font.pixelSize: Math.max(16, Kirigami.Units.gridUnit)
                    font.weight: Font.DemiBold
                }
                QQC2.Label {
                    objectName: "overflowStackHeader"
                    Layout.fillWidth: true
                    text: i18n("More items")
                    color: overflowPopup.foregroundColor
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
            }

            GridView {
                id: grid
                objectName: "overflowStackGrid"
                Accessible.role: Accessible.List
                Accessible.name: i18n("Additional dock items")
                clip: true
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 1
                Layout.minimumHeight: 80
                Layout.preferredHeight: 260
                readonly property int columnCount: Math.max(1, Math.floor(width / 112))
                cellWidth: Math.max(1, Math.floor(width / columnCount))
                cellHeight: 104
                model: overflowPopup.overflowModel
                keyNavigationEnabled: true
                focus: true
                property int hoveredIndex: -1
                property bool keyboardSelectionActive: false
                reuseItems: true

                onCountChanged: {
                    if (count > 0 && currentIndex < 0)
                        currentIndex = 0
                    if (count === 0) {
                        hoveredIndex = -1
                        keyboardSelectionActive = false
                    }
                }

                QQC2.ScrollBar.vertical: QQC2.ScrollBar {
                    objectName: "overflowStackScrollBar"
                    policy: QQC2.ScrollBar.AsNeeded
                    width: Kirigami.Units.smallSpacing
                    padding: 0
                    background: Rectangle {
                        color: Qt.alpha(overflowPopup.foregroundColor, 0.06)
                        radius: width / 2
                        visible: parent.size < 1
                    }
                    contentItem: Rectangle {
                        implicitWidth: Kirigami.Units.smallSpacing
                        implicitHeight: Kirigami.Units.gridUnit * 2
                        radius: width / 2
                        color: parent.pressed
                            ? Qt.alpha(overflowPopup.foregroundColor, 0.65)
                            : Qt.alpha(overflowPopup.foregroundColor,
                                parent.hovered ? 0.45 : 0.28)
                    }
                }

                Keys.onPressed: function(event) {
                    if ([Qt.Key_Left, Qt.Key_Right, Qt.Key_Up, Qt.Key_Down].indexOf(event.key) !== -1) {
                        keyboardSelectionActive = true
                        hoveredIndex = -1
                        let nextIndex = currentIndex < 0 ? 0 : currentIndex
                        if (event.key === Qt.Key_Left)
                            nextIndex = Math.max(0, nextIndex - 1)
                        else if (event.key === Qt.Key_Right)
                            nextIndex = Math.min(count - 1, nextIndex + 1)
                        else if (event.key === Qt.Key_Up)
                            nextIndex = Math.max(0, nextIndex - columnCount)
                        else if (event.key === Qt.Key_Down)
                            nextIndex = Math.min(count - 1, nextIndex + columnCount)
                        if (count > 0)
                            currentIndex = nextIndex
                        event.accepted = true
                    } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                        overflowPopup.activateRow(currentIndex)
                        event.accepted = true
                    } else if (event.key === Qt.Key_Escape) {
                        overflowPopup.close()
                        event.accepted = true
                    }
                }

                delegate: Item {
                    id: overflowTile
                    required property int index
                    required property var model

                    readonly property int taskIndex: model.taskIndex !== undefined ? model.taskIndex : -1
                    readonly property string entryType: model.entryType || ""
                    readonly property string widgetKind: model.widgetKind || ""
                    readonly property string appId: model.AppId || (taskIndex >= 0 ? DockModel.appId(taskIndex) : "")
                    readonly property url launcherUrl: model.LauncherUrlWithoutIcon
                        || (taskIndex >= 0 ? DockModel.launcherUrl(taskIndex) : "")
                    readonly property int badgeCount: {
                        let _rev = NotificationTracker.revision
                        let _entryRev = LauncherEntryTracker.revision
                        if (launcherUrl && LauncherEntryTracker.countVisible(launcherUrl))
                            return LauncherEntryTracker.count(launcherUrl)
                        return appId.length > 0 ? NotificationTracker.unreadCount(appId) : 0
                    }
                    readonly property string displayName: {
                        if (entryType === "folderStack") return model.display || i18n("Folder stack")
                        if (widgetKind === "applicationLauncher") return i18n("Application Launcher")
                        if (widgetKind === "mediaPlayer") return i18n("Media Player")
                        if (widgetKind === "downloadsStack") return i18n("Downloads")
                        if (widgetKind === "trash") return i18n("Trash")
                        return model.display || ""
                    }
                    readonly property string description: {
                        if (widgetKind === "trash")
                            return DockModel.trashState.empty
                                ? i18n("Trash is empty") : i18n("Trash contains items")
                        if (widgetKind !== "") return ""
                        return running ? i18n("Running application") : ""
                    }
                    readonly property bool running: !!(model.IsWindow || model.IsGroupParent)

                    width: grid.cellWidth
                    height: grid.cellHeight
                    Accessible.role: Accessible.Button
                    Accessible.name: displayName
                    Accessible.description: description
                    Accessible.focusable: true
                    Accessible.onPressAction: overflowPopup.activateRow(index)

                    Column {
                        anchors.fill: parent
                        anchors.margins: Kirigami.Units.smallSpacing
                        spacing: Kirigami.Units.smallSpacing

                        Kirigami.Icon {
                            objectName: "overflowStackIcon"
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 40
                            height: 40
                            source: overflowTile.entryType === "folderStack"
                                ? (model.iconUrl || "folder")
                                : overflowTile.widgetKind === "applicationLauncher"
                                    ? (model.iconName || "view-grid")
                                    : overflowTile.widgetKind === "mediaPlayer"
                                        ? "multimedia-player"
                                        : overflowTile.widgetKind === "downloadsStack"
                                            ? "folder-download"
                                            : overflowTile.widgetKind === "trash"
                                                ? (DockModel.trashState.empty ? "user-trash" : "user-trash-full")
                                                : (model.taskIndex >= 0 ? DockModel.iconName(model.taskIndex) : "")
                            fallback: "application-x-executable"
                            Accessible.ignored: true
                        }
                        QQC2.Label {
                            objectName: "overflowStackLabel"
                            width: parent.width
                            height: parent.height - 48
                            text: overflowTile.displayName
                            color: grid.hoveredIndex === index
                                ? overflowPopup.gridHoverForegroundColor
                                : grid.keyboardSelectionActive && grid.currentIndex === index
                                    ? overflowPopup.gridSelectionForegroundColor
                                    : overflowPopup.foregroundColor
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            wrapMode: Text.NoWrap
                            elide: Text.ElideRight
                        }
                    }

                    Rectangle {
                        objectName: "overflowStackCellHighlight"
                        readonly property bool hoverActive: grid.hoveredIndex === index
                        readonly property bool keyboardActive:
                            !hoverActive && grid.keyboardSelectionActive && grid.currentIndex === index
                        anchors.fill: parent
                        anchors.margins: overflowPopup.gridCellInset
                        radius: overflowPopup.gridCellRadius
                        color: hoverActive ? overflowPopup.gridHoverSurfaceColor
                            : overflowPopup.gridSelectionSurfaceColor
                        border.width: keyboardActive ? 1 : 0
                        border.color: overflowPopup.gridSelectionBorderColor
                        visible: hoverActive || keyboardActive
                        z: -1
                    }

                    Rectangle {
                        objectName: "overflowStackRunningIndicator"
                        visible: overflowTile.running
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: Kirigami.Units.smallSpacing
                        width: Math.max(2, Math.round(parent.height / 18))
                        height: width
                        radius: width / 2
                        color: overflowPopup.foregroundColor
                        opacity: 0.72
                    }

                    Rectangle {
                        objectName: "overflowStackBadge"
                        visible: overflowTile.badgeCount > 0
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: Kirigami.Units.smallSpacing
                        width: Math.max(18, overflowTile.badgeCount > 99 ? 30 : 22)
                        height: width
                        radius: width / 2
                        color: "#FF3B30"
                        border.width: 1
                        border.color: Qt.alpha("#FFFFFF", 0.9)
                        QQC2.Label {
                            anchors.centerIn: parent
                            text: overflowTile.badgeCount > 99 ? "99+" : overflowTile.badgeCount
                            color: "#FFFFFF"
                            font.pixelSize: Math.max(8, parent.height * 0.48)
                            font.weight: Font.DemiBold
                        }
                    }

                    MouseArea {
                        id: overflowTileMouseArea
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                        onEntered: {
                            grid.hoveredIndex = index
                            grid.keyboardSelectionActive = false
                            grid.currentIndex = index
                        }
                        onPositionChanged: {
                            grid.hoveredIndex = index
                            grid.keyboardSelectionActive = false
                            grid.currentIndex = index
                        }
                        onExited: {
                            if (grid.hoveredIndex === index)
                                grid.hoveredIndex = -1
                        }
                        onClicked: function(mouse) {
                            if (mouse.button === Qt.LeftButton) {
                                overflowPopup.activateRow(index)
                            } else if (mouse.button === Qt.MiddleButton) {
                                const row = overflowPopup.rowFor(index)
                                if (row.taskIndex >= 0)
                                    DockActions.newInstance(row.taskIndex)
                            } else if (mouse.button === Qt.RightButton) {
                                overflowPopup.showContextMenu(index)
                            }
                        }
                    }
                }
            }
        }
    }
}
