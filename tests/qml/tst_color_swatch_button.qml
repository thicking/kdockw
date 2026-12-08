// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

import QtQuick
import QtTest
import "../../src/qml/settings" as Settings

Item {
    id: root
    width: 320
    height: 240

    Item {
        id: stage
        anchors.fill: parent
    }

    TestCase {
        name: "ColorSwatchButton"
        when: windowShown

        Component {
            id: swatchComponent
            Settings.ColorSwatchButton {
                width: 40
                height: 40
                accessibleName: "Test color"
                dialogTitle: "Choose test color"
            }
        }

        function test_repeatedDialogRecreationKeepsTheSelectedColor() {
            const swatch = createTemporaryObject(swatchComponent, stage)
            verify(swatch, "ColorSwatchButton failed to load")
            const loader = findChild(swatch, "colorDialogLoader")
            verify(loader, "color dialog loader is missing")

            swatch.color = "#123456"
            for (let attempt = 0; attempt < 30; ++attempt) {
                swatch.openColorDialog()
                tryVerify(() => loader.active, 2000,
                          "color dialog was not created on attempt " + attempt)
                verify(loader.item, "color dialog item is missing")
                compare(loader.item.selectedColor, swatch.color)
                swatch.closeColorDialog()
                tryVerify(() => !loader.active, 2000,
                          "color dialog was not destroyed on attempt " + attempt)
            }
        }

        function test_captureDialogVisuals() {
            const dir = ApplicationLauncherStateFixture.captureDirectory
            if (!dir || dir.length === 0)
                skip("set KDOCKW_CAPTURE_DIR to capture color-dialog evidence")
            const swatch = createTemporaryObject(swatchComponent, stage)
            const loader = findChild(swatch, "colorDialogLoader")
            verify(loader)

            function capture(name) {
                swatch.openColorDialog()
                tryVerify(() => loader.active && loader.item, 3000,
                          "color dialog did not open for " + name)
                wait(500)
                verify(ApplicationLauncherStateFixture.captureWindowByTitle(
                           swatch.dialogTitle, dir + "/" + name + ".png"),
                       "could not capture " + name)
                swatch.closeColorDialog()
                tryVerify(() => !loader.active)
            }

            capture("color-dialog-first")
            capture("color-dialog-reopen")
        }

        function test_acceptUpdatesTheSettingAndCloses() {
            const swatch = createTemporaryObject(swatchComponent, stage, { color: "#334455" })
            const loader = findChild(swatch, "colorDialogLoader")
            swatch.picked.connect(color => swatch.color = color)
            swatch.openColorDialog()
            tryVerify(() => loader.active && loader.item)
            loader.item.selectedColor = "#abcdef"
            loader.item.accepted()
            tryVerify(() => swatch.color.toString() === "#abcdef")
            tryVerify(() => !loader.active)
        }

        function test_cancelDoesNotEmitPicked() {
            const swatch = createTemporaryObject(swatchComponent, stage, { color: "#334455" })
            let picked = 0
            swatch.picked.connect(() => ++picked)
            swatch.openColorDialog()
            const loader = findChild(swatch, "colorDialogLoader")
            tryVerify(() => loader.active && loader.item)
            loader.item.rejected()
            tryVerify(() => !loader.active)
            compare(picked, 0)
            compare(swatch.color, "#334455")
        }
    }
}
