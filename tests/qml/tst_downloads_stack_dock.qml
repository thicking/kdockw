// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

// Integration smoke test for the real dock root: the built-in Downloads Stack
// delegate must open the shared popup, switch Fan/Grid, and route activation
// through the shared model.
import QtQuick
import QtTest
import com.thicking.kdockw 1.0
import "TestUtils.js" as T

Item {
    id: stage
    width: 800
    height: 240

    TestCase {
        id: testCase
        name: "DownloadsStackDock"
        when: windowShown

        function init() {
            KDockWMocks.resetAll()
            DockView.resetEffectiveSizing()
            DockView.screenGeometry = Qt.rect(0, 0, 800, 600)
            DockSettings.magnificationMode = 0
            DockSettings.previewHoverDelay = 30
        }

        function items(dock) {
            return T.findAll(dock, T.isDockItem)
        }

        function addDownloadsWidgetRow() {
            DockModel.tasksModel.addTask({
                display: "",
                entryType: "builtInWidget",
                entryId: "widget:downloads-stack:mock-1",
                widgetKind: "downloadsStack",
                widgetSize: 0,
                widgetVisible: true,
                placementSlot: "end",
                taskIndex: -1,
                IsPinned: true,
                isPinned: true
            })
        }

        function makeDock(count) {
            const component = Qt.createComponent(Qt.resolvedUrl("../../src/qml/main.qml"))
            compare(component.status, Component.Ready, component.errorString())
            const dock = createTemporaryObject(component, stage)
            verify(dock)
            tryVerify(() => items(dock).length === count, 3000, "expected " + count + " dock items")
            return dock
        }

        function test_downloadsWidgetIsAnInteractiveDockItem() {
            DownloadsStack.appendItem({ display: "one.txt", name: "one.txt",
                                        fileUrl: "file:///tmp/Downloads/one.txt",
                                        iconName: "text-plain", mimeType: "text/plain" })
            DownloadsStack.appendItem({ display: "two.txt", name: "two.txt",
                                        fileUrl: "file:///tmp/Downloads/two.txt",
                                        iconName: "text-plain", mimeType: "text/plain" })
            DownloadsStack.appendItem({ display: "three.txt", name: "three.txt",
                                        fileUrl: "file:///tmp/Downloads/three.txt",
                                        iconName: "text-plain", mimeType: "text/plain" })
            addDownloadsWidgetRow()
            const dock = makeDock(1)
            const item = items(dock)[0]
            verify(item.isDownloadsStack)
            compare(item.displayName, "Downloads")
            compare(item.Accessible.focusable, true)

            const folderIcon = T.findFirst(item, o => o.objectName === "downloadsStackFolderIcon")
            verify(folderIcon)
            DockSettings.downloadsStackIconStyle = 0
            verify(folderIcon.visible)
            DockSettings.downloadsStackIconStyle = 1
            verify(!folderIcon.visible)

            DockSettings.downloadsStackMode = 1
            item.openDownloadsStack()
            const popup = dock.downloadsStackPopup
            tryCompare(popup, "visible", true)
            compare(popup.anchorItem, item)
            compare(popup.currentMode, "fan")
            compare(popup.fanSlots.length, 3)

            popup.activateRow(0)
            tryCompare(popup, "visible", false)
            compare(DownloadsStack.callsTo("openItem").length, 1)
            compare(DownloadsStack.callsTo("openItem")[0].row, 0)

            DockSettings.downloadsStackMode = 2
            item.openDownloadsStack()
            tryCompare(popup, "visible", true)
            compare(popup.currentMode, "grid")
            verify(popup.gridColumns >= 3)
            popup.close()
            tryCompare(popup, "visible", false)

            DockSettings.downloadsStackMode = 3
            DockSettings.downloadsStackCurvedStyle = 1
            DockSettings.downloadsStackCurvedDirection = 3
            item.openDownloadsStack()
            tryCompare(popup, "visible", true)
            compare(popup.currentMode, "curved")
            compare(popup.curvedStyle, "classic")
            compare(popup.curvedResult.style, "classic")
            compare(popup.curvedResult.direction, 1)
            verify(popup.curvedSlots.length >= 1)
            compare(popup.curvedSlots[0].row, 0)
            popup.close()
            tryCompare(popup, "visible", false)
        }
    }
}
