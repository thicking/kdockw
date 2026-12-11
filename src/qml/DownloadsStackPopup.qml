// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import QtQuick.Effects
import org.kde.kirigami as Kirigami
import com.thicking.kdockw 1.0
import "BadgeTextColor.js" as BadgeTextColor
import "ShadowVector.js" as ShadowVector
import "DownloadsStackLayout.js" as StackLayout

/**
 * Single popup shared by the visible Downloads Stack and by the same widget
 * when it is hidden in Overflow Stack. It owns no model data, so opening it
 * from the overflow popup cannot create a second watcher or progress source.
 */
QQC2.Popup {
    id: downloadsPopup
    objectName: "downloadsStackPopup"
    property QtObject popupGlass: PopupGlass {
        objectName: "popupGlass"
        targetWindow: downloadsPopup.contentItem ? downloadsPopup.contentItem.Window.window : null
        // Fan and Curved are free-floating arcs of individually styled cards.
        // Their background rectangle is already grid-only, so enabling the
        // window-wide blur/contrast would paint the whole rectangular popup
        // AABB behind them. Grid keeps the existing glass.
        readonly property bool arcMode: downloadsPopup.currentMode === "fan"
            || downloadsPopup.currentMode === "curved"
        blurEnabled: DockView.popupBlurEnabled && !arcMode
        contrastEnabled: DockView.popupContrastEnabled && !arcMode
    }
    parent: dockRoot
    popupType: QQC2.Popup.Window
    modal: false
    focus: true
    closePolicy: activeArcDrags > 0
        ? QQC2.Popup.NoAutoClose
        : (QQC2.Popup.CloseOnEscape | QQC2.Popup.CloseOnPressOutside)
    onActiveFocusChanged: dndTrace("popup-focus",
        { activeFocus: activeFocus, activeDrags: activeArcDrags })

    property Item dockRoot
    property Item anchorItem
    property bool pendingOpen: false
    property string modeOverride: ""
    /// "fan" or "grid"; Automatic is resolved against the live screen.
    property string currentMode: "grid"
    property bool browsingFolder: false
    property var fanResult: null
    property var fanSlots: []
    property var curvedResult: null
    property var curvedSlots: []
    property var anchorScreenRect: ({ x: 0, y: 0, width: 0, height: 0 })
    property real requestedScreenX: 0
    property real requestedScreenY: 0
    property real requestedPopupWidth: 1
    property real requestedPopupHeight: 1
    property int contextRow: -1
    property bool contextBrowser: false
    property bool sawActivePopupWindow: false
    readonly property var folderBrowserModel: folderBrowser

    // Inputs are deliberately explicit so tests can drive every edge.
    property bool verticalDock: DockView.isVertical
    property int dockEdge: DockView.edge
    property real iconSize: DockView.effectiveIconSize
    readonly property string curvedStyle:
        DockSettings.downloadsStackCurvedStyle === 1 ? "classic" : "cards"
    readonly property int curvedDirection: DockSettings.downloadsStackCurvedDirection
    readonly property int curvedLabelPosition: DockSettings.downloadsStackLabelPosition
    readonly property real classicIconSize:
        Math.max(44, Math.min(64, Math.round(iconSize * 1.45)))
    readonly property real classicLabelFontSize:
        Math.max(11, Math.min(15, Math.round(classicIconSize * 0.24)))
    readonly property real classicLabelHeight:
        Math.max(22, Math.round(classicIconSize * 0.44))
    readonly property real classicLabelGap:
        Math.max(6, Math.round(classicIconSize * 0.14))
    readonly property real classicLabelPadding: 10

    width: requestedPopupWidth
    height: requestedPopupHeight
    x: requestedScreenX - rootSurfaceX
    y: requestedScreenY - rootSurfaceY
    padding: popupPadding

    readonly property real cardPadding: DockSettings.previewCardPadding
    readonly property real shadowMargin: Kirigami.Units.smallSpacing * 2
    readonly property real configuredDockGap: DockSettings.previewDockGap
    readonly property real springOverflow: iconSize * Math.max(0, DockSettings.maxZoomFactor - 1)
    readonly property real previewDockClearance: configuredDockGap + springOverflow
    readonly property real screenInset: Kirigami.Units.largeSpacing
    // Keep the dock surface alpha. Compositing against the theme window color
    // here forced the popup to an opaque color whenever the dock was
    // translucent, so the opacity setting appeared as a tint change only.
    readonly property color surfaceColor: DockView.popupBackgroundColor
    readonly property color foregroundColor: BadgeTextColor.choose(surfaceColor, Kirigami.Theme.textColor)
    readonly property color outlineColor: Qt.alpha(foregroundColor, 0.27)
    readonly property color hoverSurfaceColor: BadgeTextColor.composite(
        Qt.alpha(Kirigami.Theme.highlightColor, 0.09), surfaceColor)
    readonly property color selectedSurfaceColor: BadgeTextColor.composite(
        Qt.alpha(Kirigami.Theme.highlightColor, 0.17), surfaceColor)
    readonly property color hoverForegroundColor: BadgeTextColor.choose(hoverSurfaceColor, Kirigami.Theme.textColor)
    readonly property color selectedForegroundColor: BadgeTextColor.choose(selectedSurfaceColor, Kirigami.Theme.textColor)
    readonly property color selectedBorderColor: Qt.alpha(Kirigami.Theme.highlightColor, 0.52)
    readonly property real cellRadius: Math.min(12, Math.max(10, Kirigami.Units.cornerRadius * 2))
    readonly property real cellInset: Math.max(6, Kirigami.Units.smallSpacing * 2)

    readonly property int gridCellWidth: 112
    readonly property int gridCellHeight: 124
    readonly property int gridHeaderHeight: 56
    readonly property real gridFooterHeight: footerText.length > 0 ? 46 : 0
    property int gridColumns: 3
    property int gridVisibleRows: 1
    property real rootSurfaceX: 0
    property real rootSurfaceY: 0
    readonly property real popupPadding:
        (currentMode === "fan" || currentMode === "curved") ? 0 : cardPadding + shadowMargin
    readonly property int currentItemCount: browsingFolder ? folderBrowser.count : DownloadsStack.count
    readonly property string currentTitle: {
        if (!browsingFolder)
            return i18n("Downloads")
        const path = folderBrowser.currentUrl.toString()
        const parts = path.split("/").filter(part => part.length > 0)
        return parts.length > 0 ? decodeURIComponent(parts[parts.length - 1]) : i18n("Downloads")
    }
    readonly property string headerStatusText: browsingFolder ? folderBrowserStatusText : statusText
    readonly property string folderBrowserStatusText: {
        if (folderBrowser.loading)
            return i18n("Loading folder contents…")
        if (folderBrowser.errorMessage.length > 0)
            return folderBrowser.errorMessage
        return i18np("1 item", "%1 items", folderBrowser.count)
    }

    function dndTrace(event, details) {
        if (typeof DockModel === "undefined" || !DockModel.taskDiagnosticsEnabled)
            return
        console.info("[KDOCKW_DND_DOWNLOADS] " + event
            + (details !== undefined ? " " + JSON.stringify(details) : ""))
    }

    // A native drag runs a nested event loop and keeps using its source item
    // and window. Closing the popup must not clear the slot models (and destroy
    // the cards) until the drag has actually finished or been cancelled.
    property int activeArcDrags: 0
    property bool pendingArcClear: false

    function arcDragStarted() {
        activeArcDrags += 1
        dndTrace("active-drags", { active: activeArcDrags })
    }

    function arcDragFinished() {
        activeArcDrags = Math.max(0, activeArcDrags - 1)
        dndTrace("active-drags", { active: activeArcDrags })
        if (activeArcDrags === 0 && pendingArcClear) {
            pendingArcClear = false
            clearArcState()
        }
    }

    function clearArcState() {
        fanResult = null
        fanSlots = []
        curvedResult = null
        curvedSlots = []
    }

    readonly property string footerText: {
        if (browsingFolder)
            return ""
        if (DownloadsStack.errorMessage.length > 0)
            return DownloadsStack.errorMessage
        if (DownloadsStack.truncated)
            return i18n("Showing the newest %1 items. Open the Downloads folder to see everything.", DownloadsStack.count)
        return ""
    }

    readonly property string statusText: {
        if (DownloadsStack.errorMessage.length > 0)
            return DownloadsStack.errorMessage
        if (DownloadsStack.loading)
            return i18n("Loading downloads…")
        if (DownloadsStack.activeDownload) {
            if (DownloadsStack.progressKnown) {
                const percent = Math.round(Math.max(0, Math.min(1, DownloadsStack.progress)) * 100)
                return DownloadsStack.progressSource.length > 0
                    ? i18n("Downloading — %1% · %2", percent, DownloadsStack.progressSource)
                    : i18n("Downloading — %1%", percent)
            }
            return DownloadsStack.activeDownloadCount > 1
                ? i18n("Browser download activity")
                : i18n("Download in progress")
        }
        return i18np("1 item", "%1 items", DownloadsStack.count)
    }

    readonly property bool popupShowsProgress:
        DockSettings.downloadsStackShowProgress && DownloadsStack.activeDownload

    FolderStackModel {
        id: folderBrowser
    }

    TextMetrics {
        id: classicLabelMetrics
        font.pixelSize: downloadsPopup.classicLabelFontSize
        font.weight: Font.DemiBold
    }

    function clamp(value, low, high) {
        return Math.max(low, Math.min(high, value))
    }

    function screenRect() {
        const reported = DockView.screenGeometry
        if (reported.width > 0 && reported.height > 0)
            return reported
        const window = dockRoot ? dockRoot.Window.window : null
        return ({ x: 0, y: 0,
                  width: window ? window.width : (dockRoot ? dockRoot.width : 800),
                  height: window ? window.height : (dockRoot ? dockRoot.height : 600) })
    }

    function mappedAnchorRect() {
        if (!anchorItem || !dockRoot)
            return ({ x: 0, y: 0, width: iconSize, height: iconSize })
        const iconRect = anchorItem.dockIconRect !== undefined
            ? anchorItem.dockIconRect : ({ x: 0, y: 0, width: anchorItem.width, height: anchorItem.height })
        const corners = [
            anchorItem.mapToItem(dockRoot, iconRect.x, iconRect.y),
            anchorItem.mapToItem(dockRoot, iconRect.x + iconRect.width, iconRect.y),
            anchorItem.mapToItem(dockRoot, iconRect.x, iconRect.y + iconRect.height),
            anchorItem.mapToItem(dockRoot, iconRect.x + iconRect.width, iconRect.y + iconRect.height)
        ]
        let minX = Infinity, maxX = -Infinity, minY = Infinity, maxY = -Infinity
        for (const corner of corners) {
            minX = Math.min(minX, corner.x)
            maxX = Math.max(maxX, corner.x)
            minY = Math.min(minY, corner.y)
            maxY = Math.max(maxY, corner.y)
        }
        return ({ x: minX, y: minY, width: maxX - minX, height: maxY - minY })
    }

    function updateSurfaceOrigin() {
        const window = dockRoot ? dockRoot.Window.window : null
        const contentItem = window ? window.contentItem : null
        const rootOrigin = contentItem ? dockRoot.mapToItem(contentItem, 0, 0) : Qt.point(0, 0)
        const screen = screenRect()
        const surfaceWidth = window ? window.width : (dockRoot ? dockRoot.width : screen.width)
        const surfaceHeight = window ? window.height : (dockRoot ? dockRoot.height : screen.height)
        const surfaceX = screen.x + (verticalDock && dockEdge === 3
            ? screen.width - surfaceWidth : 0)
        const surfaceY = screen.y + (!verticalDock && dockEdge === 1
            ? screen.height - surfaceHeight : 0)
        rootSurfaceX = surfaceX + rootOrigin.x
        rootSurfaceY = surfaceY + rootOrigin.y
    }

    function fanOptions() {
        return ({
            count: DownloadsStack.count,
            dockEdge: dockEdge,
            iconSize: iconSize,
            itemWidth: 106,
            itemHeight: 124,
            gap: 8,
            inset: screenInset,
            maxItems: 12,
            minRadius: Math.max(92, iconSize * 1.35 + 68)
        })
    }

    function updateAnchor() {
        updateSurfaceOrigin()
        const rootRect = mappedAnchorRect()
        anchorScreenRect = ({
            x: rootSurfaceX + rootRect.x,
            y: rootSurfaceY + rootRect.y,
            width: rootRect.width,
            height: rootRect.height
        })
    }

    function refreshLayout() {
        if (!anchorItem || !dockRoot)
            return
        updateAnchor()
        const screen = screenRect()
        const requestedMode = browsingFolder ? "grid"
            : modeOverride.length > 0 ? modeOverride
            : (DockSettings.downloadsStackMode === 3 ? "curved"
                : DockSettings.downloadsStackMode === 2 ? "grid"
                : DockSettings.downloadsStackMode === 1 ? "fan"
                : StackLayout.resolveMode(0, anchorScreenRect, screen, fanOptions()))
        currentMode = requestedMode

        if (currentMode === "fan") {
            const layout = StackLayout.fanLayout(anchorScreenRect, screen, fanOptions())
            if (!layout || !layout.valid) {
                currentMode = "grid"
            } else {
                fanResult = layout
                fanSlots = buildFanSlots(layout)
                curvedResult = null
                curvedSlots = []
                applyFanGeometry(layout.windowRect)
                return
            }
        }

        if (currentMode === "curved") {
            const slots = curvedCandidateSlots()
            const requestedSide = requestedClassicLabelSide()
            let effectiveSide = requestedSide
            let layout = StackLayout.curvedLayout(anchorScreenRect, screen,
                curvedOptions(slots, requestedSide))
            if (curvedStyle === "classic" && curvedLabelPosition !== 0
                    && (!layout || !layout.valid)) {
                const fallbackSide = requestedSide === "left" ? "right" : "left"
                const fallbackLayout = StackLayout.curvedLayout(anchorScreenRect, screen,
                    curvedOptions(slots, fallbackSide))
                if (fallbackLayout && fallbackLayout.valid) {
                    layout = fallbackLayout
                    effectiveSide = fallbackSide
                }
            }
            if (!layout || !layout.valid) {
                currentMode = "grid"
            } else {
                let finalSlots = finalCurvedSlots(slots, layout)
                if (layout.hiddenCount > 0) {
                    const actualDisplay = i18np("1 more item", "%1 more items", layout.hiddenCount)
                    const actualMore = makeCurvedMoreSlot(layout.hiddenCount,
                        curvedStyle === "classic" ? classicLabelWidth(actualDisplay) : 0)
                    const placeholder = slots[slots.length - 1]
                    if (actualMore.labelWidth !== placeholder.labelWidth) {
                        const adjusted = slots.slice()
                        adjusted[adjusted.length - 1] = actualMore
                        const adjustedLayout = StackLayout.curvedLayout(
                            anchorScreenRect, screen, curvedOptions(adjusted, effectiveSide))
                        if (adjustedLayout && adjustedLayout.valid) {
                            layout = adjustedLayout
                            finalSlots = finalCurvedSlots(adjusted, layout)
                        }
                    }
                }
                curvedResult = layout
                curvedSlots = finalSlots
                fanResult = null
                fanSlots = []
                applyFanGeometry(layout.windowRect)
                return
            }
        }

        fanResult = null
        fanSlots = []
        curvedResult = null
        curvedSlots = []
        layoutGrid()
    }

    function classicMaxLabelWidth() {
        const screen = screenRect()
        return Math.min(240, Math.max(120, screen.width * 0.18))
    }

    function classicLabelWidth(text) {
        classicLabelMetrics.text = text || ""
        return Math.max(44, Math.min(classicMaxLabelWidth(),
            Math.ceil(classicLabelMetrics.advanceWidth) + classicLabelPadding * 2))
    }

    function automaticClassicLabelSide() {
        if (dockEdge === 2)
            return "right"
        if (dockEdge === 3)
            return "left"
        const screen = screenRect()
        const center = anchorScreenRect.x + anchorScreenRect.width / 2
        return (center - screen.x) >= (screen.x + screen.width - center) ? "left" : "right"
    }

    function requestedClassicLabelSide() {
        if (curvedLabelPosition === 1)
            return "left"
        if (curvedLabelPosition === 2)
            return "right"
        return automaticClassicLabelSide()
    }

    function makeCurvedMoreSlot(hiddenCount, labelWidth) {
        return {
            more: true,
            row: -1,
            hiddenCount: hiddenCount,
            display: i18np("1 more item", "%1 more items", hiddenCount),
            iconName: "view-grid",
            isDirectory: false,
            thumbnailUrl: "",
            labelWidth: labelWidth
        }
    }

    function curvedCandidateSlots() {
        const classic = curvedStyle === "classic"
        const limit = Math.min(DownloadsStack.count, 9)
        const slots = []
        for (let row = 0; row < limit; ++row) {
            const data = DownloadsStack.itemData(row)
            if (!data || data.display === undefined)
                continue
            slots.push(Object.assign({}, data, {
                row: row,
                more: false,
                labelWidth: classic ? classicLabelWidth(data.display) : 0
            }))
        }
        // Width upper bound: the actual hidden count is known only after the
        // vertical fit. A wider placeholder never clips the final row.
        const placeholder = Math.max(1, DownloadsStack.count - 1)
        slots.push(makeCurvedMoreSlot(placeholder,
            classic ? classicLabelWidth(i18np("1 more item", "%1 more items", placeholder)) : 0))
        return slots
    }

    function curvedOptions(slots, labelSide) {
        const classic = curvedStyle === "classic"
        const rowWidths = slots.map(slot => classic
            ? classicIconSize + classicLabelGap + slot.labelWidth : 224)
        const moreSlot = slots[slots.length - 1]
        const moreWidth = classic
            ? classicIconSize + classicLabelGap + moreSlot.labelWidth : 224
        return ({
            dockEdge: dockEdge,
            count: DownloadsStack.count,
            style: curvedStyle,
            direction: curvedDirection,
            iconSize: classicIconSize,
            labelSide: labelSide || requestedClassicLabelSide(),
            rowWidths: rowWidths,
            moreWidth: moreWidth,
            gap: classic ? Math.max(9, Math.round(classicIconSize * 0.20)) : 6,
            itemWidth: 224,
            itemHeight: 52,
            inset: screenInset,
            maxItems: 9,
            maxAngleDeg: 24
        })
    }

    function finalCurvedSlots(candidates, layout) {
        const slots = candidates.slice(0, layout.visibleCount)
        if (layout.hiddenCount > 0) {
            const more = candidates[candidates.length - 1]
            slots.push(makeCurvedMoreSlot(layout.hiddenCount, more ? more.labelWidth : 0))
        }
        return slots
    }

    function applyFanGeometry(rect) {
        requestedPopupWidth = Math.max(1, rect.width)
        requestedPopupHeight = Math.max(1, rect.height)
        requestedScreenX = rect.x
        requestedScreenY = rect.y
        x = requestedScreenX - rootSurfaceX
        y = requestedScreenY - rootSurfaceY
    }

    function buildFanSlots(layout) {
        const slots = []
        for (let row = 0; row < layout.visibleCount; ++row) {
            const data = DownloadsStack.itemData(row)
            if (!data || data.display === undefined)
                continue
            slots.push(Object.assign({}, data, { row: row, more: false }))
        }
        if (layout.hiddenCount > 0) {
            slots.push({
                more: true,
                row: -1,
                hiddenCount: layout.hiddenCount,
                display: i18np("1 more item", "%1 more items", layout.hiddenCount),
                iconName: "view-grid",
                isDirectory: false,
                thumbnailUrl: ""
            })
        }
        return slots
    }

    function layoutGrid() {
        const screen = screenRect()
        const padding = cardPadding + shadowMargin
        const maxRows = Math.max(1, Math.floor(
            (screen.height - screenInset * 2 - padding * 2 - gridHeaderHeight - gridFooterHeight)
                / gridCellHeight))
        let columns = StackLayout.gridColumns(currentItemCount)
        let content = StackLayout.gridContentSize(currentItemCount, gridCellWidth, gridCellHeight,
                                             gridHeaderHeight, gridFooterHeight, maxRows, columns)
        let geometry = gridGeometryFor(content, padding)
        for (let attempt = 0; attempt < 3; ++attempt) {
            const availableWidth = Math.max(1, geometry.width - padding * 2)
            const availableHeight = Math.max(1, geometry.height - padding * 2)
            const fitColumns = Math.max(1, Math.min(columns, Math.floor(availableWidth / gridCellWidth)))
            const fitRows = Math.max(1, Math.floor(
                (availableHeight - gridHeaderHeight - gridFooterHeight) / gridCellHeight))
            const nextRows = Math.min(content.visibleRows, fitRows)
            if (fitColumns === content.columns && nextRows === content.visibleRows)
                break
            columns = fitColumns
            content = StackLayout.gridContentSize(currentItemCount, gridCellWidth, gridCellHeight,
                                             gridHeaderHeight, gridFooterHeight, nextRows, columns)
            geometry = gridGeometryFor(content, padding)
        }
        gridColumns = content.columns
        gridVisibleRows = content.visibleRows
        requestedPopupWidth = geometry.width
        requestedPopupHeight = geometry.height
        requestedScreenX = geometry.x
        requestedScreenY = geometry.y
        x = requestedScreenX - rootSurfaceX
        y = requestedScreenY - rootSurfaceY
    }

    function gridGeometryFor(content, padding) {
        return StackLayout.gridGeometry(anchorScreenRect, screenRect(), {
            dockEdge: dockEdge,
            contentWidth: content.width,
            contentHeight: content.height,
            padding: padding,
            clearance: previewDockClearance,
            shadowMargin: shadowMargin,
            inset: screenInset,
            minWidth: 300,
            minHeight: 220
        })
    }

    function openFor(item) {
        if (!item)
            return
        if (visible) {
            if (anchorItem === item) {
                close()
            } else {
                anchorItem = item
                modeOverride = ""
                browsingFolder = false
                folderBrowser.close()
                curvedResult = null
                curvedSlots = []
                refreshLayout()
            }
            return
        }
        if (pendingOpen) {
            pendingOpen = false
            return
        }
        anchorItem = item
        modeOverride = ""
        browsingFolder = false
        folderBrowser.close()
        curvedResult = null
        curvedSlots = []
        contextRow = -1
        pendingOpen = true
        updateAnchor()
        if (!DownloadsStack.loading)
            Qt.callLater(openPrepared)
    }

    function openPrepared() {
        if (!pendingOpen || DownloadsStack.loading)
            return
        pendingOpen = false
        refreshLayout()
        sawActivePopupWindow = false
        open()
    }

    function closeWithAnimation() {
        dndTrace("close-requested", { mode: currentMode, fan: fanSlots.length, curved: curvedSlots.length })
        close()
    }

    function enterFolder(row) {
        if (row < 0 || browsingFolder)
            return false
        const data = DownloadsStack.itemData(row)
        if (!data || !data.isDirectory || data.fileUrl === undefined)
            return false
        folderBrowser.close()
        if (!folderBrowser.openFolder(data.fileUrl))
            return false
        browsingFolder = true
        modeOverride = "grid"
        refreshLayout()
        return true
    }

    function leaveFolder() {
        if (!browsingFolder)
            return
        folderBrowser.close()
        browsingFolder = false
        modeOverride = ""
        refreshLayout()
    }

    function folderGoBack() {
        if (!browsingFolder)
            return
        if (folderBrowser.currentUrl.toString() === folderBrowser.rootUrl.toString())
            leaveFolder()
        else
            folderBrowser.goUp()
    }

    function activateBrowserRow(row) {
        if (row < 0)
            return
        const isDirectory = folderBrowser.isDirectoryAt(row)
        if (folderBrowser.openItem(row) && !isDirectory)
            closeWithAnimation()
    }

    function activateRow(row) {
        if (row < 0)
            return
        const data = DownloadsStack.itemData(row)
        if (!data || data.display === undefined)
            return
        if (data.isDirectory) {
            enterFolder(row)
            return
        }
        if (DownloadsStack.openItem(row))
            closeWithAnimation()
    }

    function showInFolder(row) {
        if (row < 0)
            return
        DownloadsStack.openContainingFolder(row)
    }

    function copyRowPath(row) {
        if (row < 0)
            return
        const data = DownloadsStack.itemData(row)
        if (!data || data.fileUrl === undefined)
            return
        clipboardHelper.text = String(data.fileUrl)
        clipboardHelper.selectAll()
        clipboardHelper.copy()
    }

    function activateFanSlot(slot) {
        if (!slot)
            return
        if (slot.more) {
            modeOverride = "grid"
            refreshLayout()
            return
        }
        activateRow(slot.row)
    }

    function activateCurvedSlot(slot) {
        if (!slot)
            return
        if (slot.more) {
            modeOverride = "grid"
            refreshLayout()
            return
        }
        activateRow(slot.row)
    }

    function openContextMenuForRow(row) {
        if (row < 0)
            return
        contextRow = row
        contextBrowser = false
        itemContextMenu.popup()
    }

    function openBrowserContextMenuForRow(row) {
        if (row < 0)
            return
        contextRow = row
        contextBrowser = true
        itemContextMenu.popup()
    }

    Connections {
        target: DownloadsStack
        function onLoadingChanged() {
            if (downloadsPopup.pendingOpen && !DownloadsStack.loading)
                downloadsPopup.openPrepared()
        }
        function onCountChanged() {
            if (downloadsPopup.visible || downloadsPopup.pendingOpen)
                downloadsPopup.refreshLayout()
        }
        function onItemsChanged() {
            if (downloadsPopup.visible || downloadsPopup.pendingOpen)
                downloadsPopup.refreshLayout()
        }
        function onDirectoryExistsChanged() {
            if (downloadsPopup.visible || downloadsPopup.pendingOpen)
                downloadsPopup.refreshLayout()
        }
        function onErrorMessageChanged() {
            if (downloadsPopup.visible || downloadsPopup.pendingOpen)
                downloadsPopup.refreshLayout()
        }
    }

    Connections {
        target: folderBrowser
        function onLoadingChanged() {
            if (downloadsPopup.visible || downloadsPopup.pendingOpen)
                downloadsPopup.refreshLayout()
        }
        function onCountChanged() {
            if (downloadsPopup.visible || downloadsPopup.pendingOpen)
                downloadsPopup.refreshLayout()
        }
        function onCurrentUrlChanged() {
            if (downloadsPopup.visible || downloadsPopup.pendingOpen)
                downloadsPopup.refreshLayout()
        }
        function onErrorMessageChanged() {
            if (downloadsPopup.visible || downloadsPopup.pendingOpen)
                downloadsPopup.refreshLayout()
        }
    }

    Connections {
        target: DockSettings
        function onDownloadsStackModeChanged() {
            if (downloadsPopup.visible && downloadsPopup.modeOverride.length === 0)
                downloadsPopup.refreshLayout()
        }
        function onDownloadsStackCurvedStyleChanged() {
            if (downloadsPopup.visible && downloadsPopup.currentMode === "curved")
                downloadsPopup.refreshLayout()
        }
        function onDownloadsStackCurvedDirectionChanged() {
            if (downloadsPopup.visible && downloadsPopup.currentMode === "curved")
                downloadsPopup.refreshLayout()
        }
        function onDownloadsStackLabelPositionChanged() {
            if (downloadsPopup.visible && downloadsPopup.currentMode === "curved")
                downloadsPopup.refreshLayout()
        }
    }

    Connections {
        target: DockView
        function onScreenGeometryChanged() {
            if (downloadsPopup.visible || downloadsPopup.pendingOpen)
                downloadsPopup.refreshLayout()
        }
        function onEdgeChanged() {
            if (downloadsPopup.visible || downloadsPopup.pendingOpen)
                downloadsPopup.refreshLayout()
        }
    }

    Connections {
        target: downloadsPopup.anchorItem ? downloadsPopup.anchorItem.Window.window : null
        function onXChanged() {
            if (downloadsPopup.visible || downloadsPopup.pendingOpen)
                downloadsPopup.refreshLayout()
        }
        function onYChanged() {
            if (downloadsPopup.visible || downloadsPopup.pendingOpen)
                downloadsPopup.refreshLayout()
        }
        function onWidthChanged() {
            if (downloadsPopup.visible || downloadsPopup.pendingOpen)
                downloadsPopup.refreshLayout()
        }
        function onHeightChanged() {
            if (downloadsPopup.visible || downloadsPopup.pendingOpen)
                downloadsPopup.refreshLayout()
        }
    }

    Connections {
        target: downloadsPopup.contentItem ? downloadsPopup.contentItem.Window.window : null
        function onActiveChanged() {
            if (target.active) {
                downloadsPopup.sawActivePopupWindow = true
            } else if (downloadsPopup.sawActivePopupWindow) {
                downloadsPopup.closeWithAnimation()
            }
        }
    }

    onOpened: {
        pendingArcClear = false
        dndTrace("popup-opened", { mode: currentMode, fan: fanSlots.length, curved: curvedSlots.length })
        sawActivePopupWindow = false
        if (currentMode === "grid" && gridLoader.item && gridLoader.item.gridView) {
            gridLoader.item.gridView.forceLayout()
            gridLoader.item.gridView.forceActiveFocus()
        }
    }

    onClosed: {
        dndTrace("popup-closed", {
            mode: currentMode, fan: fanSlots.length, curved: curvedSlots.length,
            activeDrags: activeArcDrags, policy: closePolicy
        })
        pendingOpen = false
        modeOverride = ""
        browsingFolder = false
        folderBrowser.close()
        if (activeArcDrags > 0) {
            pendingArcClear = true
            dndTrace("arc-clear-deferred",
                { activeDrags: activeArcDrags, fan: fanSlots.length, curved: curvedSlots.length })
        } else {
            clearArcState()
        }
        contextRow = -1
        contextBrowser = false
        sawActivePopupWindow = false
        if (dockRoot && typeof dockRoot.downloadsStackPopupClosed === "function")
            dockRoot.downloadsStackPopupClosed()
    }

    // Diagnostic only: record window activation around a native drag. A popup
    // window that is deactivated by the compositor can close while the drag
    // source still needs to live.
    Connections {
        target: downloadsPopup.contentItem ? downloadsPopup.contentItem.Window.window : null
        function onActiveChanged() {
            downloadsPopup.dndTrace("popup-window-active", {
                active: target.active,
                mode: downloadsPopup.currentMode,
                activeDrags: downloadsPopup.activeArcDrags
            })
        }
    }

    enter: Transition {
        NumberAnimation {
            target: downloadsPopup.contentItem
            property: "opacity"
            from: 0
            to: 1
            duration: Kirigami.Units.longDuration
            easing.type: Easing.OutCubic
        }
    }

    exit: Transition {
        NumberAnimation {
            target: downloadsPopup.contentItem
            property: "opacity"
            from: 1
            to: 0
            duration: Kirigami.Units.shortDuration
            easing.type: Easing.InCubic
        }
    }

    background: Item {
        Kirigami.ShadowedRectangle {
            visible: downloadsPopup.currentMode === "grid"
            anchors.fill: parent
            anchors.margins: downloadsPopup.shadowMargin
            radius: Math.min(DockSettings.cornerRadius, width / 2, height / 2)
            color: downloadsPopup.surfaceColor
            border.width: 1
            border.color: downloadsPopup.outlineColor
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
        id: popupContent
        implicitWidth: Math.max(1, downloadsPopup.requestedPopupWidth
            - downloadsPopup.leftPadding - downloadsPopup.rightPadding)
        implicitHeight: Math.max(1, downloadsPopup.requestedPopupHeight
            - downloadsPopup.topPadding - downloadsPopup.bottomPadding)

        Loader {
            id: gridLoader
            objectName: "downloadsStackGridLoader"
            anchors.fill: parent
            active: downloadsPopup.currentMode === "grid"
            sourceComponent: gridComponent
            onLoaded: {
                if (active && downloadsPopup.visible && item && item.gridView) {
                    item.gridView.forceLayout()
                    item.gridView.forceActiveFocus()
                }
            }
        }

        Item {
            id: fanLayer
            objectName: "downloadsStackFanLayer"
            anchors.fill: parent
            visible: downloadsPopup.currentMode === "fan"

            // The popup window is a rectangle sized for the transformed arc.
            // Empty space inside it is not part of the widget: consume the
            // press and close exactly like a click outside. Card MouseAreas
            // sit above this backdrop and keep their normal activation.
            MouseArea {
                objectName: "downloadsStackFanBackdrop"
                anchors.fill: parent
                z: 0
                acceptedButtons: Qt.AllButtons
                onPressed: downloadsPopup.closeWithAnimation()
            }

            Repeater {
                model: downloadsPopup.fanSlots

                delegate: Item {
                    id: fanCard
                    objectName: "downloadsStackFanCard"
                    required property var modelData
                    required property int index

                    readonly property bool moreSlot: !!modelData.more
                    readonly property bool hovered: fanMouse.containsMouse
                    property bool nativeDragActive: false
                    Component.onDestruction: {
                        downloadsPopup.dndTrace("fan-card-destroyed",
                            { row: modelData.row, index: index, dragging: nativeDragActive })
                        if (nativeDragActive) {
                            nativeDragActive = false
                            downloadsPopup.arcDragFinished()
                        }
                    }
                    readonly property point targetPosition:
                        downloadsPopup.fanResult && downloadsPopup.fanResult.positions[index]
                            ? downloadsPopup.fanResult.positions[index] : Qt.point(0, 0)

                    width: 106
                    height: 124
                    x: targetPosition.x
                    y: targetPosition.y
                    z: hovered ? 20 : 1
                    scale: hovered ? 1.06 : (0.86 + 0.14 * revealProgress)
                    opacity: revealProgress
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.display || ""
                    Accessible.description: moreSlot ? i18n("Show all downloads in a grid")
                        : modelData.isDirectory ? i18n("Folder") : i18n("File")
                    Accessible.focusable: true
                    Accessible.onPressAction: downloadsPopup.activateFanSlot(modelData)

                    property real revealProgress: 0

                    transform: Translate {
                        x: downloadsPopup.fanResult
                            ? (downloadsPopup.fanResult.anchor.x - (fanCard.x + fanCard.width / 2))
                                * (1 - fanCard.revealProgress) : 0
                        y: downloadsPopup.fanResult
                            ? (downloadsPopup.fanResult.anchor.y - (fanCard.y + fanCard.height / 2))
                                * (1 - fanCard.revealProgress) : 0
                    }

                    SequentialAnimation {
                        id: fanRevealAnimation
                        PauseAnimation { duration: fanCard.index * 22 }
                        NumberAnimation {
                            target: fanCard
                            property: "revealProgress"
                            from: 0
                            to: 1
                            duration: 230
                            easing.type: Easing.OutCubic
                        }
                    }

                    Connections {
                        target: downloadsPopup
                        function onOpened() {
                            if (downloadsPopup.currentMode === "fan")
                                fanRevealAnimation.restart()
                        }
                    }
                    Component.onCompleted: if (downloadsPopup.visible) fanRevealAnimation.start()

                    Item {
                        id: fanDragProxy
                        width: 1
                        height: 1
                        Drag.active: fanMouse.drag.active
                        Drag.dragType: Drag.Automatic
                        Drag.supportedActions: Qt.CopyAction
                        Drag.mimeData: fanCard.moreSlot ? ({}) : ({
                            "text/uri-list": String(fanCard.modelData.fileUrl || ""),
                            "text/plain": String(fanCard.modelData.fileUrl || "")
                        })
                        Drag.imageSource: fanCard.moreSlot ? ""
                            : (fanCard.modelData.thumbnailUrl
                                || ("image://icon/" + encodeURIComponent(fanCard.modelData.iconName
                                    || "application-octet-stream")))
                        Drag.hotSpot: Qt.point(32, 32)
                        Drag.onDragStarted: {
                            fanCard.nativeDragActive = true
                            downloadsPopup.arcDragStarted()
                            downloadsPopup.dndTrace("fan-drag-started", {
                                row: fanCard.modelData.row, index: fanCard.index,
                                more: fanCard.moreSlot, mime: fanCard.modelData.mimeType,
                                icon: fanCard.modelData.iconName,
                                thumbnail: !!fanCard.modelData.thumbnailUrl,
                                imageSource: String(Drag.imageSource)
                            })
                        }
                        Drag.onDragFinished: {
                            if (fanCard.nativeDragActive) {
                                fanCard.nativeDragActive = false
                                downloadsPopup.arcDragFinished()
                            }
                            downloadsPopup.dndTrace("fan-drag-finished", {
                                row: fanCard.modelData.row, index: fanCard.index
                            })
                        }
                        Drag.onActiveChanged: {
                            if (!Drag.active && fanCard.nativeDragActive) {
                                fanCard.nativeDragActive = false
                                downloadsPopup.arcDragFinished()
                                downloadsPopup.dndTrace("fan-drag-cancelled", {
                                    row: fanCard.modelData.row, index: fanCard.index
                                })
                            }
                        }
                    }

                    Kirigami.ShadowedRectangle {
                        id: fanTile
                        anchors.top: parent.top
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 86
                        height: 86
                        radius: 14
                        color: fanCard.hovered ? downloadsPopup.hoverSurfaceColor
                            : downloadsPopup.surfaceColor
                        border.width: 1
                        border.color: fanCard.hovered ? downloadsPopup.selectedBorderColor
                            : downloadsPopup.outlineColor
                        shadow.size: fanCard.hovered ? 12 : 7
                        shadow.color: Qt.alpha(Qt.black, 0.28)
                        shadow.yOffset: 3
                    }

                    Image {
                        id: fanThumbnail
                        anchors.centerIn: fanTile
                        width: 72
                        height: 72
                        source: fanCard.modelData.thumbnailUrl || ""
                        sourceSize: Qt.size(Math.ceil(width * Screen.devicePixelRatio),
                                            Math.ceil(height * Screen.devicePixelRatio))
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        cache: true
                        smooth: true
                        visible: status === Image.Ready
                    }

                    Kirigami.Icon {
                        anchors.centerIn: fanTile
                        width: 44
                        height: 44
                        visible: fanThumbnail.status !== Image.Ready
                        source: fanCard.moreSlot ? "view-grid"
                            : (fanCard.modelData.iconName
                                || (fanCard.modelData.isDirectory ? "inode-directory" : "application-octet-stream"))
                        fallback: fanCard.modelData.isDirectory ? "folder" : "application-octet-stream"
                        color: downloadsPopup.foregroundColor
                        Accessible.ignored: true
                    }

                    Rectangle {
                        anchors.top: fanTile.bottom
                        anchors.topMargin: 4
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: parent.width - 6
                        height: parent.height - fanTile.height - 4
                        radius: 7
                        color: Qt.alpha(downloadsPopup.surfaceColor,
                                        fanCard.hovered ? 0.98 : 0.9)
                        border.width: 1
                        border.color: Qt.alpha(downloadsPopup.foregroundColor,
                                               fanCard.hovered ? 0.24 : 0.12)

                        QQC2.Label {
                            objectName: "downloadsStackFanLabel"
                            anchors.fill: parent
                            anchors.margins: 3
                            text: fanCard.modelData.display || ""
                            color: fanCard.hovered ? downloadsPopup.hoverForegroundColor
                                : downloadsPopup.foregroundColor
                            font.pixelSize: Math.max(10, Math.round(Kirigami.Units.gridUnit * 0.62))
                            font.weight: Font.DemiBold
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                    }

                    Rectangle {
                        anchors.fill: fanTile
                        radius: fanTile.radius
                        color: downloadsPopup.selectedSurfaceColor
                        opacity: fanCard.hovered ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: 90 } }
                        z: -1
                    }

                    QQC2.ToolTip {
                        visible: fanMouse.containsMouse && !fanCard.moreSlot
                            && (fanCard.modelData.display || "").length > 0
                        text: fanCard.modelData.display || ""
                        delay: 600
                    }

                    MouseArea {
                        id: fanMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        drag.target: fanDragProxy
                        drag.threshold: 8
                        onPressed: downloadsPopup.dndTrace("fan-press",
                            { row: fanCard.modelData.row, more: fanCard.moreSlot })
                        onClicked: function(mouse) {
                            if (mouse.button === Qt.RightButton && !fanCard.moreSlot)
                                downloadsPopup.openContextMenuForRow(fanCard.modelData.row)
                            else
                                downloadsPopup.activateFanSlot(fanCard.modelData)
                        }
                        onReleased: {
                            fanDragProxy.x = 0
                            fanDragProxy.y = 0
                        }
                    }
                }
            }
        }

        Item {
            id: curvedLayer
            objectName: "downloadsStackCurvedLayer"
            anchors.fill: parent
            visible: downloadsPopup.currentMode === "curved"

            MouseArea {
                objectName: "downloadsStackCurvedBackdrop"
                anchors.fill: parent
                z: 0
                acceptedButtons: Qt.AllButtons
                onPressed: downloadsPopup.closeWithAnimation()
            }

            Repeater {
                model: downloadsPopup.curvedSlots

                delegate: Item {
                    id: curvedRow
                    required property var modelData
                    required property int index

                    readonly property bool moreSlot: !!modelData.more
                    readonly property bool classic: downloadsPopup.curvedStyle === "classic"
                    property bool nativeDragActive: false
                    Component.onDestruction: {
                        downloadsPopup.dndTrace("curved-card-destroyed",
                            { row: modelData.row, index: index, dragging: nativeDragActive })
                        if (nativeDragActive) {
                            nativeDragActive = false
                            downloadsPopup.arcDragFinished()
                        }
                    }
                    readonly property bool hovered: curvedMouse.containsMouse
                    readonly property bool labelLeft: downloadsPopup.curvedResult
                        ? downloadsPopup.curvedResult.labelSide === "left" : false
                    readonly property var rowPosition:
                        downloadsPopup.curvedResult && downloadsPopup.curvedResult.positions[index]
                            ? downloadsPopup.curvedResult.positions[index] : null
                    readonly property point targetPosition:
                        rowPosition ? Qt.point(rowPosition.x, rowPosition.y) : Qt.point(0, 0)
                    readonly property real pivotX: rowPosition ? rowPosition.pivotX : width / 2
                    readonly property real pivotY: rowPosition ? rowPosition.pivotY : height / 2
                    readonly property real finalRotation: rowPosition ? rowPosition.rotation : 0

                    objectName: "downloadsStackCurvedRow"
                    width: rowPosition ? rowPosition.width
                        : (classic ? downloadsPopup.classicIconSize + downloadsPopup.classicLabelGap + 120 : 224)
                    height: rowPosition ? rowPosition.height
                        : (classic ? downloadsPopup.classicIconSize : 52)
                    x: targetPosition.x
                    y: targetPosition.y
                    z: hovered ? 20 : 1
                    opacity: revealProgress
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.display || ""
                    Accessible.description: moreSlot ? i18n("Show all downloads in a grid")
                        : modelData.isDirectory ? i18n("Folder") : i18n("File")
                    Accessible.focusable: true
                    Accessible.onPressAction: downloadsPopup.activateCurvedSlot(modelData)

                    property real revealProgress: 0

                    transform: [
                        Rotation {
                            origin.x: curvedRow.pivotX
                            origin.y: curvedRow.pivotY
                            angle: curvedRow.finalRotation * curvedRow.revealProgress
                        },
                        Translate {
                            x: downloadsPopup.curvedResult
                                ? (downloadsPopup.curvedResult.anchor.x - (curvedRow.x + curvedRow.pivotX))
                                    * (1 - curvedRow.revealProgress) : 0
                            y: downloadsPopup.curvedResult
                                ? (downloadsPopup.curvedResult.anchor.y - (curvedRow.y + curvedRow.pivotY))
                                    * (1 - curvedRow.revealProgress) : 0
                        }
                    ]

                    SequentialAnimation {
                        id: curvedRevealAnimation
                        PauseAnimation { duration: curvedRow.index * 26 }
                        NumberAnimation {
                            target: curvedRow
                            property: "revealProgress"
                            from: 0
                            to: 1
                            duration: 240
                            easing.type: Easing.OutCubic
                        }
                    }

                    Connections {
                        target: downloadsPopup
                        function onOpened() {
                            if (downloadsPopup.currentMode === "curved")
                                curvedRevealAnimation.restart()
                        }
                    }
                    Component.onCompleted: if (downloadsPopup.visible) curvedRevealAnimation.start()

                    Item {
                        id: curvedDragProxy
                        width: 1
                        height: 1
                        Drag.active: curvedMouse.drag.active
                        Drag.dragType: Drag.Automatic
                        Drag.supportedActions: Qt.CopyAction
                        Drag.mimeData: curvedRow.moreSlot ? ({}) : ({
                            "text/uri-list": String(curvedRow.modelData.fileUrl || ""),
                            "text/plain": String(curvedRow.modelData.fileUrl || "")
                        })
                        Drag.imageSource: curvedRow.moreSlot ? ""
                            : (curvedRow.modelData.thumbnailUrl
                                || ("image://icon/" + encodeURIComponent(curvedRow.modelData.iconName
                                    || "application-octet-stream")))
                        Drag.hotSpot: Qt.point(
                            curvedRow.classic ? downloadsPopup.classicIconSize / 2 : 32,
                            curvedRow.height / 2)
                        Drag.onDragStarted: {
                            curvedRow.nativeDragActive = true
                            downloadsPopup.arcDragStarted()
                            downloadsPopup.dndTrace("curved-drag-started", {
                                row: curvedRow.modelData.row, index: curvedRow.index,
                                more: curvedRow.moreSlot, mime: curvedRow.modelData.mimeType,
                                icon: curvedRow.modelData.iconName,
                                thumbnail: !!curvedRow.modelData.thumbnailUrl,
                                imageSource: String(Drag.imageSource)
                            })
                        }
                        Drag.onDragFinished: {
                            if (curvedRow.nativeDragActive) {
                                curvedRow.nativeDragActive = false
                                downloadsPopup.arcDragFinished()
                            }
                            downloadsPopup.dndTrace("curved-drag-finished", {
                                row: curvedRow.modelData.row, index: curvedRow.index
                            })
                        }
                        Drag.onActiveChanged: {
                            if (!Drag.active && curvedRow.nativeDragActive) {
                                curvedRow.nativeDragActive = false
                                downloadsPopup.arcDragFinished()
                                downloadsPopup.dndTrace("curved-drag-cancelled", {
                                    row: curvedRow.modelData.row, index: curvedRow.index
                                })
                            }
                        }
                    }

                    // Cards: the accepted compact card with icon and name.
                    Item {
                        id: cardsVisual
                        anchors.fill: parent
                        visible: !curvedRow.classic

                        Kirigami.ShadowedRectangle {
                            anchors.fill: parent
                            radius: 12
                            color: curvedRow.hovered ? downloadsPopup.hoverSurfaceColor
                                : downloadsPopup.surfaceColor
                            border.width: 1
                            border.color: curvedRow.hovered ? downloadsPopup.selectedBorderColor
                                : downloadsPopup.outlineColor
                            shadow.size: curvedRow.hovered ? 12 : 6
                            shadow.color: Qt.alpha(Qt.black, 0.25)
                            shadow.yOffset: 2
                        }

                        Item {
                            id: curvedThumbFrame
                            anchors.left: parent.left
                            anchors.leftMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            width: 36
                            height: 36

                            Image {
                                id: curvedThumbnail
                                anchors.fill: parent
                                source: curvedRow.modelData.thumbnailUrl || ""
                                sourceSize: Qt.size(Math.ceil(width * Screen.devicePixelRatio),
                                                    Math.ceil(height * Screen.devicePixelRatio))
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                cache: true
                                smooth: true
                                visible: status === Image.Ready
                            }

                            Kirigami.Icon {
                                anchors.centerIn: parent
                                width: 28
                                height: 28
                                visible: curvedThumbnail.status !== Image.Ready
                                source: curvedRow.moreSlot ? "view-grid"
                                    : (curvedRow.modelData.iconName
                                        || (curvedRow.modelData.isDirectory ? "inode-directory" : "application-octet-stream"))
                                fallback: curvedRow.modelData.isDirectory ? "folder" : "application-octet-stream"
                                color: downloadsPopup.foregroundColor
                                Accessible.ignored: true
                            }
                        }

                        QQC2.Label {
                            objectName: "downloadsStackCurvedCardsLabel"
                            anchors.left: curvedThumbFrame.right
                            anchors.leftMargin: 8
                            anchors.right: parent.right
                            anchors.rightMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            text: curvedRow.modelData.display || ""
                            color: curvedRow.hovered ? downloadsPopup.hoverForegroundColor
                                : downloadsPopup.foregroundColor
                            font.pixelSize: Math.max(10, Math.round(Kirigami.Units.gridUnit * 0.64))
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                            wrapMode: Text.NoWrap
                            renderType: Text.QtRendering
                            renderTypeQuality: Text.VeryHighRenderTypeQuality
                        }
                    }

                    // Classic: a large standalone icon and a compact,
                    // variable-width name pill, close to the macOS stack.
                    Item {
                        id: classicVisual
                        anchors.fill: parent
                        visible: curvedRow.classic

                        Kirigami.ShadowedRectangle {
                            visible: curvedRow.moreSlot
                            anchors.centerIn: classicIconFrame
                            width: Math.round(downloadsPopup.classicIconSize * 0.94)
                            height: width
                            radius: width / 2
                            color: downloadsPopup.surfaceColor
                            border.width: 1
                            border.color: downloadsPopup.outlineColor
                            shadow.size: curvedRow.hovered ? 7 : 4
                            shadow.color: Qt.alpha(Qt.black, 0.28)
                            shadow.yOffset: 1
                            z: -2
                        }

                        MultiEffect {
                            source: classicIconFrame
                            anchors.fill: classicIconFrame
                            z: -1
                            shadowEnabled: true
                            shadowColor: "#000000"
                            shadowBlur: 0.38
                            shadowVerticalOffset: 2
                            shadowOpacity: 0.5
                            autoPaddingEnabled: true
                        }

                        Item {
                            id: classicIconFrame
                            objectName: "downloadsStackCurvedIcon"
                            x: curvedRow.labelLeft ? parent.width - width : 0
                            y: (parent.height - height) / 2
                            width: downloadsPopup.classicIconSize
                            height: width
                            scale: curvedRow.hovered ? 1.035 : 1
                            Behavior on scale { NumberAnimation { duration: 90 } }

                            Image {
                                id: classicThumbnail
                                anchors.fill: parent
                                source: curvedRow.modelData.thumbnailUrl || ""
                                sourceSize: Qt.size(
                                    Math.ceil(width * 2 * Screen.devicePixelRatio),
                                    Math.ceil(height * 2 * Screen.devicePixelRatio))
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                cache: true
                                smooth: true
                                visible: status === Image.Ready
                            }

                            Kirigami.Icon {
                                anchors.fill: parent
                                visible: classicThumbnail.status !== Image.Ready
                                source: curvedRow.moreSlot ? "view-grid"
                                    : (curvedRow.modelData.iconName
                                        || (curvedRow.modelData.isDirectory ? "inode-directory" : "application-octet-stream"))
                                fallback: curvedRow.modelData.isDirectory ? "folder" : "application-octet-stream"
                                color: downloadsPopup.foregroundColor
                                Accessible.ignored: true
                            }
                        }

                        Kirigami.ShadowedRectangle {
                            id: classicLabelPill
                            objectName: "downloadsStackCurvedLabel"
                            x: curvedRow.labelLeft ? 0
                                : downloadsPopup.classicIconSize + downloadsPopup.classicLabelGap
                            y: (parent.height - height) / 2
                            width: Math.max(1, parent.width - downloadsPopup.classicIconSize
                                - downloadsPopup.classicLabelGap)
                            height: downloadsPopup.classicLabelHeight
                            radius: height / 2
                            color: curvedRow.hovered ? downloadsPopup.hoverSurfaceColor
                                : downloadsPopup.surfaceColor
                            border.width: 1
                            border.color: curvedRow.hovered ? downloadsPopup.selectedBorderColor
                                : downloadsPopup.outlineColor
                            shadow.size: curvedRow.hovered ? 6 : 4
                            shadow.color: Qt.alpha(Qt.black, 0.22)
                            shadow.yOffset: 1

                            QQC2.Label {
                                objectName: "downloadsStackCurvedClassicLabel"
                                anchors.fill: parent
                                anchors.leftMargin: downloadsPopup.classicLabelPadding
                                anchors.rightMargin: downloadsPopup.classicLabelPadding
                                text: curvedRow.modelData.display || ""
                                color: curvedRow.hovered ? downloadsPopup.hoverForegroundColor
                                    : downloadsPopup.foregroundColor
                                font.pixelSize: downloadsPopup.classicLabelFontSize
                                font.weight: Font.DemiBold
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                elide: Text.ElideRight
                                wrapMode: Text.NoWrap
                                renderType: Text.QtRendering
                                renderTypeQuality: Text.VeryHighRenderTypeQuality
                            }
                        }
                    }

                    QQC2.ToolTip {
                        visible: curvedMouse.containsMouse && !curvedRow.moreSlot
                            && (curvedRow.modelData.display || "").length > 0
                        text: curvedRow.modelData.display || ""
                        delay: 600
                    }

                    MouseArea {
                        id: curvedMouse
                        onPressed: downloadsPopup.dndTrace("curved-press",
                            { row: curvedRow.modelData.row, more: curvedRow.moreSlot })
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        drag.target: curvedDragProxy
                        drag.threshold: 8
                        onClicked: function(mouse) {
                            if (mouse.button === Qt.RightButton && !curvedRow.moreSlot)
                                downloadsPopup.openContextMenuForRow(curvedRow.modelData.row)
                            else
                                downloadsPopup.activateCurvedSlot(curvedRow.modelData)
                        }
                        onReleased: {
                            curvedDragProxy.x = 0
                            curvedDragProxy.y = 0
                        }
                    }
                }
            }
        }

        TextEdit {
            id: clipboardHelper
            visible: false
            width: 1
            height: 1
        }
    }

    Component {
        id: gridComponent

        Item {
            id: gridPage
            anchors.fill: parent
            property var gridView: grid

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                Item {
                    id: header
                    Layout.fillWidth: true
                    Layout.preferredHeight: downloadsPopup.gridHeaderHeight
                    Layout.minimumHeight: downloadsPopup.gridHeaderHeight

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 4
                        anchors.rightMargin: 4
                        spacing: Kirigami.Units.smallSpacing

                        QQC2.ToolButton {
                            objectName: "downloadsStackFolderBack"
                            visible: downloadsPopup.browsingFolder
                            Layout.preferredWidth: visible ? implicitWidth : 0
                            Layout.preferredHeight: 28
                            icon.name: "go-previous"
                            display: QQC2.AbstractButton.IconOnly
                            text: i18n("Back")
                            Accessible.name: text
                            onClicked: downloadsPopup.folderGoBack()
                        }

                        Kirigami.Icon {
                            Layout.preferredWidth: 28
                            Layout.preferredHeight: 28
                            Layout.alignment: Qt.AlignVCenter
                            source: downloadsPopup.browsingFolder ? "inode-directory" : "folder-download"
                            fallback: "folder"
                            color: downloadsPopup.foregroundColor
                            Accessible.ignored: true
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            spacing: 0

                            QQC2.Label {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                text: downloadsPopup.currentTitle
                                color: downloadsPopup.foregroundColor
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }
                            QQC2.Label {
                                objectName: "downloadsStackStatus"
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                text: downloadsPopup.headerStatusText
                                color: Qt.alpha(downloadsPopup.foregroundColor, 0.72)
                                font.pixelSize: Math.max(10, Math.round(Kirigami.Units.gridUnit * 0.6))
                                elide: Text.ElideRight

                                QQC2.ToolTip {
                                    visible: statusHover.containsMouse && !downloadsPopup.browsingFolder
                                        && DownloadsStack.activeDownload
                                    delay: 600
                                    text: DownloadsStack.progressKnown
                                        ? i18n("Application-reported aggregate progress for browser download activity. It is not assigned to a specific file.")
                                        : i18n("A download looks active, but no application reported a reliable percentage.")
                                }
                                MouseArea {
                                    id: statusHover
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    acceptedButtons: Qt.NoButton
                                }
                            }
                        }

                        QQC2.ToolButton {
                            objectName: "downloadsStackOpenFolder"
                            icon.name: "document-open"
                            display: QQC2.AbstractButton.IconOnly
                            text: downloadsPopup.browsingFolder
                                ? i18n("Open this folder in the file manager")
                                : i18n("Open Downloads in the file manager")
                            Accessible.name: text
                            enabled: downloadsPopup.browsingFolder || DownloadsStack.directoryExists
                            onClicked: {
                                if (downloadsPopup.browsingFolder)
                                    folderBrowser.openCurrentFolder()
                                else
                                    DownloadsStack.openDownloadsFolder()
                                downloadsPopup.closeWithAnimation()
                            }
                        }
                        QQC2.ToolButton {
                            objectName: "downloadsStackClose"
                            icon.name: "window-close"
                            display: QQC2.AbstractButton.IconOnly
                            text: i18n("Close")
                            Accessible.name: text
                            onClicked: downloadsPopup.closeWithAnimation()
                        }
                    }

                    Rectangle {
                        visible: downloadsPopup.popupShowsProgress
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: 3
                        color: Qt.alpha(downloadsPopup.foregroundColor, 0.12)

                        Rectangle {
                            visible: DownloadsStack.progressKnown
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: parent.width * Math.max(0, Math.min(1, DownloadsStack.progress))
                            color: Kirigami.Theme.highlightColor
                            Behavior on width { NumberAnimation { duration: Kirigami.Units.shortDuration } }
                        }
                        Rectangle {
                            visible: !DownloadsStack.progressKnown
                            width: parent.width * 0.24
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            radius: 1.5
                            color: Kirigami.Theme.highlightColor
                            SequentialAnimation on x {
                                running: parent.visible
                                loops: Animation.Infinite
                                NumberAnimation {
                                    from: 0
                                    to: parent.width * 0.76
                                    duration: 1200
                                    easing.type: Easing.InOutSine
                                }
                                NumberAnimation {
                                    from: parent.width * 0.76
                                    to: 0
                                    duration: 1200
                                    easing.type: Easing.InOutSine
                                }
                            }
                        }
                    }
                }

                Item {
                    id: gridBody
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredHeight: downloadsPopup.gridVisibleRows * downloadsPopup.gridCellHeight
                    Layout.minimumHeight: downloadsPopup.gridCellHeight
                    clip: true

                    GridView {
                        id: grid
                        objectName: "downloadsStackGrid"
                        anchors.fill: parent
                        visible: !downloadsPopup.browsingFolder
                            && DownloadsStack.count > 0 && !DownloadsStack.loading
                        cellWidth: downloadsPopup.gridCellWidth
                        cellHeight: downloadsPopup.gridCellHeight
                        model: DownloadsStack
                        clip: true
                        reuseItems: true
                        keyNavigationEnabled: true
                        focus: true
                        property int hoveredIndex: -1
                        property bool keyboardSelectionActive: false

                        onCountChanged: {
                            if (count > 0 && currentIndex < 0)
                                currentIndex = 0
                            if (count === 0) {
                                hoveredIndex = -1
                                keyboardSelectionActive = false
                            } else if (currentIndex >= count) {
                                currentIndex = count - 1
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
                                    nextIndex = Math.max(0, nextIndex - Math.max(1, Math.floor(width / cellWidth)))
                                else if (event.key === Qt.Key_Down)
                                    nextIndex = Math.min(count - 1,
                                        nextIndex + Math.max(1, Math.floor(width / cellWidth)))
                                if (count > 0)
                                    currentIndex = nextIndex
                                event.accepted = true
                            } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                                downloadsPopup.activateRow(currentIndex)
                                event.accepted = true
                            } else if (event.key === Qt.Key_Menu) {
                                downloadsPopup.openContextMenuForRow(currentIndex)
                                event.accepted = true
                            } else if (event.key === Qt.Key_Escape) {
                                downloadsPopup.closeWithAnimation()
                                event.accepted = true
                            }
                        }

                        QQC2.ScrollBar.vertical: QQC2.ScrollBar {
                            id: downloadsScrollBar
                            policy: QQC2.ScrollBar.AsNeeded
                            width: Kirigami.Units.smallSpacing
                            padding: 0
                            background: Rectangle {
                                color: Qt.alpha(downloadsPopup.foregroundColor, 0.06)
                                radius: width / 2
                                visible: downloadsScrollBar.size < 1
                            }
                            contentItem: Rectangle {
                                implicitWidth: Kirigami.Units.smallSpacing
                                implicitHeight: Kirigami.Units.gridUnit * 2
                                radius: width / 2
                                color: downloadsScrollBar.pressed
                                    ? Qt.alpha(downloadsPopup.foregroundColor, 0.65)
                                    : Qt.alpha(downloadsPopup.foregroundColor,
                                        downloadsScrollBar.hovered ? 0.45 : 0.28)
                            }
                        }

                        delegate: Item {
                            id: gridTile
                            required property int index
                            required property string display
                            required property url fileUrl
                            required property string iconName
                            required property bool isDirectory
                            required property string thumbnailUrl
                            required property string mimeType

                            readonly property bool hovered: grid.hoveredIndex === index
                            readonly property bool keyboardSelected:
                                !hovered && grid.keyboardSelectionActive && grid.currentIndex === index
                            property bool nativeDragActive: false
                            Component.onDestruction: {
                                downloadsPopup.dndTrace("grid-tile-destroyed",
                                    { row: index, dragging: nativeDragActive })
                                if (nativeDragActive) {
                                    nativeDragActive = false
                                    downloadsPopup.arcDragFinished()
                                }
                            }

                            width: grid.cellWidth
                            height: grid.cellHeight
                            Accessible.role: Accessible.Button
                            Accessible.name: display
                            Accessible.description: isDirectory ? i18n("Folder") : i18n("File")
                            Accessible.focusable: true
                            Accessible.onPressAction: downloadsPopup.activateRow(index)

                            Item {
                                id: gridDragProxy
                                width: 1
                                height: 1
                                Drag.active: gridMouse.drag.active
                                Drag.dragType: Drag.Automatic
                                Drag.supportedActions: Qt.CopyAction
                                Drag.mimeData: ({
                                    "text/uri-list": String(fileUrl),
                                    "text/plain": String(fileUrl)
                                })
                                Drag.imageSource: thumbnailUrl
                                    || ("image://icon/" + encodeURIComponent(iconName
                                        || "application-octet-stream"))
                                Drag.hotSpot: Qt.point(32, 32)
                                Drag.onDragStarted: {
                                    gridTile.nativeDragActive = true
                                    downloadsPopup.arcDragStarted()
                                    downloadsPopup.dndTrace("grid-drag-started", {
                                        row: gridTile.index, mime: gridTile.mimeType,
                                        icon: gridTile.iconName,
                                        thumbnail: !!gridTile.thumbnailUrl,
                                        imageSource: String(Drag.imageSource)
                                    })
                                }
                                Drag.onDragFinished: {
                                    if (gridTile.nativeDragActive) {
                                        gridTile.nativeDragActive = false
                                        downloadsPopup.arcDragFinished()
                                    }
                                    downloadsPopup.dndTrace("grid-drag-finished",
                                        { row: gridTile.index })
                                }
                                Drag.onActiveChanged: {
                                    if (!Drag.active && gridTile.nativeDragActive) {
                                        gridTile.nativeDragActive = false
                                        downloadsPopup.arcDragFinished()
                                        downloadsPopup.dndTrace("grid-drag-cancelled",
                                            { row: gridTile.index })
                                    }
                                }
                            }

                            Kirigami.ShadowedRectangle {
                                id: tileSurface
                                anchors.top: parent.top
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: 82
                                height: 82
                                radius: downloadsPopup.cellRadius
                                color: gridTile.hovered ? downloadsPopup.hoverSurfaceColor
                                    : gridTile.keyboardSelected ? downloadsPopup.selectedSurfaceColor
                                    : "transparent"
                                border.width: gridTile.keyboardSelected ? 1 : 0
                                border.color: downloadsPopup.selectedBorderColor
                                shadow.size: gridTile.hovered ? 9 : 0
                                shadow.color: Qt.alpha(Qt.black, 0.22)
                                shadow.yOffset: 2
                            }

                            Image {
                                id: gridThumbnail
                                anchors.centerIn: tileSurface
                                width: 70
                                height: 70
                                source: gridTile.thumbnailUrl || ""
                                sourceSize: Qt.size(Math.ceil(width * Screen.devicePixelRatio),
                                                    Math.ceil(height * Screen.devicePixelRatio))
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                cache: true
                                smooth: true
                                visible: status === Image.Ready
                            }

                            Kirigami.Icon {
                                anchors.centerIn: tileSurface
                                width: 44
                                height: 44
                                visible: gridThumbnail.status !== Image.Ready
                                source: gridTile.iconName
                                    || (gridTile.isDirectory ? "inode-directory" : "application-octet-stream")
                                fallback: gridTile.isDirectory ? "folder" : "application-octet-stream"
                                color: downloadsPopup.foregroundColor
                                Accessible.ignored: true
                            }

                            QQC2.Label {
                                objectName: "downloadsStackGridFilename"
                                anchors.top: tileSurface.bottom
                                anchors.topMargin: 4
                                width: parent.width - Kirigami.Units.smallSpacing * 2
                                anchors.horizontalCenter: parent.horizontalCenter
                                height: parent.height - tileSurface.height - 4
                                text: gridTile.display
                                color: gridTile.hovered ? downloadsPopup.hoverForegroundColor
                                    : gridTile.keyboardSelected ? downloadsPopup.selectedForegroundColor
                                    : downloadsPopup.foregroundColor
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignTop
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                font.pixelSize: Math.max(10, Math.round(Kirigami.Units.gridUnit * 0.62))
                            }

                            QQC2.ToolTip {
                                visible: gridMouse.containsMouse && display.length > 0
                                text: display
                                delay: 600
                            }

                            MouseArea {
                                id: gridMouse
                                onPressed: downloadsPopup.dndTrace("grid-press",
                                    { row: gridTile.index })
                                objectName: "downloadsStackGridCell"
                                anchors.fill: parent
                                hoverEnabled: true
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                drag.target: gridDragProxy
                                drag.threshold: 8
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
                                    if (mouse.button === Qt.RightButton)
                                        downloadsPopup.openContextMenuForRow(index)
                                    else
                                        downloadsPopup.activateRow(index)
                                }
                                onReleased: {
                                    gridDragProxy.x = 0
                                    gridDragProxy.y = 0
                                }
                            }
                        }
                    }

                    GridView {
                        id: folderGrid
                        objectName: "downloadsStackFolderGrid"
                        anchors.fill: parent
                        visible: downloadsPopup.browsingFolder && folderBrowser.count > 0
                            && !folderBrowser.loading
                        cellWidth: downloadsPopup.gridCellWidth
                        cellHeight: downloadsPopup.gridCellHeight
                        model: folderBrowser
                        clip: true
                        reuseItems: true
                        keyNavigationEnabled: true
                        property int hoveredIndex: -1
                        property bool keyboardSelectionActive: false

                        onCountChanged: {
                            if (count > 0 && currentIndex < 0)
                                currentIndex = 0
                            if (count === 0) {
                                hoveredIndex = -1
                                keyboardSelectionActive = false
                            } else if (currentIndex >= count) {
                                currentIndex = count - 1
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
                                    nextIndex = Math.max(0,
                                        nextIndex - Math.max(1, Math.floor(width / cellWidth)))
                                else if (event.key === Qt.Key_Down)
                                    nextIndex = Math.min(count - 1,
                                        nextIndex + Math.max(1, Math.floor(width / cellWidth)))
                                if (count > 0)
                                    currentIndex = nextIndex
                                event.accepted = true
                            } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                                downloadsPopup.activateBrowserRow(currentIndex)
                                event.accepted = true
                            } else if (event.key === Qt.Key_Menu) {
                                downloadsPopup.openBrowserContextMenuForRow(currentIndex)
                                event.accepted = true
                            } else if (event.key === Qt.Key_Escape) {
                                downloadsPopup.closeWithAnimation()
                                event.accepted = true
                            }
                        }

                        QQC2.ScrollBar.vertical: QQC2.ScrollBar {
                            id: folderScrollBar
                            policy: QQC2.ScrollBar.AsNeeded
                            width: Kirigami.Units.smallSpacing
                            padding: 0
                            background: Rectangle {
                                color: Qt.alpha(downloadsPopup.foregroundColor, 0.06)
                                radius: width / 2
                                visible: folderScrollBar.size < 1
                            }
                            contentItem: Rectangle {
                                implicitWidth: Kirigami.Units.smallSpacing
                                implicitHeight: Kirigami.Units.gridUnit * 2
                                radius: width / 2
                                color: folderScrollBar.pressed
                                    ? Qt.alpha(downloadsPopup.foregroundColor, 0.65)
                                    : Qt.alpha(downloadsPopup.foregroundColor,
                                        folderScrollBar.hovered ? 0.45 : 0.28)
                            }
                        }

                        delegate: Item {
                            id: folderTile
                            required property int index
                            required property string display
                            required property url fileUrl
                            required property string iconName
                            required property bool isDirectory

                            readonly property bool hovered: folderGrid.hoveredIndex === index
                            readonly property bool keyboardSelected:
                                !hovered && folderGrid.keyboardSelectionActive
                                    && folderGrid.currentIndex === index

                            width: folderGrid.cellWidth
                            height: folderGrid.cellHeight
                            Accessible.role: Accessible.Button
                            Accessible.name: display
                            Accessible.description: isDirectory ? i18n("Folder") : i18n("File")
                            Accessible.focusable: true
                            Accessible.onPressAction: downloadsPopup.activateBrowserRow(index)

                            Item {
                                id: folderDragProxy
                                width: 1
                                height: 1
                                Drag.active: folderMouse.drag.active
                                Drag.dragType: Drag.Automatic
                                Drag.supportedActions: Qt.CopyAction
                                Drag.mimeData: ({
                                    "text/uri-list": String(fileUrl),
                                    "text/plain": String(fileUrl)
                                })
                                Drag.imageSource: "image://icon/"
                                    + encodeURIComponent(iconName || "application-octet-stream")
                                Drag.hotSpot: Qt.point(32, 32)
                            }

                            Kirigami.ShadowedRectangle {
                                id: folderTileSurface
                                anchors.top: parent.top
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: 82
                                height: 82
                                radius: downloadsPopup.cellRadius
                                color: folderTile.hovered ? downloadsPopup.hoverSurfaceColor
                                    : folderTile.keyboardSelected ? downloadsPopup.selectedSurfaceColor
                                    : "transparent"
                                border.width: folderTile.keyboardSelected ? 1 : 0
                                border.color: downloadsPopup.selectedBorderColor
                                shadow.size: folderTile.hovered ? 9 : 0
                                shadow.color: Qt.alpha(Qt.black, 0.22)
                                shadow.yOffset: 2
                            }

                            Kirigami.Icon {
                                anchors.centerIn: folderTileSurface
                                width: 54
                                height: 54
                                source: folderTile.iconName
                                    || (folderTile.isDirectory ? "inode-directory" : "application-octet-stream")
                                fallback: folderTile.isDirectory ? "folder" : "application-octet-stream"
                                color: downloadsPopup.foregroundColor
                                Accessible.ignored: true
                            }

                            QQC2.Label {
                                objectName: "downloadsStackFolderFilename"
                                anchors.top: folderTileSurface.bottom
                                anchors.topMargin: 4
                                width: parent.width - Kirigami.Units.smallSpacing * 2
                                anchors.horizontalCenter: parent.horizontalCenter
                                height: parent.height - folderTileSurface.height - 4
                                text: folderTile.display
                                color: folderTile.hovered ? downloadsPopup.hoverForegroundColor
                                    : folderTile.keyboardSelected ? downloadsPopup.selectedForegroundColor
                                    : downloadsPopup.foregroundColor
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignTop
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                font.pixelSize: Math.max(10, Math.round(Kirigami.Units.gridUnit * 0.62))
                            }

                            QQC2.ToolTip {
                                visible: folderMouse.containsMouse && display.length > 0
                                text: display
                                delay: 600
                            }

                            MouseArea {
                                id: folderMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                drag.target: folderDragProxy
                                drag.threshold: 8
                                onEntered: {
                                    folderGrid.hoveredIndex = index
                                    folderGrid.keyboardSelectionActive = false
                                    folderGrid.currentIndex = index
                                }
                                onPositionChanged: {
                                    folderGrid.hoveredIndex = index
                                    folderGrid.keyboardSelectionActive = false
                                    folderGrid.currentIndex = index
                                }
                                onExited: {
                                    if (folderGrid.hoveredIndex === index)
                                        folderGrid.hoveredIndex = -1
                                }
                                onClicked: function(mouse) {
                                    if (mouse.button === Qt.RightButton)
                                        downloadsPopup.openBrowserContextMenuForRow(index)
                                    else
                                        downloadsPopup.activateBrowserRow(index)
                                }
                                onReleased: {
                                    folderDragProxy.x = 0
                                    folderDragProxy.y = 0
                                }
                            }
                        }
                    }

                    Column {
                        anchors.centerIn: parent
                        spacing: Kirigami.Units.smallSpacing
                        visible: !downloadsPopup.browsingFolder && DownloadsStack.loading
                        QQC2.BusyIndicator {
                            anchors.horizontalCenter: parent.horizontalCenter
                            running: parent.visible
                            width: 32
                            height: 32
                        }
                        QQC2.Label {
                            text: i18n("Loading downloads…")
                            color: downloadsPopup.foregroundColor
                        }
                    }

                    Column {
                        anchors.centerIn: parent
                        spacing: Kirigami.Units.smallSpacing
                        visible: downloadsPopup.browsingFolder && folderBrowser.loading
                        QQC2.BusyIndicator {
                            anchors.horizontalCenter: parent.horizontalCenter
                            running: parent.visible
                            width: 32
                            height: 32
                        }
                        QQC2.Label {
                            text: i18n("Loading folder contents…")
                            color: downloadsPopup.foregroundColor
                        }
                    }

                    Column {
                        anchors.centerIn: parent
                        spacing: Kirigami.Units.smallSpacing
                        visible: downloadsPopup.browsingFolder && !folderBrowser.loading
                            && folderBrowser.errorMessage.length > 0
                        Kirigami.Icon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 40
                            height: 40
                            source: "dialog-error"
                            color: downloadsPopup.foregroundColor
                            opacity: 0.75
                            Accessible.ignored: true
                        }
                        QQC2.Label {
                            text: folderBrowser.errorMessage
                            color: downloadsPopup.foregroundColor
                        }
                    }

                    Column {
                        anchors.centerIn: parent
                        spacing: Kirigami.Units.smallSpacing
                        visible: downloadsPopup.browsingFolder && !folderBrowser.loading
                            && folderBrowser.errorMessage.length === 0 && folderBrowser.count === 0
                        Kirigami.Icon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 40
                            height: 40
                            source: "folder"
                            color: downloadsPopup.foregroundColor
                            opacity: 0.75
                            Accessible.ignored: true
                        }
                        QQC2.Label {
                            text: i18n("This folder is empty")
                            color: downloadsPopup.foregroundColor
                        }
                    }

                    Column {
                        anchors.centerIn: parent
                        spacing: Kirigami.Units.smallSpacing
                        visible: !downloadsPopup.browsingFolder && !DownloadsStack.loading
                            && !DownloadsStack.directoryExists
                        Kirigami.Icon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 40
                            height: 40
                            source: "folder-download"
                            fallback: "folder"
                            color: downloadsPopup.foregroundColor
                            opacity: 0.75
                            Accessible.ignored: true
                        }
                        QQC2.Label {
                            text: i18n("The Downloads folder is not available")
                            color: downloadsPopup.foregroundColor
                        }
                        QQC2.Label {
                            text: i18n("It will appear here automatically when the folder is available again.")
                            color: Qt.alpha(downloadsPopup.foregroundColor, 0.7)
                            font.pixelSize: Math.max(10, Math.round(Kirigami.Units.gridUnit * 0.6))
                        }
                    }

                    Column {
                        anchors.centerIn: parent
                        spacing: Kirigami.Units.smallSpacing
                        visible: !downloadsPopup.browsingFolder && !DownloadsStack.loading
                            && DownloadsStack.directoryExists && DownloadsStack.count === 0
                            && DownloadsStack.errorMessage.length === 0
                        Kirigami.Icon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 40
                            height: 40
                            source: "folder-download"
                            fallback: "folder"
                            color: downloadsPopup.foregroundColor
                            opacity: 0.75
                            Accessible.ignored: true
                        }
                        QQC2.Label {
                            text: i18n("No downloads yet")
                            color: downloadsPopup.foregroundColor
                        }
                    }
                }

                QQC2.Label {
                    objectName: "downloadsStackFooter"
                    visible: downloadsPopup.footerText.length > 0
                    Layout.fillWidth: true
                    Layout.preferredHeight: visible ? downloadsPopup.gridFooterHeight : 0
                    Layout.leftMargin: 4
                    Layout.rightMargin: 4
                    text: downloadsPopup.footerText
                    color: DownloadsStack.errorMessage.length > 0
                        ? Kirigami.Theme.negativeTextColor : Qt.alpha(downloadsPopup.foregroundColor, 0.72)
                    font.pixelSize: Math.max(10, Math.round(Kirigami.Units.gridUnit * 0.6))
                    wrapMode: Text.Wrap
                    elide: Text.ElideRight
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }

    QQC2.Menu {
        id: itemContextMenu
        objectName: "downloadsStackItemContextMenu"
        popupType: QQC2.Popup.Window
        modal: false
        focus: true
        closePolicy: QQC2.Popup.CloseOnEscape | QQC2.Popup.CloseOnPressOutside

        QQC2.MenuItem {
            text: i18n("Open")
            onTriggered: {
                if (downloadsPopup.contextBrowser)
                    downloadsPopup.activateBrowserRow(downloadsPopup.contextRow)
                else
                    downloadsPopup.activateRow(downloadsPopup.contextRow)
            }
        }
        QQC2.MenuItem {
            text: i18n("Show in Folder")
            onTriggered: {
                if (downloadsPopup.contextBrowser)
                    folderBrowser.openContainingFolder(downloadsPopup.contextRow)
                else
                    downloadsPopup.showInFolder(downloadsPopup.contextRow)
            }
        }
        QQC2.MenuItem {
            visible: !downloadsPopup.contextBrowser
            text: i18n("Copy Path")
            onTriggered: downloadsPopup.copyRowPath(downloadsPopup.contextRow)
        }
    }
}
