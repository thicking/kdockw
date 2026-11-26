// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

import QtQuick
import org.kde.kirigamiaddons.formcard as FormCard
import com.thicking.kdockw 1.0

SettingsPage {
    id: page

    title: i18n("Downloads Stack")
    subtitle: i18n("Show the XDG Downloads folder as a Fan or a file grid")

    FormCard.FormHeader {
        title: i18n("Appearance")
    }
    FormCard.FormCard {
        FormCard.FormComboBoxDelegate {
            objectName: "downloadsStackMode"
            text: i18n("Display mode")
            description: i18n("Automatic uses Fan only when all files fit comfortably; otherwise it uses the scrollable Grid.")
            displayMode: FormCard.FormComboBoxDelegate.ComboBox
            model: [i18n("Automatic"), i18n("Fan"), i18n("Grid")]
            currentIndex: DockSettings.downloadsStackMode
            onActivated: index => DockSettings.downloadsStackMode = index
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormComboBoxDelegate {
            objectName: "downloadsStackIconStyle"
            text: i18n("Dock icon appearance")
            description: i18n("Stack shows real thumbnails or file type icons with the newest file in front.")
            displayMode: FormCard.FormComboBoxDelegate.ComboBox
            model: [i18n("Folder"), i18n("Stack")]
            currentIndex: DockSettings.downloadsStackIconStyle
            onActivated: index => DockSettings.downloadsStackIconStyle = index
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormComboBoxDelegate {
            objectName: "downloadsStackSortMode"
            text: i18n("Sort order")
            description: i18n("Files with a reliable creation time use it. Otherwise KDockW falls back to the modification time and does not pretend it is the download date.")
            displayMode: FormCard.FormComboBoxDelegate.ComboBox
            model: [i18n("Date added (newest first)"), i18n("Name"), i18n("Date modified (newest first)"), i18n("File type")]
            currentIndex: DockSettings.downloadsStackSortMode
            onActivated: index => DockSettings.downloadsStackSortMode = index
        }
    }

    FormCard.FormHeader {
        title: i18n("Download activity")
    }
    FormCard.FormCard {
        FormCard.FormSwitchDelegate {
            objectName: "downloadsStackShowProgress"
            text: i18n("Show download progress")
            description: i18n("Shows a vertical progress bar while a download is active. When the application reports no percentage, KDockW shows an indeterminate indicator instead.")
            checked: DockSettings.downloadsStackShowProgress
            onToggled: DockSettings.downloadsStackShowProgress = checked
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormSwitchDelegate {
            objectName: "downloadsStackCompletionAnimation"
            text: i18n("Animate when a download finishes")
            description: i18n("A short bounce marks a reliably detected completion. Existing files and cancelled downloads never trigger it.")
            checked: DockSettings.downloadsStackCompletionAnimation
            onToggled: DockSettings.downloadsStackCompletionAnimation = checked
        }
    }

    FormCard.FormHeader {
        title: i18n("Progress sources")
    }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            text: i18n("What KDockW can show")
            description: i18n("Temporary browser files such as .crdownload and .part show that a download is active. A percentage is shown only when a known browser publishes aggregate progress through the Unity LauncherEntry API. That percentage belongs to the browser's download activity as a whole, not to one file. Discover updates and arbitrary file copies are never treated as Downloads progress.")
        }
        FormCard.FormTextDelegate {
            text: i18n("No synthetic percentages")
            description: i18n("KDockW does not estimate progress from the current file size, does not read browser history databases, and does not require browser extensions.")
        }
    }
}
