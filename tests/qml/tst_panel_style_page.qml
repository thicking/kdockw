// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

import QtQuick
import QtTest
import com.thicking.kdockw 1.0
import "../../src/qml/settings" as Settings
import "TestUtils.js" as T

Item {
    id: root
    width: 1000
    height: 1000

    Item {
        id: stage
        anchors.fill: parent
    }

    TestCase {
        name: "PanelStylePage"
        when: windowShown

        Component {
            id: pageComponent
            Settings.PanelStylePage { width: 960 }
        }

        function init() {
            KDockWMocks.resetAll()
        }

        function makePage() {
            const page = createTemporaryObject(pageComponent, stage)
            verify(page, "PanelStylePage failed to load")
            return page
        }

        function findAll(page, predicate) {
            return T.findAll(page, predicate)
        }

        function test_styleCardsAndTransparentPopupControls() {
            const page = makePage()
            compare(page.title, "Panel Style")
            DockSettings.backgroundStyle = 1
            tryVerify(() => findChild(page, "popupOpacitySlider") !== null)
            tryVerify(() => findChild(page, "popupBlurSwitch") !== null)
            tryVerify(() => findChild(page, "popupBlurNote") !== null)
            tryVerify(() => {
                const sliders = findAll(page, o => o.text === "Opacity" && o.from === 0)
                return sliders.length === 0 || !sliders[0].visible
            })
        }

        function test_acrylicCustomColorControlsFollowAccentChoice() {
            const page = makePage()
            DockSettings.backgroundStyle = 3
            DockSettings.useAccentColor = true
            verify(findChild(page, "acrylicCustomColorSwitch") !== null)
            tryVerify(() => !findChild(page, "acrylicCustomColorSwitch").visible)
            tryVerify(() => findChild(page, "acrylicColorDelegate") === null
                      || !findChild(page, "acrylicColorDelegate").visible)
            DockSettings.useAccentColor = false
            tryVerify(() => findChild(page, "acrylicCustomColorSwitch").visible)
            tryVerify(() => findChild(page, "acrylicColorDelegate") === null
                      || !findChild(page, "acrylicColorDelegate").visible)
            DockSettings.acrylicUseCustomColor = true
            tryVerify(() => findChild(page, "acrylicColorDelegate") !== null
                      && findChild(page, "acrylicColorDelegate").visible)
        }

        function test_switchingAllStylesKeepsThePageAlive() {
            const page = makePage()
            for (let style = 0; style < 4; ++style) {
                DockSettings.backgroundStyle = style
                tryVerify(() => page.visible)
            }
        }
    }
}
