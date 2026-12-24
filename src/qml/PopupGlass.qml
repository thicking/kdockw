// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

import QtQuick
import com.thicking.kdockw 1.0

// Applies the shared KDockW popup glass to a native QQuickPopup window.
// KWindowEffects has no per-window blur-radius API: the Plasma compositor
// owns the blur radius. This object only controls whether the effect is on.
QtObject {
    id: root

    property var targetWindow: null
    property bool blurEnabled: false
    property bool contrastEnabled: false
    property var appliedWindow: null

    function apply() {
        // A disappearing target (popup closing) must not disable the old
        // window: it may still report visible while its native surface is
        // being torn down, and turning an effect off there is the sequence
        // that leaves a stale ext_background_effect_surface_v1 behind in
        // KWindowSystem before 6.32 (KDE bug 522547). The next enable then
        // sets a blur region on a destroyed surface and KWin disconnects
        // the dock. Only switch effects when a different window takes over.
        if (!targetWindow) {
            appliedWindow = null
            return
        }
        if (appliedWindow && appliedWindow !== targetWindow && appliedWindow.visible)
            DockView.setPopupGlass(appliedWindow, false, false)
        if (!targetWindow.visible) {
            // Do not touch KWindowEffects for a hidden surface: the window's
            // native surface may already be destroyed, and the tracked effect
            // must be left for KWindowSystem to reset on surface teardown.
            // apply() runs again when the window becomes visible.
            return
        }
        DockView.setPopupGlass(targetWindow, blurEnabled, contrastEnabled)
        appliedWindow = targetWindow
    }

    onTargetWindowChanged: apply()
    onBlurEnabledChanged: apply()
    onContrastEnabledChanged: apply()

    property Connections visibilityConnections: Connections {
        target: root.targetWindow
        function onVisibleChanged() { root.apply() }
    }
}
