// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

// Mock of the read-only DockGraphics QML singleton registered by
// Application. Tests may change the properties to model a hybrid, a single
// GPU or an unreadable topology; reset() restores the hybrid default.
pragma Singleton
import QtQuick

QtObject {
    property var devices: [
        {
            name: "card0",
            displayName: "Intel Corporation Alder Lake-P GT2 [Iris Xe Graphics]",
            driver: "i915",
            pciAddress: "0000:00:02.0",
            renderNode: "/dev/dri/renderD128",
            integrated: true,
            connectedOutput: true,
            bootVga: true,
            enabled: true
        },
        {
            name: "card1",
            displayName: "NVIDIA Corporation AD107M [GeForce RTX 4050 Max-Q / Mobile]",
            driver: "nvidia",
            pciAddress: "0000:01:00.0",
            renderNode: "/dev/dri/renderD129",
            integrated: false,
            connectedOutput: false,
            bootVga: false,
            enabled: true
        }
    ]
    property bool reliableTopology: true
    property int appliedPreference: 0
    property int effectivePreference: 1
    property string appliedDeviceName: "Intel Corporation Alder Lake-P GT2 [Iris Xe Graphics]"
    property string appliedDeviceId: "card0"
    property string selectionReason: "automatic: integrated GPU preferred"
    property bool hasIntegratedDevice: true
    property bool hasDiscreteDevice: true
    property string renderer: "Mesa Intel(R) Iris(R) Xe Graphics (TGL GT2)"
    property bool rendererKnown: true
    property string graphicsApi: "OpenGL"

    readonly property var _resettable: ["devices", "reliableTopology", "appliedPreference",
        "effectivePreference", "appliedDeviceName", "appliedDeviceId", "selectionReason",
        "hasIntegratedDevice", "hasDiscreteDevice", "renderer", "rendererKnown", "graphicsApi"]
    property var _defaults: ({})
    Component.onCompleted: {
        for (const k of _resettable) _defaults[k] = this[k]
    }

    function reset() {
        for (const k of _resettable) this[k] = _defaults[k]
    }
}
