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

    title: i18n("Downloads Stack")
    subtitle: i18n("Show the XDG Downloads folder as a curved stack, Fan, or file grid")

    readonly property string customIconSummary: {
        if (DockSettings.downloadsStackCustomIconPath.length > 0)
            return DockSettings.downloadsStackCustomIconPath
        if (DockSettings.downloadsStackCustomIconName.length > 0)
            return DockSettings.downloadsStackCustomIconName
        return i18n("No custom icon selected; the theme Folder icon is used")
    }

    function chooseThemeIcon() {
        const name = DockModel.chooseDownloadsStackThemeIcon(Window.window)
        if (name.length > 0) {
            DockSettings.downloadsStackCustomIconName = name
            DockSettings.downloadsStackCustomIconPath = ""
        }
    }

    function chooseImageIcon() {
        const url = DockModel.chooseDownloadsStackImage(Window.window)
        if (url.toString().length > 0) {
            DockSettings.downloadsStackCustomIconPath = url.toString()
            DockSettings.downloadsStackCustomIconName = ""
        }
    }

    FormCard.FormHeader {
        title: i18n("Appearance")
    }
    FormCard.FormCard {
        FormCard.FormComboBoxDelegate {
            objectName: "downloadsStackMode"
            text: i18n("Display mode")
            description: i18n("Curved arranges files as a compact curved column. Automatic uses Fan only when all files fit comfortably; otherwise it uses the scrollable Grid.")
            displayMode: FormCard.FormComboBoxDelegate.ComboBox
            model: [i18n("Automatic"), i18n("Fan"), i18n("Grid"), i18n("Curved")]
            currentIndex: DockSettings.downloadsStackMode
            onActivated: index => DockSettings.downloadsStackMode = index
        }
        FormCard.FormComboBoxDelegate {
            objectName: "downloadsStackCurvedStyle"
            visible: DockSettings.downloadsStackMode === 3
            text: i18n("Curved style")
            description: i18n("Classic shows large icons with compact name labels. Cards keep the compact card layout.")
            displayMode: FormCard.FormComboBoxDelegate.ComboBox
            model: [i18n("Cards"), i18n("Classic")]
            currentIndex: DockSettings.downloadsStackCurvedStyle
            onActivated: index => DockSettings.downloadsStackCurvedStyle = index
        }
        FormCard.FormComboBoxDelegate {
            objectName: "downloadsStackCurvedDirection"
            visible: DockSettings.downloadsStackMode === 3
            text: i18n("Curved direction")
            description: i18n("Automatic bends toward the side with more room. Straight keeps the column vertical.")
            displayMode: FormCard.FormComboBoxDelegate.ComboBox
            model: [i18n("Automatic"), i18n("Left"), i18n("Straight"), i18n("Right")]
            currentIndex: DockSettings.downloadsStackCurvedDirection
            onActivated: index => DockSettings.downloadsStackCurvedDirection = index
        }
        FormCard.FormComboBoxDelegate {
            objectName: "downloadsStackLabelPosition"
            visible: DockSettings.downloadsStackMode === 3
                && DockSettings.downloadsStackCurvedStyle === 1
            text: i18n("Label position")
            description: i18n("Choose which side of the file icons the labels appear on. Automatic considers the available screen space.")
            displayMode: FormCard.FormComboBoxDelegate.ComboBox
            model: [i18n("Automatic"), i18n("Left"), i18n("Right")]
            currentIndex: DockSettings.downloadsStackLabelPosition
            onActivated: index => DockSettings.downloadsStackLabelPosition = index
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormComboBoxDelegate {
            objectName: "downloadsStackIconStyle"
            text: i18n("Dock icon appearance")
            description: i18n("Stack shows real thumbnails or file type icons with the newest file in front. Custom uses your own theme icon or image.")
            displayMode: FormCard.FormComboBoxDelegate.ComboBox
            model: [i18n("Folder"), i18n("Stack"), i18n("Custom")]
            currentIndex: DockSettings.downloadsStackIconStyle
            onActivated: index => DockSettings.downloadsStackIconStyle = index
        }
        FormCard.FormDelegateSeparator { visible: DockSettings.downloadsStackIconStyle === 2 }
        FormCard.AbstractFormDelegate {
            objectName: "downloadsStackCustomIconControls"
            visible: DockSettings.downloadsStackIconStyle === 2
            text: i18n("Custom icon")
            contentItem: RowLayout {
                spacing: Kirigami.Units.smallSpacing

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    QQC2.Label {
                        text: i18n("Custom icon")
                        font.weight: Font.DemiBold
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: page.customIconSummary
                        color: Kirigami.Theme.disabledTextColor
                        elide: Text.ElideMiddle
                        font.pixelSize: Math.max(10, Math.round(Kirigami.Units.gridUnit * 0.6))
                    }
                }

                Item {
                    Layout.preferredWidth: 32
                    Layout.preferredHeight: 32
                    Image {
                        anchors.fill: parent
                        visible: DockSettings.downloadsStackCustomIconPath.length > 0
                        source: DockSettings.downloadsStackCustomIconPath
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                    }
                    Kirigami.Icon {
                        anchors.fill: parent
                        visible: DockSettings.downloadsStackCustomIconPath.length === 0
                        source: DockSettings.downloadsStackCustomIconName.length > 0
                            ? DockSettings.downloadsStackCustomIconName : "folder-download"
                        fallback: "folder"
                    }
                }
                Item { Layout.fillWidth: true }
                QQC2.Button {
                    objectName: "downloadsStackChooseThemeIcon"
                    text: i18n("Theme icon…")
                    onClicked: page.chooseThemeIcon()
                }
                QQC2.Button {
                    objectName: "downloadsStackChooseImageIcon"
                    text: i18n("Image…")
                    onClicked: page.chooseImageIcon()
                }
                QQC2.Button {
                    objectName: "downloadsStackResetCustomIcon"
                    text: i18n("Reset")
                    enabled: DockSettings.downloadsStackCustomIconName.length > 0
                        || DockSettings.downloadsStackCustomIconPath.length > 0
                    onClicked: {
                        DockSettings.downloadsStackCustomIconName = ""
                        DockSettings.downloadsStackCustomIconPath = ""
                    }
                }
            }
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
