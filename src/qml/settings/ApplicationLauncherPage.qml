// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

import QtQuick
import org.kde.kirigamiaddons.delegates as Delegates
import org.kde.kirigamiaddons.formcard as FormCard
import com.thicking.kdockw 1.0

SettingsPage {
    id: rootPage

    readonly property var styleIds: ["launchpad", "start", "hierarchical"]

    title: i18n("Application Launcher")
    subtitle: i18n("Choose how applications are browsed from the dock")

    function styleLabel(index) {
        switch (index) {
        case 0: return i18n("macOS Launchpad")
        case 1: return i18n("Windows Start")
        case 2: return i18n("KDE Hierarchical")
        default: return ""
        }
    }

    function styleIndex(style) {
        const index = styleIds.indexOf(style)
        return index >= 0 ? index : 0
    }

    function resetCurrentSize() {
        if (DockSettings.applicationLauncherStyle === "start") {
            DockSettings.applicationLauncherStartWidth = 680
            DockSettings.applicationLauncherStartHeight = 600
        } else if (DockSettings.applicationLauncherStyle === "hierarchical") {
            DockSettings.applicationLauncherHierarchicalWidth = 800
            DockSettings.applicationLauncherHierarchicalHeight = 600
        } else {
            DockSettings.applicationLauncherLaunchpadWidth = 900
            DockSettings.applicationLauncherLaunchpadHeight = 600
        }
    }

    FormCard.FormHeader {
        title: i18n("Menu style")
    }
    FormCard.FormCard {
        FormCard.FormComboBoxDelegate {
            id: styleSelector
            objectName: "applicationLauncherStyleSelector"
            text: i18n("Application Launcher style")
            description: i18n("The selected style is applied immediately to every Application Launcher widget.")
            displayMode: FormCard.FormComboBoxDelegate.ComboBox
            comboBoxDelegate: Delegates.RoundedItemDelegate {
                required property int index
                text: rootPage.styleLabel(index)
                highlighted: styleSelector.highlightedIndex === index
            }
            model: rootPage.styleIds
            currentIndex: rootPage.styleIndex(DockSettings.applicationLauncherStyle)
            displayText: rootPage.styleLabel(rootPage.styleIndex(DockSettings.applicationLauncherStyle))
            onActivated: index => {
                if (index >= 0 && index < rootPage.styleIds.length)
                    DockSettings.applicationLauncherStyle = rootPage.styleIds[index]
            }
        }
    }

    FormCard.FormHeader {
        title: i18n("Window")
    }
    FormCard.FormCard {
        FormCard.FormSwitchDelegate {
            objectName: "applicationLauncherCompactCloseButton"
            text: i18n("Compact close button")
            description: i18n("Use the circular close button from window previews instead of the larger labelled button.")
            checked: DockSettings.applicationLauncherCompactCloseButton
            onToggled: DockSettings.applicationLauncherCompactCloseButton = checked
        }
        FormCard.FormSwitchDelegate {
            objectName: "applicationLauncherShowPageCounter"
            text: i18n("Show page number")
            description: i18n("Show “Page X of Y” in macOS Launchpad. The page dots remain available when this is off.")
            checked: DockSettings.applicationLauncherShowPageCounter
            onToggled: DockSettings.applicationLauncherShowPageCounter = checked
        }
        FormCard.FormDelegateSeparator {}
        SliderDelegate {
            objectName: "applicationLauncherBackgroundOpacity"
            text: i18n("Launcher background opacity")
            description: i18n("Separate from the dock panel background. Text and icons stay opaque; 55% is the minimum.")
            from: 55
            to: 100
            stepSize: 5
            value: Math.round(DockSettings.applicationLauncherBackgroundOpacity * 100)
            valueText: i18nc("@label percentage", "%1%", value)
            onMoved: value => DockSettings.applicationLauncherBackgroundOpacity = value / 100
        }
        FormCard.FormTextDelegate {
            text: i18n("Launcher size")
            description: i18n("Drag the bottom-right corner of the launcher to resize it. The size is saved separately for each style.")
        }
        FormCard.FormButtonDelegate {
            objectName: "applicationLauncherResetSize"
            text: i18n("Reset launcher size")
            description: i18n("Restore the default size for the current style.")
            onClicked: rootPage.resetCurrentSize()
        }
    }

    FormCard.FormHeader {
        title: i18n("Windows Start pinned applications")
    }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            text: i18n("Manage pinned applications")
            description: i18n("Open an Application Launcher widget and use Pin, Unpin, and the order arrows in Windows Start.")
        }
    }
}
