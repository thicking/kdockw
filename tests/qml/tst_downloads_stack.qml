// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

import QtQuick
import QtTest
import com.thicking.kdockw 1.0
import "../../src/qml/DownloadsStackLayout.js" as StackLayout

Item {
    id: stage
    width: 800
    height: 600

    function addItems(count, prefix) {
        for (let i = 0; i < count; ++i) {
            DownloadsStack.appendItem({
                display: (prefix || "file") + i + ".txt",
                name: (prefix || "file") + i + ".txt",
                fileUrl: "file:///tmp/Downloads/" + (prefix || "file") + i + ".txt",
                iconName: "text-plain",
                mimeType: "text/plain",
                size: i + 1
            })
        }
    }

    function makeAnchor(edge) {
        const size = 40
        let x = 380, y = 280
        if (edge === 0) y = 20
        else if (edge === 1) y = height - 60
        else if (edge === 2) x = 20
        else if (edge === 3) x = width - 60
        return Qt.createQmlObject(
            'import QtQuick; Rectangle { x: ' + x + '; y: ' + y + '; width: 40; height: 40;'
            + ' property rect dockIconRect: Qt.rect(0, 0, 40, 40) }', stage, "downloadsAnchor" + edge)
    }

    TestCase {
        id: testCase
        name: "DownloadsStack"
        when: windowShown

        function init() {
            KDockWMocks.resetAll()
            DownloadsStack.reset()
            DockView.edge = 1
            DockView.screenGeometry = Qt.rect(0, 0, stage.width, stage.height)
            DockSettings.downloadsStackMode = 0
            DockSettings.downloadsStackIconStyle = 1
        }

        function test_automaticChoosesFanThenGrid() {
            addItems(3, "small")
            const anchor = makeAnchor(1)
            const fan = StackLayout.fanLayout(Qt.rect(380, 540, 40, 40), Qt.rect(0, 0, 800, 600),
                                         { dockEdge: 1, count: 3, itemWidth: 106, itemHeight: 124,
                                           iconSize: 40 })
            verify(fan.valid)
            compare(StackLayout.resolveMode(0, Qt.rect(380, 540, 40, 40), Qt.rect(0, 0, 800, 600),
                                        { dockEdge: 1, count: 3, itemWidth: 106, itemHeight: 124,
                                          iconSize: 40 }), "fan")
            compare(StackLayout.resolveMode(0, Qt.rect(380, 540, 40, 40), Qt.rect(0, 0, 800, 600),
                                        { dockEdge: 1, count: 20, itemWidth: 106, itemHeight: 124,
                                          iconSize: 40 }), "grid")
            compare(StackLayout.resolveMode(2, Qt.rect(380, 540, 40, 40), Qt.rect(0, 0, 800, 600),
                                        { dockEdge: 1, count: 3, itemWidth: 106, itemHeight: 124,
                                          iconSize: 40 }), "grid")
            anchor.destroy()
        }

        function test_fanGeometryStaysOnScreenOnAllEdges() {
            const screen = Qt.rect(0, 0, 800, 600)
            const anchors = [
                Qt.rect(380, 20, 40, 40),
                Qt.rect(380, 540, 40, 40),
                Qt.rect(20, 280, 40, 40),
                Qt.rect(740, 280, 40, 40)
            ]
            for (let edge = 0; edge < 4; ++edge) {
                const layout = StackLayout.fanLayout(anchors[edge], screen, {
                    dockEdge: edge, count: 16, itemWidth: 106, itemHeight: 124,
                    iconSize: 40, maxItems: 12
                })
                verify(layout)
                verify(layout.windowRect.x >= 0)
                verify(layout.windowRect.y >= 0)
                verify(layout.windowRect.x + layout.windowRect.width <= screen.width + 0.5)
                verify(layout.windowRect.y + layout.windowRect.height <= screen.height + 0.5)
                compare(layout.positions.length, layout.visibleCount + (layout.hiddenCount > 0 ? 1 : 0))
                for (const position of layout.positions) {
                    verify(position.x >= 0)
                    verify(position.y >= 0)
                    verify(position.x + 106 <= layout.windowRect.width + 0.5)
                    verify(position.y + 124 <= layout.windowRect.height + 0.5)
                }
            }
        }

        function test_fanShiftsArcAtScreenCorners() {
            const screen = Qt.rect(0, 0, 800, 600)
            const topLeft = StackLayout.fanLayout(Qt.rect(10, 5, 40, 40), screen, {
                dockEdge: 2, count: 8, itemWidth: 106, itemHeight: 124,
                iconSize: 40, maxItems: 12
            })
            const bottomRight = StackLayout.fanLayout(Qt.rect(750, 555, 40, 40), screen, {
                dockEdge: 3, count: 8, itemWidth: 106, itemHeight: 124,
                iconSize: 40, maxItems: 12
            })
            for (const layout of [topLeft, bottomRight]) {
                verify(layout.valid)
                verify(layout.visibleCount > 0)
                verify(layout.windowRect.x >= 0)
                verify(layout.windowRect.y >= 0)
                verify(layout.windowRect.x + layout.windowRect.width <= screen.width + 0.5)
                verify(layout.windowRect.y + layout.windowRect.height <= screen.height + 0.5)
            }
        }

        function test_fanCapsVisibleItemsWhenSpaceIsTight() {
            const layout = StackLayout.fanLayout(Qt.rect(380, 540, 40, 40), Qt.rect(0, 0, 800, 600), {
                dockEdge: 1, count: 20, itemWidth: 106, itemHeight: 124, iconSize: 40, maxItems: 12
            })
            verify(layout.visibleCount > 0)
            verify(layout.visibleCount < 20)
            verify(layout.hiddenCount > 0)
            verify(layout.positions.length === layout.visibleCount + 1)
        }

        function test_curvedGeometryStaysOnScreenOnAllEdges() {
            const screen = Qt.rect(0, 0, 800, 600)
            const anchors = [
                Qt.rect(380, 20, 40, 40),
                Qt.rect(380, 540, 40, 40),
                Qt.rect(20, 280, 40, 40),
                Qt.rect(740, 280, 40, 40)
            ]
            for (let edge = 0; edge < 4; ++edge) {
                const layout = StackLayout.curvedLayout(anchors[edge], screen, {
                    dockEdge: edge, count: 20, itemWidth: 224, itemHeight: 52,
                    gap: 6, inset: 12, maxItems: 9, maxCurve: 24
                })
                verify(layout)
                verify(layout.valid)
                verify(layout.visibleCount > 0)
                verify(layout.visibleCount <= 9)
                verify(layout.windowRect.x >= 0)
                verify(layout.windowRect.y >= 0)
                verify(layout.windowRect.x + layout.windowRect.width <= screen.width + 0.5)
                verify(layout.windowRect.y + layout.windowRect.height <= screen.height + 0.5)
                compare(layout.positions.length, layout.visibleCount + (layout.hiddenCount > 0 ? 1 : 0))
                for (const position of layout.positions) {
                    verify(position.x >= 0)
                    verify(position.y >= 0)
                    verify(position.x + 224 <= layout.windowRect.width + 0.5)
                    verify(position.y + 52 <= layout.windowRect.height + 0.5)
                }
            }
        }

        function test_curvedCapsItemsAndRemainsDistinctFromFan() {
            const screen = Qt.rect(0, 0, 800, 600)
            const layout = StackLayout.curvedLayout(Qt.rect(380, 540, 40, 40), screen, {
                dockEdge: 1, count: 20, itemWidth: 224, itemHeight: 52,
                gap: 6, inset: 12, maxItems: 9, maxCurve: 24
            })
            verify(layout.visibleCount < 20)
            verify(layout.hiddenCount > 0)
            const first = layout.positions[0]
            const second = layout.positions[1]
            verify(Math.abs(first.x - second.x) >= 1 || Math.abs(first.y - second.y) >= 52)
        }

        function test_curvedColumnFollowsVerticalDocks() {
            const screen = Qt.rect(0, 0, 800, 600)
            for (const edge of [2, 3]) {
                const anchor = edge === 2 ? Qt.rect(20, 280, 40, 40)
                                          : Qt.rect(740, 280, 40, 40)
                const layout = StackLayout.curvedLayout(anchor, screen, {
                    dockEdge: edge, count: 20, itemWidth: 224, itemHeight: 52,
                    gap: 6, inset: 12, maxItems: 9, maxCurve: 24
                })
                verify(layout)
                verify(layout.valid)
                const first = layout.positions[0]
                const second = layout.positions[1]
                // Rows form a column even when the dock itself is vertical.
                verify(second.y - first.y >= 52)
                verify(Math.abs(second.x - first.x) < 30)
            }
        }

        function test_gridGeometryStaysOnScreenOnAllEdges() {
            const screen = Qt.rect(0, 0, 800, 600)
            const anchors = [
                Qt.rect(380, 20, 40, 40),
                Qt.rect(380, 540, 40, 40),
                Qt.rect(20, 280, 40, 40),
                Qt.rect(740, 280, 40, 40)
            ]
            for (let edge = 0; edge < 4; ++edge) {
                const geometry = StackLayout.gridGeometry(anchors[edge], screen, {
                    dockEdge: edge, contentWidth: 336, contentHeight: 360,
                    padding: 16, clearance: 12, shadowMargin: 8, inset: 12
                })
                verify(geometry.x >= 0)
                verify(geometry.y >= 0)
                verify(geometry.x + geometry.width <= screen.width + 0.5)
                verify(geometry.y + geometry.height <= screen.height + 0.5)
                verify(geometry.width > 0)
                verify(geometry.height > 0)
            }
        }

        function test_popupFanAndGridModes() {
            addItems(4, "fan")
            const anchor = makeAnchor(1)
            const component = Qt.createComponent("../../src/qml/DownloadsStackPopup.qml")
            compare(component.status, Component.Ready, component.errorString())
            const popup = createTemporaryObject(component, stage, {
                dockRoot: stage,
                anchorItem: anchor,
                verticalDock: false,
                dockEdge: 1
            })
            verify(popup)

            DockSettings.downloadsStackMode = 1
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            compare(popup.currentMode, "fan")
            compare(popup.fanSlots.length, 4)
            verify(popup.x >= 0)
            verify(popup.y >= 0)
            verify(popup.x + popup.width <= stage.width + 0.5)
            verify(popup.y + popup.height <= stage.height + 0.5)
            popup.close()
            tryCompare(popup, "visible", false)

            DownloadsStack.resetItems()
            addItems(12, "grid")
            DockSettings.downloadsStackMode = 2
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            compare(popup.currentMode, "grid")
            verify(popup.gridColumns >= 3)
            verify(popup.gridVisibleRows >= 1)
            verify(popup.x >= 0)
            verify(popup.y >= 0)
            verify(popup.x + popup.width <= stage.width + 0.5)
            verify(popup.y + popup.height <= stage.height + 0.5)
            popup.close()
            tryCompare(popup, "visible", false)

            DockSettings.downloadsStackMode = 3
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            compare(popup.currentMode, "curved")
            verify(popup.curvedSlots.length > 0)
            verify(popup.x >= 0)
            verify(popup.y >= 0)
            verify(popup.x + popup.width <= stage.width + 0.5)
            verify(popup.y + popup.height <= stage.height + 0.5)
            popup.close()
            tryCompare(popup, "visible", false)
            anchor.destroy()
        }

        function test_folderNavigationAndBack() {
            DownloadsStack.resetItems()
            DownloadsStack.appendItem({
                display: "Archives",
                name: "Archives",
                fileUrl: "file:///tmp/Downloads/Archives",
                iconName: "folder",
                isDirectory: true,
                mimeType: "inode/directory"
            })
            DownloadsStack.appendItem({
                display: "readme.txt",
                name: "readme.txt",
                fileUrl: "file:///tmp/Downloads/readme.txt",
                iconName: "text-plain",
                mimeType: "text/plain"
            })
            const anchor = makeAnchor(1)
            const component = Qt.createComponent("../../src/qml/DownloadsStackPopup.qml")
            const popup = createTemporaryObject(component, stage, {
                dockRoot: stage,
                anchorItem: anchor,
                verticalDock: false,
                dockEdge: 1
            })
            DockSettings.downloadsStackMode = 2
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            compare(popup.currentItemCount, 2)

            popup.activateRow(0)
            tryCompare(popup, "browsingFolder", true)
            tryCompare(popup.folderBrowserModel, "count", 2)
            compare(popup.currentMode, "grid")
            compare(popup.currentTitle, "Archives")
            verify(popup.folderBrowserModel.currentUrl.toString().endsWith("/Archives"))

            popup.activateBrowserRow(0)
            tryCompare(popup.folderBrowserModel, "count", 1)
            verify(popup.folderBrowserModel.currentUrl.toString().endsWith("/Archives/Nested"))

            popup.folderGoBack()
            tryCompare(popup.folderBrowserModel, "count", 2)
            verify(popup.folderBrowserModel.currentUrl.toString().endsWith("/Archives"))

            popup.folderGoBack()
            tryCompare(popup, "browsingFolder", false)
            compare(popup.currentItemCount, 2)
            popup.close()
            tryCompare(popup, "visible", false)
            anchor.destroy()
        }

        function test_iconStylesAndCompletionAnimation() {
            addItems(2, "icon")
            const component = Qt.createComponent("../../src/qml/DownloadsStackItem.qml")
            compare(component.status, Component.Ready, component.errorString())
            const item = createTemporaryObject(component, stage, {
                iconSize: 48,
                verticalDock: false,
                dockEdge: 1
            })
            verify(item)
            verify(item.stackStyle)
            verify(item.hasStackContent)
            compare(item.stackItems.length, 2)

            DockSettings.downloadsStackIconStyle = 0
            verify(!item.stackStyle)
            verify(!item.hasStackContent)

            DownloadsStack.activeDownload = true
            DownloadsStack.progressKnown = true
            DownloadsStack.progress = 0.5
            verify(item.progressVisible)
            verify(item.progressRingVisible)
            verify(item.progressBadgeVisible)
            compare(item.progressBadgeText, "50%")
            DownloadsStack.progressKnown = false
            compare(item.progressBadgeText, "…")
            DownloadsStack.activeDownload = false
            verify(!item.progressVisible)

            DockSettings.downloadsStackIconStyle = 2
            DockSettings.downloadsStackCustomIconName = "folder-download"
            verify(item.customStyle)
            compare(item.resolvedThemeIconName, "folder-download")
            verify(item.themeIconSource.indexOf("folder-download") >= 0)
            DockSettings.downloadsStackCustomIconPath = Qt.resolvedUrl("fixtures/icon-alpha.png").toString()
            verify(item.hasCustomImage)
            verify(item.customImageSource.length > 0)

            const completed = []
            DownloadsStack.downloadCompleted.connect(function(fileName) {
                completed.push(fileName)
            })
            DownloadsStack.downloadCompleted("icon1.txt")
            tryCompare(item, "completionAnimationRunning", true)
            compare(completed.length, 1)
        }
    }
}
