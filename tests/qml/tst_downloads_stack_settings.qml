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
    }
}
