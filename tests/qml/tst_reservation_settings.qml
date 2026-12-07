// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

import QtQuick
import QtTest
import com.thicking.kdockw 1.0
import "../../src/qml/settings" as Settings
import "TestUtils.js" as T

Item {
    width: 1000
    height: 1200

    Item {
        id: stage
        anchors.fill: parent
    }

    TestCase {
        name: "ReservationSettings"
        when: windowShown

        Component {
            id: behaviorPageComponent
            Settings.BehaviorPage { width: 960 }
        }

        function init() {
            KDockWMocks.resetAll()
            DockSettings.visibilityMode = 0
            DockSettings.reserveScreenSpace = true
            DockSettings.reservationStrategy = 0
        }

        function findSwitch(page, objectName) {
            const item = T.findFirst(page, object => object.objectName === objectName)
            verify(item, objectName + " is missing from Behavior")
            return item
        }

        function test_three_reservation_modes_are_explicit() {
            const page = createTemporaryObject(behaviorPageComponent, stage)
            verify(page, "BehaviorPage failed to load")
            const reserve = findSwitch(page, "reserveScreenSpaceSwitch")
            const compatibility = findSwitch(page, "plasmaCompatibilitySwitch")
            const warning = T.findFirst(page, object => object.objectName === "plasmaCompatibilityWarning")
            verify(warning, "compatibility warning is missing")

            compare(reserve.checked, true)
            compare(compatibility.checked, false)
            compare(compatibility.visible, true)
            compare(warning.visible, false)

            compatibility.checked = true
            compatibility.toggled()
            compare(DockSettings.reservationStrategy, 1)
            compare(warning.visible, true)

            compatibility.checked = false
            compatibility.toggled()
            compare(DockSettings.reservationStrategy, 0)
            compare(warning.visible, false)

            reserve.checked = false
            reserve.toggled()
            compare(DockSettings.reserveScreenSpace, false)
            compare(compatibility.visible, false)
            compare(warning.visible, false)
        }

        function test_compatibility_warning_wraps_without_eliding() {
            const page = createTemporaryObject(behaviorPageComponent, stage)
            verify(page, "BehaviorPage failed to load")
            page.width = 600
            page.visible = true
            wait(100)
            DockSettings.reservationStrategy = 1
            wait(100)
            const warning = T.findFirst(page, object => object.objectName === "plasmaCompatibilityWarning")
            verify(warning, "compatibility warning is missing")
            verify(warning.visible, "compatibility warning is not visible")
            compare(warning.textItem.wrapMode, Text.Wrap)
            compare(warning.textItem.elide, Text.ElideNone)
            verify(warning.textItem.lineCount >= 2, "warning did not wrap to multiple lines")
            verify(warning.textItem.contentWidth <= warning.textItem.width + 1,
                   "warning text is wider than its available width")
        }

        function test_compatibility_is_hidden_outside_always_visible() {
            const page = createTemporaryObject(behaviorPageComponent, stage)
            verify(page, "BehaviorPage failed to load")
            DockSettings.visibilityMode = 1
            const compatibility = findSwitch(page, "plasmaCompatibilitySwitch")
            compare(compatibility.visible, false)
        }

        function test_russian_labels() {
            if (!testRussianLocaleAvailable)
                skip("ru_RU.UTF-8 locale is not installed on this test host")

            const page = createTemporaryObject(behaviorPageComponent, stage)
            verify(page, "BehaviorPage failed to load")
            const reserve = findSwitch(page, "reserveScreenSpaceSwitch")
            const compatibility = findSwitch(page, "plasmaCompatibilitySwitch")
            const warning = T.findFirst(page, object => object.objectName === "plasmaCompatibilityWarning")
            compare(reserve.text, "Резервировать место на экране")
            compare(compatibility.text, "Совместимость с панелями Plasma (экспериментально)")
            compare(warning.text, "Экспериментальный режим. Панель, пересекающаяся с доком, всё ещё может быть смещена. При неподдерживаемой конфигурации KDockW вернётся к стандартному резервированию.")
        }
    }
}
