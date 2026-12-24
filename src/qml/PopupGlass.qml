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
        if (appliedWindow && appliedWindow !== targetWindow) {
            // Only a still-visible window can be switched off safely. Turning
            // an effect off on a hidden window is the sequence that leaves a
            // stale ext_background_effect_surface_v1 behind in KWindowSystem
            // before 6.32 (KDE bug 522547): the next enable then sets a blur
            // region on a destroyed surface and KWin disconnects the dock.
            if (appliedWindow.visible)
                DockView.setPopupGlass(appliedWindow, false, false)
            appliedWindow = null
        }
        if (!targetWindow || !targetWindow.visible) {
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
