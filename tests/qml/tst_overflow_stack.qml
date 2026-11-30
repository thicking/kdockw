// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

// Overflow Stack popup geometry and hidden-row presentation. The dock's real
// visibility/count selection is covered by the native presentation tests; this
// test exercises the approved popup against the same mocked QML backends used
// by the other dock tests.
import QtQuick
import QtTest
import com.thicking.kdockw 1.0

Item {
    id: root
    width: 800
    height: 240

    Item {
        id: stage
        anchors.fill: parent
    }

    TestCase {
        id: tc
        name: "OverflowStack"
        when: windowShown

        function init() {
            KDockWMocks.resetAll()
            DockView.edge = 1
            DockView.screenGeometry = Qt.rect(0, 0, 800, 240)
        }

        function test_popupPresentsHiddenRowsAndStaysOnScreen() {
            const model = Qt.createQmlObject(
                'import QtQuick; ListModel {' +
                ' ListElement { taskIndex: 3; entryType: "task"; display: "Hidden A"; iconName: "a"; iconUrl: ""; widgetKind: ""; appId: "a"; launcherUrl: ""; isWindow: true; isGroupParent: false; childCount: 1; isActive: false; isMinimized: false }' +
                ' ListElement { taskIndex: 4; entryType: "task"; display: "Hidden B"; iconName: "b"; iconUrl: ""; widgetKind: ""; appId: "b"; launcherUrl: ""; isWindow: true; isGroupParent: false; childCount: 1; isActive: false; isMinimized: false }' +
                ' ListElement { taskIndex: -1; entryType: "folderStack"; display: "Hidden Folder"; iconName: "folder"; iconUrl: ""; widgetKind: ""; appId: ""; launcherUrl: ""; isWindow: false; isGroupParent: false; childCount: 0; isActive: false; isMinimized: false }' +
                '}', stage, "overflowTestModel")
            const anchor = Qt.createQmlObject(
                'import QtQuick; Rectangle { x: 340; y: 180; width: 40; height: 40 }',
                stage, "overflowTestAnchor")
            const component = Qt.createComponent("../../src/qml/OverflowStackPopup.qml")
            compare(component.status, Component.Ready, component.errorString())
            const popup = createTemporaryObject(component, stage, {
                dockRoot: stage,
                anchorItem: anchor,
                overflowModel: model
            })
            verify(popup)
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            compare(popup.overflowModel.count, 3)
            compare(popup.rowFor(0).display, "Hidden A")
            compare(popup.rowFor(2).entryType, "folderStack")
            verify(popup.screenX >= 0)
            verify(popup.screenY >= 0)
            verify(popup.screenX + popup.width <= stage.width + 0.5)
            verify(popup.screenY + popup.height <= stage.height + 0.5)
            popup.close()
            tryCompare(popup, "visible", false)
        }

        function test_popupSurfacePreservesDockAlpha() {
            const previous = DockView.backgroundColor
            const previousOpacity = DockSettings.backgroundOpacity
            const model = Qt.createQmlObject(
                'import QtQuick; ListModel { ListElement { taskIndex: 3; entryType: "task"; display: "Hidden A"; iconName: "a"; iconUrl: ""; widgetKind: ""; appId: "a"; launcherUrl: ""; isWindow: true; isGroupParent: false; childCount: 1; isActive: false; isMinimized: false } }',
                stage, "overflowAlphaModel")
            const anchor = Qt.createQmlObject(
                'import QtQuick; Rectangle { x: 340; y: 180; width: 40; height: 40 }',
                stage, "overflowAlphaAnchor")
            const component = Qt.createComponent("../../src/qml/OverflowStackPopup.qml")
            compare(component.status, Component.Ready, component.errorString())
            const popup = createTemporaryObject(component, stage, {
                dockRoot: stage,
                anchorItem: anchor,
                overflowModel: model
            })
            verify(popup)
            for (const alpha of [0.25, 0.50, 0.75, 0.95, 1.0]) {
                DockView.backgroundColor = Qt.rgba(0.24, 0.28, 0.32, alpha)
                compare(Math.round(popup.surfaceColor.a * 100), Math.round(alpha * 100),
                    "the overflow popup must keep the dock surface alpha")
            }
            compare(popup.foregroundColor.a, 1.0,
                "overflow content must stay opaque")
            DockSettings.backgroundOpacity = 0.0
            DockView.backgroundColor = Qt.rgba(0.24, 0.28, 0.32, 0.0)
            compare(popup.surfaceColor.a, 0.0,
                "a transparent dock must produce a transparent overflow surface")
            popup.destroy()
            anchor.destroy()
            DockView.backgroundColor = previous
            DockSettings.backgroundOpacity = previousOpacity
        }

        function test_popupUpdatesWhileOpen() {
            const model = Qt.createQmlObject(
                'import QtQuick; ListModel {' +
                ' ListElement { taskIndex: 3; entryType: "task"; display: "Hidden A"; iconName: "a"; iconUrl: ""; widgetKind: ""; appId: "a"; launcherUrl: ""; isWindow: true; isGroupParent: false; childCount: 1; isActive: false; isMinimized: false }' +
                '}', stage, "overflowTestModel3")
            const anchor = Qt.createQmlObject(
                'import QtQuick; Rectangle { x: 340; y: 180; width: 40; height: 40 }',
                stage, "overflowTestAnchor3")
            const component = Qt.createComponent("../../src/qml/OverflowStackPopup.qml")
            const popup = createTemporaryObject(component, stage, {
                dockRoot: stage,
                anchorItem: anchor,
                overflowModel: model
            })
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            model.append({ taskIndex: 4, entryType: "task", display: "Hidden B",
                           iconName: "b", iconUrl: "", widgetKind: "", appId: "b",
                           launcherUrl: "", isWindow: true, isGroupParent: false,
                           childCount: 1, isActive: false, isMinimized: false })
            tryCompare(popup.overflowModel, "count", 2)
            popup.close()
        }

        function test_trashRowKeepsLiveStateAndActions() {
            const model = Qt.createQmlObject(
                'import QtQuick; ListModel {' +
                ' ListElement { taskIndex: -1; entryType: "builtInWidget"; entryId: "widget:trash:fixture"; display: "Trash"; iconName: ""; iconUrl: ""; widgetKind: "trash"; appId: ""; launcherUrl: ""; isWindow: false; isGroupParent: false; childCount: 0; isActive: false; isMinimized: false }' +
                '}', stage, "overflowTrashModel")
            const anchor = Qt.createQmlObject(
                'import QtQuick; Rectangle { x: 340; y: 180; width: 40; height: 40 }',
                stage, "overflowTrashAnchor")
            const component = Qt.createComponent("../../src/qml/OverflowStackPopup.qml")
            compare(component.status, Component.Ready, component.errorString())
            const popup = createTemporaryObject(component, stage, {
                dockRoot: stage,
                anchorItem: anchor,
                overflowModel: model
            })
            verify(popup)
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            compare(popup.rowFor(0).widgetKind, "trash")
            compare(popup.rowFor(0).entryId, "widget:trash:fixture")

            const icon = findChild(popup.contentItem, "overflowStackIcon")
            verify(icon, "the Trash overflow tile draws its system icon")
            verify(icon.source.toString().startsWith("image://icon/user-trash")
                   || icon.source.toString().includes("user-trash"), icon.source)
            DockModel.trashState.empty = false
            tryVerify(() => icon.source.toString().includes("user-trash-full"),
                      2000, "the overflow icon follows the live full/empty state")

            DockModel.trashState.empty = true
            popup.showContextMenu(0)
            const menu = findChild(popup, "overflowTrashMenu")
            verify(menu, "the Trash overflow menu must exist")
            tryCompare(menu, "visible", true)
            compare(menu.itemAt(0).text, "Open")
            compare(menu.itemAt(1).text, "Empty Trash")
            verify(!menu.itemAt(1).enabled, "Empty Trash is disabled while the trash is empty")
            DockModel.trashState.empty = false
            tryVerify(() => menu.itemAt(1).enabled,
                      2000, "Empty Trash becomes available when the trash is full")
            menu.itemAt(0).triggered()
            compare(DockModel.trashState.callsTo("open").length, 1)
            menu.close()

            popup.activateRow(0)
            compare(DockModel.trashState.callsTo("open").length, 2)
            tryCompare(popup, "visible", false)
            DockModel.trashState.empty = true
        }

        function test_popupClosesBeforeAnActivation() {
            const model = Qt.createQmlObject(
                'import QtQuick; ListModel {' +
                ' ListElement { taskIndex: 3; entryType: "task"; display: "Hidden A"; iconName: "a"; iconUrl: ""; widgetKind: ""; appId: "a"; launcherUrl: ""; isWindow: true; isGroupParent: false; childCount: 1; isActive: false; isMinimized: false }' +
                '}', stage, "overflowTestModel2")
            const anchor = Qt.createQmlObject(
                'import QtQuick; Rectangle { x: 340; y: 180; width: 40; height: 40 }',
                stage, "overflowTestAnchor2")
            const component = Qt.createComponent("../../src/qml/OverflowStackPopup.qml")
            const popup = createTemporaryObject(component, stage, {
                dockRoot: stage,
                anchorItem: anchor,
                overflowModel: model
            })
            verify(popup)
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            popup.activateRow(0)
            tryCompare(popup, "visible", false)
        }
    }
}
