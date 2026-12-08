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
            DockView.setPopupGlass(appliedWindow, false, false)
            appliedWindow = null
        }
        if (!targetWindow)
            return
        const enable = targetWindow.visible
        DockView.setPopupGlass(targetWindow,
            enable && blurEnabled,
            enable && contrastEnabled)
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
