// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

import QtQuick
import QtTest
import com.thicking.kdockw 1.0
import "../../src/qml/settings" as Settings
import "TestUtils.js" as T

Item {
    width: 900
    height: 600

    Item { id: stage; anchors.fill: parent }

    TestCase {
        name: "ApplicationLauncherSettings"
        when: windowShown

        Component { id: pageComponent; Settings.ApplicationLauncherPage { width: 800 } }

        function init() { KDockWMocks.resetAll() }

        function test_window_options_update_settings() {
            const page = createTemporaryObject(pageComponent, stage)
            verify(page)
            const compact = T.findFirst(page, object => object.objectName === "applicationLauncherCompactCloseButton")
            const counter = T.findFirst(page, object => object.objectName === "applicationLauncherShowPageCounter")
            const opacity = T.findFirst(page, object => object.objectName === "applicationLauncherBackgroundOpacity")
            verify(compact && counter && opacity)
            compare(opacity.from, 55)
            compare(opacity.to, 100)
            compare(compact.checked, false)
            compact.checked = true
            compact.toggled()
            compare(DockSettings.applicationLauncherCompactCloseButton, true)
            compare(counter.checked, true)
            counter.checked = false
            counter.toggled()
            compare(DockSettings.applicationLauncherShowPageCounter, false)
            opacity.moved(60)
            compare(DockSettings.applicationLauncherBackgroundOpacity, 0.6)
        }

        function test_reset_size_restores_the_current_style_default() {
            const page = createTemporaryObject(pageComponent, stage)
            verify(page)
            const reset = T.findFirst(page, object => object.objectName === "applicationLauncherResetSize")
            verify(reset, "reset size control is missing")

            DockSettings.applicationLauncherLaunchpadWidth = 420
            DockSettings.applicationLauncherLaunchpadHeight = 380
            DockSettings.applicationLauncherStyle = "launchpad"
            reset.clicked()
            compare(DockSettings.applicationLauncherLaunchpadWidth, 900)
            compare(DockSettings.applicationLauncherLaunchpadHeight, 600)

            DockSettings.applicationLauncherStartWidth = 400
            DockSettings.applicationLauncherStartHeight = 340
            DockSettings.applicationLauncherStyle = "start"
            reset.clicked()
            compare(DockSettings.applicationLauncherStartWidth, 680)
            compare(DockSettings.applicationLauncherStartHeight, 600)

            DockSettings.applicationLauncherHierarchicalWidth = 400
            DockSettings.applicationLauncherHierarchicalHeight = 340
            DockSettings.applicationLauncherStyle = "hierarchical"
            reset.clicked()
            compare(DockSettings.applicationLauncherHierarchicalWidth, 800)
            compare(DockSettings.applicationLauncherHierarchicalHeight, 600)
        }

        function test_style_labels_match_the_internal_style_ids() {
            const page = createTemporaryObject(pageComponent, stage)
            verify(page)
            compare(page.styleIds, ["launchpad", "start", "hierarchical"])
            compare(page.styleLabel(0), "macOS Launchpad")
            compare(page.styleLabel(1), "Windows Start")
            compare(page.styleLabel(2), "KDE Hierarchical")
        }

        function test_all_styles_are_selectable_and_apply_immediately() {
            const page = createTemporaryObject(pageComponent, stage)
            verify(page)
            compare(page.styleIds, ["launchpad", "start", "hierarchical"])
            const selector = T.findFirst(page, object => object.objectName === "applicationLauncherStyleSelector")
            verify(selector, "style selector is missing")
            compare(selector.currentIndex, 0)

            selector.activated(1)
            compare(DockSettings.applicationLauncherStyle, "start")
            selector.activated(2)
            compare(DockSettings.applicationLauncherStyle, "hierarchical")
            DockSettings.applicationLauncherStyle = "start"
            tryCompare(selector, "currentIndex", 1)
        }
    }
}
