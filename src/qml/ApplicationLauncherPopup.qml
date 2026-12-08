// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import com.thicking.kdockw 1.0
import "BadgeTextColor.js" as BadgeTextColor

QQC2.Popup {
    id: popup
    objectName: "applicationLauncherPopup"
    property QtObject popupGlass: PopupGlass {
        objectName: "popupGlass"
        targetWindow: popup.contentItem ? popup.contentItem.Window.window : null
        blurEnabled: DockView.popupBlurEnabled
        contrastEnabled: DockView.popupContrastEnabled
    }
    property Item dockRoot
    property Item anchorItem
    property real screenX: 0
    property real screenY: 0
    property rect anchorScreenRect: Qt.rect(0, 0, 0, 0)
    property rect screenGeometry: Qt.rect(0, 0, 1, 1)
    property real maxPopupWidth: 900
    property real maxPopupHeight: 600
    property real requestedWidth: maxPopupWidth
    property real requestedHeight: maxPopupHeight
    property bool enablePlasmaFavoritesSource: true
    property double openRequestTimestampMs: 0
    property bool timingFirstFrameSeen: false
    // Internal test seams allow the visual integration harness to supply the
    // real C++ catalog/state without replacing this production popup or pages.
    property var catalogOverride: null
    property var launcherStateOverride: null
    readonly property var catalog: catalogOverride || DockModel.applicationCatalog
    readonly property var launcherState: launcherStateOverride || DockModel.applicationLauncherState
    readonly property bool favoritesSourceReady: !enablePlasmaFavoritesSource
        || favoritesLoader.status === Loader.Error
        || (favoritesLoader.status === Loader.Ready && favoritesLoader.item
            && favoritesLoader.item.ready)
    readonly property bool favoritesSourceAvailable: enablePlasmaFavoritesSource
        && favoritesLoader.status === Loader.Ready && favoritesLoader.item
        && favoritesLoader.item.ready && favoritesLoader.item.available
    readonly property var favoritesSource: favoritesLoader.item
    readonly property var favoritesSourceLoader: favoritesLoader
    readonly property var favoriteIds: favoritesSourceAvailable ? favoritesLoader.item.favoriteIds : []
    // One appearance source for every own popup: the dock surface carries the
    // selected background style, effective color and opacity. Keep an opaque
    // copy for theme/contrast calculations so content never inherits the
    // surface alpha.
    readonly property color dockSurface: DockView.popupBackgroundColor
    readonly property color surface: Qt.rgba(dockSurface.r, dockSurface.g, dockSurface.b, 1.0)
    readonly property color foreground: BadgeTextColor.choose(surface, dockRoot.Kirigami.Theme.textColor)
    readonly property color secondaryForeground: BadgeTextColor.secondary(
        surface, dockRoot.Kirigami.Theme.disabledTextColor)
    readonly property color alternateSurface: mixSurface(foreground, 0.055)
    readonly property color hoverSurface: mixSurface(foreground, 0.10)
    readonly property color selectedSurface: mixSurface(foreground, 0.18)
    readonly property color alternateForeground: BadgeTextColor.choose(alternateSurface,
        dockRoot.Kirigami.Theme.textColor)
    readonly property color hoverForeground: BadgeTextColor.choose(hoverSurface,
        dockRoot.Kirigami.Theme.textColor)
    readonly property color selectedForeground: BadgeTextColor.choose(selectedSurface,
        dockRoot.Kirigami.Theme.textColor)
    readonly property color secondaryOnAlternate: BadgeTextColor.secondary(alternateSurface,
        dockRoot.Kirigami.Theme.disabledTextColor)
    readonly property color secondaryOnHover: BadgeTextColor.secondary(hoverSurface,
        dockRoot.Kirigami.Theme.disabledTextColor)
    readonly property color secondaryOnSelected: BadgeTextColor.secondary(selectedSurface,
        dockRoot.Kirigami.Theme.disabledTextColor)
    readonly property color borderColor: Qt.alpha(foreground, 0.28)
    readonly property color focusColor: foreground
    readonly property bool verticalDock: DockView.isVertical
    readonly property int dockEdge: DockView.edge
    readonly property rect effectiveAvailableGeometry: {
        const available = DockView.availableGeometry
        return available.width > 0 && available.height > 0 ? available : screenGeometry
    }
    readonly property int resizeMinimumWidth: 360
    readonly property int resizeMinimumHeight: 320
    property bool resizeActive: false
    property real resizeStartWidth: 0
    property real resizeStartHeight: 0
    property point resizeStartScene
    property real surfaceOriginX: 0
    property real surfaceOriginY: 0

    parent: dockRoot
    popupType: QQC2.Popup.Window
    Kirigami.Theme.colorSet: Kirigami.Theme.Window
    Kirigami.Theme.inherit: false
    Kirigami.Theme.backgroundColor: popup.surface
    Kirigami.Theme.alternateBackgroundColor: popup.alternateSurface
    Kirigami.Theme.textColor: popup.foreground
    Kirigami.Theme.disabledTextColor: popup.secondaryForeground
    Kirigami.Theme.highlightColor: popup.selectedSurface
    Kirigami.Theme.highlightedTextColor: popup.foreground
    Kirigami.Theme.focusColor: popup.focusColor
    modal: false
    focus: true
    closePolicy: QQC2.Popup.CloseOnEscape | QQC2.Popup.CloseOnPressOutside
    implicitWidth: requestedWidth
    implicitHeight: requestedHeight
    padding: Kirigami.Units.largeSpacing

    function openFor(item) {
        if (!item || visible)
            return
        openRequestTimestampMs = DockView.monotonicNowMs()
        timingFirstFrameSeen = false
        traceOpenTiming("request")
        anchorItem = item
        const preferred = preferredSize(launcherState.style)
        requestedWidth = preferred.width
        requestedHeight = preferred.height
        catalog.ensureLoaded()
        // Build the selected page before the first native popup configure so
        // the compositor never sizes the Window from an empty Loader.
        contentLoader.active = true
        positionNearDock()
        open()
    }

    // Low-rate, opt-in timing for owner reproduction runs. It records only
    // phases and counts; it does not log application names or metadata.
    function traceOpenTiming(phase) {
        const diagnosticPage = typeof DockView.launcherDiagnosticPage === "string"
            ? DockView.launcherDiagnosticPage : ""
        if ((!DockView.launcherTimingEnabled && !DockModel.taskDiagnosticsEnabled
                && !diagnosticPage.length) || openRequestTimestampMs <= 0)
            return
        const now = DockView.monotonicNowMs()
        const view = contentLoader.item
        let pageItemCount = -1
        if (view) {
            if (launcherState.style === "launchpad")
                pageItemCount = view.pageItems.length
                    + (view.pageTransitioning ? view.transitionItems.length : 0)
            else if (launcherState.style === "start")
                pageItemCount = view.pageMode === "home" ? view.pinnedItems.length
                    : view.pageMode === "all" ? view.allRows.length : view.visibleItems.length
            else
                pageItemCount = view.visibleItems.length
        }
        console.info("[KDOCKW_LAUNCHER_TIMING] " + JSON.stringify({
            phase: phase,
            style: launcherState.style,
            monotonicMs: now,
            elapsedMs: now - openRequestTimestampMs,
            popupVisible: visible,
            loaderStatus: contentLoader.status,
            catalogReady: catalog.ready,
            applicationCount: catalog.ready ? catalog.applications.length : -1,
            loadedPage: view ? view.objectName : "none",
            pageItemCount: pageItemCount,
            popupSize: { width: width, height: height },
            favoritesReady: favoritesSourceReady,
            favoritesAvailable: favoritesSourceAvailable
        }))
    }

    function preferredSize(style) {
        if (style === "start")
            return Qt.size(DockSettings.applicationLauncherStartWidth,
                           DockSettings.applicationLauncherStartHeight)
        if (style === "hierarchical")
            return Qt.size(DockSettings.applicationLauncherHierarchicalWidth,
                           DockSettings.applicationLauncherHierarchicalHeight)
        return Qt.size(DockSettings.applicationLauncherLaunchpadWidth,
                       DockSettings.applicationLauncherLaunchpadHeight)
    }

    function applyResize(requestedW, requestedH) {
        const available = effectiveAvailableGeometry
        const inset = Kirigami.Units.largeSpacing * 2
        const maxWidth = Math.max(1, available.width - inset * 2)
        const maxHeight = Math.max(1, available.height - inset * 2)
        requestedWidth = Math.max(Math.min(resizeMinimumWidth, maxWidth),
            Math.min(Math.round(requestedW), maxWidth))
        requestedHeight = Math.max(Math.min(resizeMinimumHeight, maxHeight),
            Math.min(Math.round(requestedH), maxHeight))
    }

    // Keep the popup's top-left fixed during a pointer gesture. The pointer
    // delta is taken from the same scene in every sample, so no size update can
    // move the reference frame underneath the gesture.
    function beginResize(pointerScene) {
        resizeActive = true
        resizeStartWidth = requestedWidth
        resizeStartHeight = requestedHeight
        resizeStartScene = pointerScene
        if (DockView.launcherTimingEnabled)
            console.info("[KDOCKW_LAUNCHER_RESIZE]", JSON.stringify({
                phase: "begin", pointerScene: pointerScene,
                requested: { width: requestedWidth, height: requestedHeight },
                actual: { width: width, height: height },
                screen: { x: screenX, y: screenY }
            }))
    }

    function updateResize(pointerScene) {
        if (!resizeActive)
            return
        const available = effectiveAvailableGeometry
        const inset = Kirigami.Units.largeSpacing
        const maxWidth = Math.max(1, available.x + available.width - screenX - inset)
        const maxHeight = Math.max(1, available.y + available.height - screenY - inset)
        const minWidth = Math.min(resizeMinimumWidth, maxWidth)
        const minHeight = Math.min(resizeMinimumHeight, maxHeight)
        const widthFromPointer = resizeStartWidth + pointerScene.x - resizeStartScene.x
        const heightFromPointer = resizeStartHeight + pointerScene.y - resizeStartScene.y
        requestedWidth = Math.max(minWidth, Math.min(Math.round(widthFromPointer), maxWidth))
        requestedHeight = Math.max(minHeight, Math.min(Math.round(heightFromPointer), maxHeight))
        if (DockView.launcherTimingEnabled)
            console.info("[KDOCKW_LAUNCHER_RESIZE]", JSON.stringify({
                phase: "move", pointerScene: pointerScene,
                requested: { width: requestedWidth, height: requestedHeight },
                actual: { width: width, height: height },
                screen: { x: screenX, y: screenY }
            }))
    }

    function endResize() {
        if (!resizeActive)
            return
        resizeActive = false
        if (DockView.launcherTimingEnabled)
            console.info("[KDOCKW_LAUNCHER_RESIZE]", JSON.stringify({
                phase: "end", requested: { width: requestedWidth, height: requestedHeight },
                actual: { width: width, height: height }, screen: { x: screenX, y: screenY }
            }))
        saveCurrentSize()
    }

    function applyResizeGeometry(rect) {
        const w = Math.max(1, Math.round(rect.width))
        const h = Math.max(1, Math.round(rect.height))
        requestedWidth = w
        requestedHeight = h
        screenX = rect.x
        screenY = rect.y
        x = screenX - surfaceOriginX
        y = screenY - surfaceOriginY
        if (DockView.launcherTimingEnabled)
            console.info("[KDOCKW_LAUNCHER_GEOMETRY]", JSON.stringify({
                screenX: screenX, screenY: screenY,
                originX: surfaceOriginX, originY: surfaceOriginY,
                x: x, y: y, width: requestedWidth, height: requestedHeight
            }))
    }

    function saveSizeForStyle(style, width, height) {
        const w = Math.round(width)
        const h = Math.round(height)
        if (style === "start") {
            DockSettings.applicationLauncherStartWidth = w
            DockSettings.applicationLauncherStartHeight = h
        } else if (style === "hierarchical") {
            DockSettings.applicationLauncherHierarchicalWidth = w
            DockSettings.applicationLauncherHierarchicalHeight = h
        } else {
            DockSettings.applicationLauncherLaunchpadWidth = w
            DockSettings.applicationLauncherLaunchpadHeight = h
        }
    }

    function saveCurrentSize() {
        saveSizeForStyle(launcherState.style, requestedWidth, requestedHeight)
    }

    function configureDiagnosticRoute() {
        const route = DockView.launcherDiagnosticPage
        const view = contentLoader.item
        if (!route || !view || !catalog.ready)
            return false
        switch (route) {
        case "launchpad":
            break
        case "start-home-empty":
            view.diagnosticEmptyPins = true
            view.pageMode = "home"
            break
        case "start-all":
            view.pageMode = "all"
            break
        case "start-context":
            return view.diagnosticOpenContextMenu()
        case "hierarchical-category":
            if (view.rootItems.length < 2) return false
            view.activate(view.rootItems[1])
            break
        case "hierarchical-favorites":
            view.activate(view.favoritesFolder)
            break
        case "hierarchical-context":
            return view.diagnosticOpenContextMenu()
        case "launchpad-folder": {
            let folders = view.folders
            if (!folders.length) {
                const apps = catalog.applications.slice(0, 2).map(app => app.id)
                if (!apps.length) return false
                const id = launcherState.createLaunchpadFolder("Diagnostic Folder", apps,
                    catalog.applications.map(app => app.id))
                if (!id) return false
                folders = view.folders
            }
            view.currentFolderId = folders[0].id
            break
        }
        case "launchpad-context":
            return view.diagnosticOpenContextMenu()
        case "launchpad-dialog": {
            const app = catalog.applications[0]
            if (!app) return false
            view.beginCreateFolder(app.id)
            break
        }
        default:
            return false
        }
        return true
    }

    function findNamedItem(item, name) {
        if (!item) return null
        if (item.objectName === name) return item
        const children = item.children || []
        for (let index = 0; index < children.length; ++index) {
            const found = findNamedItem(children[index], name)
            if (found) return found
        }
        return null
    }

    function traceControl(name) {
        const target = findNamedItem(contentLoader.item, name)
        if (!target) {
            DockView.traceLauncherUi(name, { found: false, route: DockView.launcherDiagnosticPage })
            return
        }
        const content = target.contentItem || null
        let textChild = null
        let iconChild = null
        if (content && content.children) {
            for (let index = 0; index < content.children.length; ++index) {
                const child = content.children[index]
                if (child.objectName && child.objectName.endsWith("PaintedLabel")) textChild = child
                if (child.objectName && child.objectName.endsWith("PaintedIcon")) iconChild = child
            }
        }
        const point = target.mapToItem(null, 0, 0)
        DockView.traceLauncherUi(name, {
            found: true,
            route: DockView.launcherDiagnosticPage,
            controlType: target.toString(),
            visible: target.visible,
            enabled: target.enabled,
            opacity: target.opacity,
            x: target.x, y: target.y, width: target.width, height: target.height,
            implicitWidth: target.implicitWidth, implicitHeight: target.implicitHeight,
            sceneX: point.x, sceneY: point.y,
            contentWidth: content ? content.width : -1,
            contentHeight: content ? content.height : -1,
            contentOpacity: content ? content.opacity : -1,
            text: target.text === undefined ? "" : target.text,
            textColor: textChild ? textChild.color.toString()
                : target.color !== undefined ? target.color.toString() : "unknown",
            textWidth: textChild ? textChild.width : -1,
            icon: target.icon && target.icon.name ? target.icon.name : "",
            iconColor: iconChild ? iconChild.color.toString() : "unknown",
            backgroundColor: target.background && target.background.color !== undefined
                ? target.background.color.toString() : "unknown",
            paletteText: target.palette ? target.palette.text.toString() : "unknown",
            paletteButtonText: target.palette ? target.palette.buttonText.toString() : "unknown",
            popup: { x: popup.x, y: popup.y, width: popup.width, height: popup.height,
                visible: popup.visible, surface: surface.toString(), foreground: foreground.toString() },
            favoriteSource: { ready: favoritesSourceReady, available: favoritesSourceAvailable,
                count: favoriteIds.length, status: launcherState.startFavoritesImportStatus,
                attempted: launcherState.startFavoritesImportAttempted }
        })
    }

    function traceDiagnosticRoute() {
        const route = DockView.launcherDiagnosticPage
        let names = []
        if (route === "start-home-empty") names = ["startAllApplicationsButton", "startCloseButton"]
        else if (route === "start-all") names = ["startBackButton"]
        else if (route === "hierarchical-category" || route === "hierarchical-favorites")
            names = ["hierarchicalBackButton"]
        else if (route === "launchpad-folder") names = ["launchpadFolderBackButton"]
        else if (route === "launchpad-dialog") names = ["launchpadFolderNameField", "launchpadFolderNameCancel", "launchpadFolderNameSubmit"]
        else if (route.endsWith("-context")) names = [route.startsWith("start-")
            ? "startPinMenuAction" : route.startsWith("hierarchical-")
                ? "hierarchicalFavoriteToggle" : "launchpadCreateFolderAction"]
        for (const name of names) traceControl(name)
    }

    function mixSurface(foregroundColor, amount) {
        return Qt.rgba(surface.r * (1 - amount) + foregroundColor.r * amount,
                       surface.g * (1 - amount) + foregroundColor.g * amount,
                       surface.b * (1 - amount) + foregroundColor.b * amount, 1.0)
    }

    function positionNearDock() {
        const reported = DockView.screenGeometry
        const win = dockRoot.Window.window
        screenGeometry = reported.width > 0 && reported.height > 0
            ? reported : Qt.rect(0, 0, win ? win.width : dockRoot.width, win ? win.height : dockRoot.height)
        const inset = Kirigami.Units.largeSpacing
        const available = effectiveAvailableGeometry
        const contentItem = win ? win.contentItem : null
        const rootOrigin = contentItem ? dockRoot.mapToItem(contentItem, 0, 0) : Qt.point(0, 0)
        const surfaceX = screenGeometry.x + (dockEdge === 3 && win ? screenGeometry.width - win.width : 0)
        const surfaceY = screenGeometry.y + (dockEdge === 1 && win ? screenGeometry.height - win.height : 0)
        const rootX = surfaceX + rootOrigin.x
        const rootY = surfaceY + rootOrigin.y
        const anchorCorners = [
            anchorItem.mapToItem(dockRoot, 0, 0),
            anchorItem.mapToItem(dockRoot, anchorItem.width, 0),
            anchorItem.mapToItem(dockRoot, 0, anchorItem.height),
            anchorItem.mapToItem(dockRoot, anchorItem.width, anchorItem.height)
        ]
        let anchorLeft = Infinity, anchorTop = Infinity
        let anchorRight = -Infinity, anchorBottom = -Infinity
        for (const corner of anchorCorners) {
            anchorLeft = Math.min(anchorLeft, corner.x)
            anchorTop = Math.min(anchorTop, corner.y)
            anchorRight = Math.max(anchorRight, corner.x)
            anchorBottom = Math.max(anchorBottom, corner.y)
        }
        const anchor = Qt.rect(anchorLeft, anchorTop,
            anchorRight - anchorLeft, anchorBottom - anchorTop)
        anchorScreenRect = Qt.rect(rootX + anchor.x, rootY + anchor.y, anchor.width, anchor.height)
        const centerX = rootX + anchor.x + anchor.width / 2
        const centerY = rootY + anchor.y + anchor.height / 2
        const bottomEdge = available.y + available.height
        const rightEdge = available.x + available.width
        const maxWidth = Math.max(1, available.width - inset * 2)
        const maxHeight = Math.max(1, available.height - inset * 2)
        const minWidth = Math.min(resizeMinimumWidth, maxWidth)
        const minHeight = Math.min(resizeMinimumHeight, maxHeight)
        requestedWidth = Math.max(minWidth, Math.min(requestedWidth, maxWidth))
        requestedHeight = Math.max(minHeight, Math.min(requestedHeight, maxHeight))
        if (verticalDock) {
            const rightSpace = Math.max(1, rightEdge - (rootX + anchor.x + anchor.width) - inset)
            const leftSpace = Math.max(1, rootX + anchor.x - available.x - inset)
            let chooseRight = dockEdge === 2 ? rightSpace >= leftSpace : !(leftSpace >= rightSpace)
            if ((chooseRight ? rightSpace : leftSpace) < minWidth
                    && (chooseRight ? leftSpace : rightSpace) > (chooseRight ? rightSpace : leftSpace))
                chooseRight = !chooseRight
            requestedWidth = Math.min(requestedWidth, chooseRight ? rightSpace : leftSpace)
            screenX = chooseRight ? rootX + anchor.x + anchor.width : rootX + anchor.x - requestedWidth
            screenY = Math.max(available.y + inset,
                Math.min(bottomEdge - requestedHeight - inset, centerY - requestedHeight / 2))
        } else {
            const below = Math.max(1, bottomEdge - (rootY + anchor.y + anchor.height) - inset)
            const above = Math.max(1, rootY + anchor.y - available.y - inset)
            let chooseBelow = dockEdge === 0 ? below >= above : dockEdge === 1 ? below > above : below >= above
            if ((chooseBelow ? below : above) < minHeight
                    && (chooseBelow ? above : below) > (chooseBelow ? below : above))
                chooseBelow = !chooseBelow
            requestedHeight = Math.min(requestedHeight, chooseBelow ? below : above)
            screenX = Math.max(available.x + inset,
                Math.min(rightEdge - requestedWidth - inset, centerX - requestedWidth / 2))
            screenY = chooseBelow ? rootY + anchor.y + anchor.height : rootY + anchor.y - requestedHeight
        }
        screenX = Math.max(available.x + inset,
            Math.min(rightEdge - requestedWidth - inset, screenX))
        screenY = Math.max(available.y + inset,
            Math.min(bottomEdge - requestedHeight - inset, screenY))
        surfaceOriginX = rootX
        surfaceOriginY = rootY
        x = screenX - surfaceOriginX
        y = screenY - surfaceOriginY
    }

    function traceOpacity(phase) {
        if (!DockView.launcherTimingEnabled)
            return
        console.info("[KDOCKW_LAUNCHER_OPACITY]", JSON.stringify({
            phase: phase,
            setting: DockSettings.backgroundOpacity,
            backgroundAlpha: popupBackground.color.a,
            contentOpacity: contentItem ? contentItem.opacity : -1,
            popupWidth: width,
            popupHeight: height
        }))
    }

    onOpened: {
        traceOpenTiming("popup-opened")
        traceOpacity("opened")
        if (contentLoader.item && contentLoader.item.focusSearch)
            contentLoader.item.focusSearch()
        if (typeof DockView.launcherDiagnosticPage === "string" && DockView.launcherDiagnosticPage.length)
            diagnosticRouteTimer.start()
        if (typeof DockView.launcherDiagnosticPage === "string" && DockView.launcherDiagnosticPage.length)
            diagnosticTraceTimer.start()
    }
    onClosed: {
        if (resizeController)
            resizeController.cancel()
        contentLoader.active = false
        openRequestTimestampMs = 0
    }

    Loader {
        id: favoritesLoader
        active: popup.visible && popup.enablePlasmaFavoritesSource
            && popup.launcherState.style === "start"
        source: "ApplicationLauncherFavoritesSource.qml"
    }

    Timer {
        id: diagnosticRouteTimer
        interval: 250
        repeat: true
        onTriggered: {
            if (!popup.visible) { stop(); return }
            if (popup.configureDiagnosticRoute()) stop()
        }
    }

    Timer {
        id: diagnosticTraceTimer
        interval: 900
        repeat: false
        onTriggered: popup.traceDiagnosticRoute()
    }

    background: Rectangle {
        id: popupBackground
        radius: DockSettings.cornerRadius
        color: popup.dockSurface
        border.width: 1
        border.color: popup.borderColor
        onColorChanged: popup.traceOpacity("background-color")
    }

    contentItem: Item {
        id: contentViewport
        implicitWidth: Math.max(0, popup.width - popup.leftPadding - popup.rightPadding)
        implicitHeight: Math.max(0, popup.height - popup.topPadding - popup.bottomPadding)

        Loader {
            id: contentLoader
            objectName: "applicationLauncherStyleLoader"
            anchors.fill: parent
            sourceComponent: popup.launcherState.style === "start" ? startComponent
                : popup.launcherState.style === "hierarchical" ? hierarchicalComponent : launchpadComponent
            onLoaded: popup.traceOpenTiming("page-loaded")
        }

        Item {
            id: resizeHandle
            objectName: "applicationLauncherResizeHandle"
            // Keep the whole hit area inside contentItem: the popup window's
            // input region follows the content bounds.
            x: parent.width - width
            y: parent.height - height
            width: 28
            height: 28
            z: 100
            Accessible.role: Accessible.Button
            Accessible.name: i18n("Resize Application Launcher")

            Kirigami.Icon {
                anchors.centerIn: parent
                width: Kirigami.Units.iconSizes.small
                height: width
                source: "transform-scale"
                color: popup.foreground
                opacity: 0.9
                Accessible.ignored: true
            }

            HoverHandler {
                id: resizeHover
                cursorShape: Qt.SizeFDiagCursor
            }

            Rectangle {
                anchors.fill: parent
                radius: width / 2
                color: popup.alternateSurface
                border.width: 1
                border.color: popup.borderColor
                opacity: resizeHover.hovered || popup.resizeActive ? 1 : 0.65
                Behavior on opacity {
                    NumberAnimation { duration: Kirigami.Units.shortDuration }
                }
            }
        }
    }

    LauncherResizeController {
        id: resizeController
        objectName: "applicationLauncherResizeController"
        handle: resizeHandle
        minimumWidth: popup.resizeMinimumWidth
        minimumHeight: popup.resizeMinimumHeight
        edgeInset: Kirigami.Units.largeSpacing
        availableGeometry: popup.effectiveAvailableGeometry
        surfaceOriginX: popup.surfaceOriginX
        surfaceOriginY: popup.surfaceOriginY
        style: popup.launcherState.style
        traceEnabled: DockView.launcherTimingEnabled
        onGeometryRequested: function(rect) { popup.applyResizeGeometry(rect) }
        onGestureFinished: function(style, width, height) {
            popup.saveSizeForStyle(style, width, height)
        }
        onTrace: function(phase, data) {
            console.info("[KDOCKW_LAUNCHER_RESIZE]", JSON.stringify({
                phase: phase, data: data
            }))
        }
    }

    Connections {
        target: resizeController
        function onActiveChanged() { popup.resizeActive = resizeController.active }
    }

    Component {
        id: launchpadComponent
        ApplicationLauncherLaunchpad {
            catalog: popup.catalog
            launcherState: popup.launcherState
            launcherPopup: popup
        }
    }
    Component {
        id: startComponent
        ApplicationLauncherStart {
            catalog: popup.catalog
            launcherState: popup.launcherState
            launcherPopup: popup
            favoriteSourceStatus: popup.favoritesSourceAvailable ? "available"
                : popup.favoritesSourceReady ? "unavailable" : "loading"
        }
    }
    Component {
        id: hierarchicalComponent
        ApplicationLauncherHierarchical {
            catalog: popup.catalog
            launcherState: popup.launcherState
            launcherPopup: popup
        }
    }

    Connections {
        target: popup.catalog
        function onReadyChanged() {
            if (popup.visible && popup.catalog.ready)
                popup.traceOpenTiming("catalog-ready")
        }
    }

    Connections {
        target: popup.contentItem ? popup.contentItem.Window.window : null
        function onFrameSwapped() {
            if (!popup.visible || popup.timingFirstFrameSeen)
                return
            popup.timingFirstFrameSeen = true
            popup.traceOpenTiming("first-frame")
        }
    }

    Connections {
        target: DockView
        function onScreenGeometryChanged() { if (popup.visible) popup.close() }
        function onAvailableGeometryChanged() { if (popup.visible) popup.close() }
        function onEdgeChanged() { if (popup.visible) popup.close() }
    }

    Connections {
        target: DockVisibility
        function onDockVisibleChanged() {
            if (!DockVisibility.dockVisible && popup.visible)
                popup.close()
        }
    }

    Connections {
        target: popup.launcherState
        function onStyleChanged() {
            if (popup.visible) {
                resizeController.cancel()
                const preferred = popup.preferredSize(popup.launcherState.style)
                popup.requestedWidth = preferred.width
                popup.requestedHeight = preferred.height
                popup.positionNearDock()
                if (contentLoader.item && contentLoader.item.focusSearch)
                    contentLoader.item.focusSearch()
            }
        }
    }

}
