// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import com.thicking.kdockw 1.0

SettingsPage {
    id: page
    title: i18n("Graphics & Performance")
    subtitle: i18n("Choose which graphics processor renders the dock and check what is actually in use")

    readonly property bool preferenceChanged:
        DockSettings.gpuPreference !== DockGraphics.appliedPreference

    readonly property bool integratedAvailable: DockGraphics.reliableTopology
        && DockGraphics.hasIntegratedDevice

    readonly property bool discreteAvailable: DockGraphics.reliableTopology
        && DockGraphics.hasDiscreteDevice

    // Only set when the requested mode could not be fulfilled at startup.
    readonly property string fallbackWarning: {
        if (DockGraphics.effectivePreference === DockGraphics.appliedPreference) {
            return ""
        }
        if (DockGraphics.appliedPreference === 1) {
            return i18n("The integrated GPU was not available, so the system GPU is used.")
        }
        if (DockGraphics.appliedPreference === 2) {
            return i18n("The discrete GPU was not available, so the system GPU is used.")
        }
        return ""
    }

    FormCard.FormHeader {
        title: i18n("Dock renderer")
    }

    FormCard.FormCard {
        QQC2.ButtonGroup { id: gpuGroup }

        FormCard.FormRadioDelegate {
            objectName: "gpuPreferenceAutomatic"
            text: i18n("Automatic")
            description: i18n("Prefers the integrated GPU so the dock stays efficient and does not wake the discrete GPU. Falls back to the discrete GPU only when no integrated GPU is usable.")
            checked: DockSettings.gpuPreference === 0
            QQC2.ButtonGroup.group: gpuGroup
            onToggled: if (checked) DockSettings.gpuPreference = 0
        }

        FormCard.FormDelegateSeparator {}

        FormCard.FormRadioDelegate {
            objectName: "gpuPreferenceIntegrated"
            text: i18n("Integrated")
            description: i18n("Render the dock on the integrated GPU. This is the lowest-power option on a hybrid laptop.")
            enabled: page.integratedAvailable
            checked: DockSettings.gpuPreference === 1
            QQC2.ButtonGroup.group: gpuGroup
            onToggled: if (checked) DockSettings.gpuPreference = 1
        }

        FormCard.FormDelegateSeparator {}

        FormCard.FormRadioDelegate {
            objectName: "gpuPreferenceDiscrete"
            text: i18n("Discrete")
            description: i18n("Render the dock on the discrete GPU. Window previews keep their own compatibility setting.")
            enabled: page.discreteAvailable
            checked: DockSettings.gpuPreference === 2
            QQC2.ButtonGroup.group: gpuGroup
            onToggled: if (checked) DockSettings.gpuPreference = 2
        }

        FormCard.FormDelegateSeparator {}

        FormCard.FormRadioDelegate {
            objectName: "gpuPreferenceSystem"
            text: i18n("System Default")
            description: i18n("Use the graphics processor chosen by the Plasma session. KDockW does not change any graphics environment variables.")
            checked: DockSettings.gpuPreference === 3
            QQC2.ButtonGroup.group: gpuGroup
            onToggled: if (checked) DockSettings.gpuPreference = 3
        }
    }

    Kirigami.InlineMessage {
        Layout.fillWidth: true
        Layout.maximumWidth: page.maximumContentWidth
        Layout.alignment: Qt.AlignHCenter
        visible: DockSettings.gpuPreference === 2
        type: Kirigami.MessageType.Warning
        text: i18n("Using the discrete GPU increases power consumption and fan noise, and may wake the GPU while KDockW is idle. Use it only if the integrated GPU cannot render the dock correctly.")
    }

    Kirigami.InlineMessage {
        objectName: "gpuRestartNotice"
        Layout.fillWidth: true
        Layout.maximumWidth: page.maximumContentWidth
        Layout.alignment: Qt.AlignHCenter
        visible: page.preferenceChanged
        type: Kirigami.MessageType.Information
        text: i18n("Restart KDockW to apply this graphics processor. The setting is applied before the dock window and its graphics context are created.")
    }

    Kirigami.InlineMessage {
        objectName: "gpuFallbackNotice"
        Layout.fillWidth: true
        Layout.maximumWidth: page.maximumContentWidth
        Layout.alignment: Qt.AlignHCenter
        visible: page.fallbackWarning.length > 0
        type: Kirigami.MessageType.Warning
        text: page.fallbackWarning
    }

    FormCard.FormHeader {
        title: i18n("Currently in use")
    }

    FormCard.FormCard {
        FormCard.FormTextDelegate {
            text: i18n("Mode selected at startup")
            description: page.preferenceLabel(DockGraphics.appliedPreference)
        }

        FormCard.FormDelegateSeparator {}

        FormCard.FormTextDelegate {
            objectName: "gpuActiveDevice"
            visible: DockGraphics.appliedDeviceName.length > 0
            text: i18n("Device selected at startup")
            description: DockGraphics.appliedDeviceName
        }

        FormCard.FormDelegateSeparator {
            visible: DockGraphics.appliedDeviceName.length > 0
        }

        FormCard.FormTextDelegate {
            objectName: "gpuActiveRenderer"
            text: i18n("Active renderer")
            description: {
                const base = (DockGraphics.rendererKnown && DockGraphics.renderer.length > 0)
                    ? DockGraphics.renderer
                    : i18n("Not reported yet")
                if (DockGraphics.graphicsApi.length === 0) {
                    return base
                }
                return base + " · " + page.graphicsApiLabel(DockGraphics.graphicsApi)
            }
        }
    }

    FormCard.FormHeader {
        title: i18n("Detected graphics processors")
    }

    FormCard.FormCard {
        FormCard.FormTextDelegate {
            visible: !DockGraphics.reliableTopology || DockGraphics.devices.length === 0
            text: i18n("Graphics processors not detected")
            description: i18n("KDockW could not read the graphics topology of this system. Automatic and system selection still start the dock with the GPU chosen by the Plasma session.")
        }

        Repeater {
            model: DockGraphics.devices

            ColumnLayout {
                required property int index
                required property var modelData

                Layout.fillWidth: true
                spacing: 0
                visible: DockGraphics.reliableTopology

                FormCard.FormTextDelegate {
                    Layout.fillWidth: true
                    text: modelData.displayName
                    description: page.deviceDescription(modelData)
                }

                FormCard.FormDelegateSeparator {
                    Layout.fillWidth: true
                    visible: index < DockGraphics.devices.length - 1
                }
            }
        }
    }

    FormCard.FormHeader {
        title: i18n("Window previews")
    }

    FormCard.FormCard {
        FormCard.FormTextDelegate {
            text: i18n("Independent of the dock renderer")
            description: i18n("Window previews keep using the compatibility mode chosen in Window Preview settings; changing the dock GPU does not affect them. If previews appear black, enable compatibility mode there.")
        }
    }

    function preferenceLabel(value) {
        switch (value) {
        case 1:
            return i18n("Integrated")
        case 2:
            return i18n("Discrete")
        case 3:
            return i18n("System Default")
        default:
            return i18n("Automatic")
        }
    }

    function graphicsApiLabel(api) {
        switch (api) {
        case "software":
            return i18n("software rendering")
        case "OpenGL":
            return i18n("OpenGL")
        case "Vulkan":
            return i18n("Vulkan")
        case "null":
            return i18n("no graphics context")
        default:
            return api
        }
    }

    function deviceDescription(device) {
        const parts = []
        if (device.integrated) {
            parts.push(i18n("Integrated GPU"))
        } else {
            parts.push(i18n("Discrete GPU"))
        }
        if (device.connectedOutput) {
            parts.push(i18n("connected display"))
        }
        if (device.pciAddress.length > 0) {
            parts.push(device.pciAddress)
        }
        if (device.driver.length > 0) {
            parts.push(device.driver)
        }
        return parts.join(" · ")
    }
}
