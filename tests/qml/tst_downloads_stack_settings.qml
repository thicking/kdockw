// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

import QtQuick
import QtTest
import com.thicking.kdockw 1.0
import "../../src/qml/settings" as Settings
import "TestUtils.js" as T

Item {
    id: testRoot
    width: 1000
    height: 1000

    Item {
        id: stage
        anchors.fill: parent
    }

    TestCase {
        name: "DownloadsStackSettings"
        when: windowShown

        function init() {
            KDockWMocks.resetAll()
            DockSettings.downloadsStackIconStyle = 1
        }

        function test_modesAndCustomIconControls() {
            const component = Qt.createComponent(Qt.resolvedUrl("../../src/qml/settings/DownloadsPage.qml"))
            compare(component.status, Component.Ready, component.errorString())
            const page = createTemporaryObject(component, stage)
            verify(page)

            const mode = T.findFirst(page, o => o.objectName === "downloadsStackMode")
            verify(mode)
            compare(mode.model.length, 4)
            compare(mode.model[3], "Curved")

            const style = T.findFirst(page, o => o.objectName === "downloadsStackIconStyle")
            verify(style)
            compare(style.model.length, 3)
            compare(style.model[2], "Custom")

            // Custom controls stay hidden until Custom is selected.
            const customControls = T.findFirst(page, o => o.objectName === "downloadsStackCustomIconControls")
            verify(customControls)
            verify(!customControls.visible)
            DockSettings.downloadsStackIconStyle = 2
            tryVerify(() => customControls.visible)
            const themeButton = T.findFirst(page, o => o.objectName === "downloadsStackChooseThemeIcon")
            const imageButton = T.findFirst(page, o => o.objectName === "downloadsStackChooseImageIcon")
            const resetButton = T.findFirst(page, o => o.objectName === "downloadsStackResetCustomIcon")
            verify(themeButton)
            verify(imageButton)
            verify(resetButton)
            verify(themeButton.visible)
            verify(imageButton.visible)

            DockSettings.downloadsStackCustomIconName = "folder-red"
            compare(page.customIconSummary, "folder-red")
            DockSettings.downloadsStackCustomIconName = ""
            DockSettings.downloadsStackCustomIconPath = "file:///tmp/custom-icon.png"
            compare(page.customIconSummary, "file:///tmp/custom-icon.png")
            resetButton.clicked()
            compare(DockSettings.downloadsStackCustomIconName, "")
            compare(DockSettings.downloadsStackCustomIconPath, "")
        }

        function test_curvedStyleAndDirectionControls() {
            const component = Qt.createComponent(Qt.resolvedUrl("../../src/qml/settings/DownloadsPage.qml"))
            compare(component.status, Component.Ready, component.errorString())
            const page = createTemporaryObject(component, stage)
            verify(page)

            const style = T.findFirst(page, o => o.objectName === "downloadsStackCurvedStyle")
            const direction = T.findFirst(page, o => o.objectName === "downloadsStackCurvedDirection")
            const labelPosition = T.findFirst(page, o => o.objectName === "downloadsStackLabelPosition")
            verify(style)
            verify(direction)
            verify(labelPosition)
            compare(style.model.length, 2)
            compare(style.model[0], "Cards")
            compare(style.model[1], "Classic")
            compare(direction.model.length, 4)
            compare(direction.model[2], "Straight")
            compare(direction.model[3], "Right")
            compare(labelPosition.model.length, 3)
            compare(labelPosition.model[0], "Automatic")
            compare(labelPosition.model[1], "Left")
            compare(labelPosition.model[2], "Right")
            compare(DockSettings.downloadsStackLabelPosition, 0)
            verify(!style.visible)
            verify(!direction.visible)
            verify(!labelPosition.visible)

            DockSettings.downloadsStackMode = 3
            tryVerify(() => style.visible)
            verify(direction.visible)
            verify(!labelPosition.visible)
            style.activated(1)
            compare(DockSettings.downloadsStackCurvedStyle, 1)
            tryVerify(() => labelPosition.visible)
            direction.activated(3)
            compare(DockSettings.downloadsStackCurvedDirection, 3)
            labelPosition.activated(2)
            compare(DockSettings.downloadsStackLabelPosition, 2)
            compare(style.currentIndex, 1)
            compare(direction.currentIndex, 3)
            compare(labelPosition.currentIndex, 2)

            style.activated(0)
            tryVerify(() => !labelPosition.visible)

            DockSettings.downloadsStackMode = 2
            tryVerify(() => !style.visible)
            verify(!direction.visible)
            verify(!labelPosition.visible)
        }
    }
}
