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
