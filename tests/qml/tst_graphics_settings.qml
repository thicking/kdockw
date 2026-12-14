// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

import QtQuick
import QtTest
import com.thicking.kdockw 1.0
import "../../src/qml/settings" as Settings
import "TestUtils.js" as T

Item {
    width: 900
    height: 800

    Item { id: stage; anchors.fill: parent }

    TestCase {
        name: "GraphicsSettings"
        when: windowShown

        Component { id: pageComponent; Settings.GraphicsPage { width: 800 } }

        function init() {
            KDockWMocks.resetAll()
        }

        function page() {
            const item = createTemporaryObject(pageComponent, stage)
            verify(item, "graphics settings page should load")
            return item
        }

        function radio(page, name) {
            const item = T.findFirst(page, candidate => candidate.objectName === name)
            verify(item, name + " should exist")
            return item
        }

        function notice(page, name) {
            return T.findFirst(page, candidate => candidate.objectName === name)
        }

        function test_automatic_is_default_and_modes_are_exclusive() {
            const settingsPage = page()
            const automatic = radio(settingsPage, "gpuPreferenceAutomatic")
            const integrated = radio(settingsPage, "gpuPreferenceIntegrated")
            const discrete = radio(settingsPage, "gpuPreferenceDiscrete")
            const system = radio(settingsPage, "gpuPreferenceSystem")

            verify(automatic.checked, "Automatic is selected for existing configurations")
            verify(!integrated.checked && !discrete.checked && !system.checked)
            verify(automatic.description.length > 40)
            verify(system.description.indexOf("does not change") !== -1)

            mouseClick(integrated)
            compare(DockSettings.gpuPreference, 1)
            verify(integrated.checked)
            verify(!automatic.checked && !discrete.checked && !system.checked)

            mouseClick(system)
            compare(DockSettings.gpuPreference, 3)
            verify(system.checked)
            verify(!automatic.checked && !integrated.checked && !discrete.checked)
        }

        function test_restart_notice_appears_only_after_a_change() {
            const settingsPage = page()
            const restart = notice(settingsPage, "gpuRestartNotice")
            verify(restart, "restart notice should exist")
            verify(!restart.visible, "no restart needed before a change")

            mouseClick(radio(settingsPage, "gpuPreferenceDiscrete"))
            compare(DockSettings.gpuPreference, 2)
            verify(restart.visible, "restart notice should appear after a change")
            verify(restart.text.indexOf("Restart KDockW") !== -1)
        }

        function test_discrete_selection_shows_the_power_warning() {
            const settingsPage = page()

            mouseClick(radio(settingsPage, "gpuPreferenceDiscrete"))
            compare(DockSettings.gpuPreference, 2)
            const warning = T.findFirst(settingsPage, item =>
                item.type !== undefined && item.text !== undefined
                && item.text.indexOf("increases power consumption") !== -1)
            verify(warning, "discrete GPU warning should be present")
            verify(warning.visible, "discrete GPU warning should be visible")

            mouseClick(radio(settingsPage, "gpuPreferenceAutomatic"))
            compare(DockSettings.gpuPreference, 0)
            verify(!warning.visible, "warning should disappear for Automatic")
        }

        function test_real_device_names_are_listed() {
            const settingsPage = page()
            const intel = T.findFirst(settingsPage, item =>
                item.text !== undefined && item.text.indexOf("Iris Xe") !== -1)
            const nvidia = T.findFirst(settingsPage, item =>
                item.text !== undefined && item.text.indexOf("GeForce RTX 4050") !== -1)
            verify(intel, "integrated GPU name should be shown")
            verify(nvidia, "discrete GPU name should be shown")
            verify(nvidia.description.indexOf("Discrete GPU") !== -1)
            verify(intel.description.indexOf("Integrated GPU") !== -1)
        }

        function test_unavailable_devices_cannot_be_selected() {
            const settingsPage = page()
            DockGraphics.hasIntegratedDevice = false
            DockGraphics.devices = [{
                name: "card0",
                displayName: "NVIDIA Corporation AD107M [GeForce RTX 4050 Max-Q / Mobile]",
                driver: "nvidia",
                pciAddress: "0000:01:00.0",
                renderNode: "/dev/dri/renderD128",
                integrated: false,
                connectedOutput: true,
                bootVga: true,
                enabled: true
            }]
            verify(!radio(settingsPage, "gpuPreferenceIntegrated").enabled,
                   "Integrated must be disabled without an integrated GPU")
            verify(radio(settingsPage, "gpuPreferenceDiscrete").enabled,
                   "Discrete stays available on a single discrete GPU")
            verify(radio(settingsPage, "gpuPreferenceAutomatic").enabled)
            verify(radio(settingsPage, "gpuPreferenceSystem").enabled)
        }

        function test_unknown_topology_keeps_automatic_and_system_only() {
            const settingsPage = page()
            DockGraphics.reliableTopology = false
            DockGraphics.hasIntegratedDevice = false
            DockGraphics.hasDiscreteDevice = false
            DockGraphics.devices = []
            DockGraphics.appliedDeviceName = ""
            verify(!radio(settingsPage, "gpuPreferenceIntegrated").enabled,
                   "unknown topology must not offer Integrated")
            verify(!radio(settingsPage, "gpuPreferenceDiscrete").enabled,
                   "unknown topology must not offer Discrete")
            verify(radio(settingsPage, "gpuPreferenceAutomatic").enabled)
            verify(radio(settingsPage, "gpuPreferenceSystem").enabled)
            verify(!notice(settingsPage, "gpuActiveDevice").visible)
        }

        function test_active_device_and_renderer_are_reported() {
            const settingsPage = page()
            const active = notice(settingsPage, "gpuActiveDevice")
            const renderer = notice(settingsPage, "gpuActiveRenderer")
            verify(active.visible)
            compare(active.description.indexOf("Iris Xe") !== -1, true)
            verify(renderer.description.indexOf("Iris") !== -1)
            verify(renderer.description.indexOf("OpenGL") !== -1)
        }

        function test_a_failed_explicit_selection_reports_the_fallback() {
            const settingsPage = page()
            DockGraphics.appliedPreference = 2
            DockGraphics.effectivePreference = 3
            DockGraphics.appliedDeviceName = ""
            const fallback = notice(settingsPage, "gpuFallbackNotice")
            verify(fallback.visible, "fallback notice should be visible")
            verify(fallback.text.indexOf("discrete GPU was not available") !== -1)
            verify(!notice(settingsPage, "gpuActiveDevice").visible)
        }
    }
}
