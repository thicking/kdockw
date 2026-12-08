// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

// Opt-in visual evidence matrix for dock/popup appearance. Set
// KDOCKW_CAPTURE_DIR to write PNGs; ordinary CTest runs skip it.
import QtQuick
import QtTest
import org.kde.kirigami as Kirigami
import com.thicking.kdockw 1.0
import "../../src/qml" as Dock
import "../../src/qml/settings" as Settings

Item {
    id: root
    width: 1200
    height: 800

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: "#1b2735" }
            GradientStop { position: 1; color: "#6b7d8f" }
        }
    }

    Item {
        id: stage
        anchors.fill: parent
    }

    Rectangle {
        id: anchor
        x: 560
        y: 700
        width: 48
        height: 48
        color: "#5579aa"
    }

    Settings.MiniDock {
        id: dock
        width: 420
        height: 82
        x: 390
        y: 680
        unit: 1
        edge: 1
        interactiveHover: false
        zoomInDuration: 0
        zoomOutDuration: 0
        backgroundStyle: 2
    }

    Dock.ApplicationLauncherPopup {
        id: launcher
        dockRoot: root
        anchorItem: anchor
        screenGeometry: Qt.rect(0, 0, root.width, root.height)
        enablePlasmaFavoritesSource: false
    }

    TestCase {
        name: "AppearanceMatrix"
        when: windowShown

        readonly property color headerColor: "#e6e7e9"
        readonly property color accentColor: "#3daee9"

        function init() {
            KDockWMocks.resetAll()
            DockView.edge = 1
            DockView.screenGeometry = Qt.rect(0, 0, root.width, root.height)
            DockView.availableGeometry = Qt.rect(0, 0, 0, 0)
            DockVisibility.dockVisible = true
            DockSettings.backgroundOpacity = 0.85
            DockSettings.backgroundStyle = 2
            DockSettings.useAccentColor = false
            DockSettings.useSystemColor = false
            DockSettings.tintColor = "#4b4144"
            if (typeof DockSettings.acrylicUseCustomColor !== "undefined") {
                DockSettings.acrylicUseCustomColor = false
                DockSettings.acrylicTintColor = "#4b4144"
            }
            if (typeof DockSettings.popupBackgroundOpacity !== "undefined") {
                DockSettings.popupBackgroundOpacity = 0.72
                DockSettings.popupBlurEnabled = true
            }
            DockModel.applicationLauncherState.style = "launchpad"
            DockModel.applicationCatalog.resetLoading()
            DockModel.applicationCatalog.applications = []
            DockModel.applicationCatalog.menuTree = []
            launcher.openFor(anchor)
            tryVerify(() => launcher.visible)
        }

        function cleanup() {
            if (launcher.visible)
                launcher.close()
        }

        function hasPopupColorProperty() {
            return typeof DockView.popupBackgroundColor !== "undefined"
        }

        function setStyle(style, customColor) {
            DockSettings.backgroundStyle = style
            const after = hasPopupColorProperty()
            if (style === 0) {
                // Simulate a stale UseAccentColor value from another style.
                DockSettings.useAccentColor = true
                DockView.backgroundColor = after ? headerColor : accentColor
                if (after)
                    DockView.popupBackgroundColor = headerColor
            } else if (style === 1) {
                DockSettings.useAccentColor = false
                DockView.backgroundColor = "transparent"
                if (after)
                    DockView.popupBackgroundColor = Qt.rgba(0.94, 0.94, 0.94, 0.72)
            } else if (style === 2) {
                DockSettings.useAccentColor = false
                DockSettings.useSystemColor = false
                DockSettings.tintColor = customColor || "#4b4144"
                DockView.backgroundColor = Qt.rgba(0.29, 0.25, 0.27, 0.85)
                if (after)
                    DockView.popupBackgroundColor = DockView.backgroundColor
            } else {
                DockSettings.useAccentColor = customColor === undefined
                DockSettings.acrylicUseCustomColor = !DockSettings.useAccentColor
                DockSettings.acrylicTintColor = customColor || "#4b4144"
                DockView.backgroundColor = DockSettings.useAccentColor
                    ? Qt.rgba(0.24, 0.68, 0.91, 0.85)
                    : Qt.rgba(0.29, 0.25, 0.27, 0.85)
                if (after)
                    DockView.popupBackgroundColor = DockView.backgroundColor
            }
            dock.backgroundStyle = style
            dock.useAccentColor = DockSettings.useAccentColor
            dock.useSystemColor = DockSettings.useSystemColor
            dock.tintColor = DockSettings.tintColor
            if (typeof dock.acrylicUseCustomColor !== "undefined") {
                dock.acrylicUseCustomColor = DockSettings.acrylicUseCustomColor
                dock.acrylicTintColor = DockSettings.acrylicTintColor
            }
            dock.backgroundOpacity = DockSettings.backgroundOpacity
        }

        function capture(name) {
            const dir = ApplicationLauncherStateFixture.captureDirectory
            if (!dir || dir.length === 0)
                skip("set KDOCKW_CAPTURE_DIR to capture appearance evidence")
            wait(250)
            verify(ApplicationLauncherStateFixture.capture(root, dir + "/" + name + "-desktop.png"),
                   "could not capture " + name + " desktop")
            verify(ApplicationLauncherStateFixture.capture(launcher.contentItem,
                                                             dir + "/" + name + "-launcher.png"),
                   "could not capture " + name + " launcher")
        }

        function test_panelInheritAndTransparent() {
            setStyle(0)
            capture("panel-inherit")
            setStyle(1)
            capture("transparent")
        }

        function test_tintedAndAcrylic() {
            setStyle(2)
            capture("tinted")
            setStyle(3)
            capture("acrylic-accent")
            setStyle(3, "#2f6f5e")
            capture("acrylic-custom")
        }
    }
}
