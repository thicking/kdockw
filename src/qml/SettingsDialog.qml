// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.delegates as Delegates
import org.kde.kirigamiaddons.formcard as FormCard
import com.thicking.kdockw 1.0

// Settings window: a searchable sidebar of pages next to the selected page.
// Kirigami.AbstractApplicationWindow has no pageStack (Kirigami's
// ApplicationWindow PageRow intercepts input) but provides
// showPassiveNotification(), which FormCard's AboutPage calls. AT-SPI2
// accessibility works correctly — sidebar and content share one coordinate
// space.
//
// SettingsWindow (C++) creates one window per open, passing `defaultModule`
// as an initial property, calls openModule() to switch pages while open and
// destroys the window once it is closed.
Kirigami.AbstractApplicationWindow {
    id: root

    title: i18n("Settings")
    width: Kirigami.Units.gridUnit * 56
    height: Kirigami.Units.gridUnit * 40
    minimumWidth: Kirigami.Units.gridUnit * 36
    minimumHeight: Kirigami.Units.gridUnit * 24

    color: Kirigami.Theme.backgroundColor
    Kirigami.Theme.colorSet: Kirigami.Theme.Window
    Kirigami.Theme.inherit: false

    // Module selected when the window is created (initial property).
    property string defaultModule: ""
    // Module whose page is shown.
    property string currentModule: ""

    // Sidebar entries in display order. `keywords` are the setting names of
    // the page so the search field also finds pages by their settings.
    readonly property var modules: [
        {
            moduleId: "general",
            text: i18n("General"),
            iconName: "preferences-system",
            group: "",
            keywords: [i18n("Language"), i18n("System default"), i18n("Russian"), i18n("English")]
        },
        {
            moduleId: "icons",
            text: i18n("Icons"),
            iconName: "preferences-desktop-icons",
            group: "",
            keywords: [i18n("Icon size"), i18n("Icon spacing"), i18n("Content layout"), i18n("Icon alignment"),
                i18n("Left padding (px)"), i18n("Right padding (px)"), i18n("Top padding (px)"), i18n("Bottom padding (px)"),
                i18n("Zoom factor"), i18n("Zoom style"), i18n("Zoom animation"),
                i18n("Icon size normalization"), i18n("Icon scale"), i18n("Icon opacity")]
        },
        {
            moduleId: "layout",
            text: i18n("Layout & Position"),
            iconName: "preferences-desktop-display",
            group: "",
            keywords: [i18n("Screen edge"), i18n("Floating"), i18n("Floating margin"), i18n("Gap to maximized windows"),
                i18n("Window gap"), i18n("Margin"), i18n("Gap"),
                i18n("Corner radius")]
        },
        {
            moduleId: "panelstyle",
            text: i18n("Panel Style"),
            iconName: "preferences-desktop-color",
            group: "",
            keywords: [i18n("Style"), i18n("Opacity"), i18n("Use system color"), i18n("Use accent color"), i18n("Tint color")]
        },
        {
            moduleId: "shadow",
            text: i18n("Shadow"),
            iconName: "preferences-desktop-effects",
            group: "",
            keywords: [i18n("Enable shadow"), i18n("Light X"), i18n("Light Y"), i18n("Light height"), i18n("Light radius"),
                i18n("Panel elevation"), i18n("Shadow intensity"), i18n("Shadow color")]
        },
        {
            moduleId: "graphics",
            text: i18n("Graphics & Performance"),
            iconName: "show-gpu-effects",
            group: "",
            keywords: [i18n("GPU"), i18n("Graphics processor"), i18n("Integrated GPU"),
                i18n("Discrete GPU"), i18n("Renderer"), i18n("Automatic"), i18n("System Default"),
                i18n("Power consumption"), i18n("Restart")]
        },
        {
            moduleId: "animations",
            text: i18n("Animations & Badges"),
            iconName: "preferences-desktop-notification",
            group: "",
            keywords: [i18n("Launch bounce"), i18n("Launch bounce height (% of icon size)"), i18n("Launch bounce speed (%)"),
                i18n("Click bounce"), i18n("Show a bounce when activating an open app"),
                i18n("Animate application launches"), i18n("Attention animation"),
                i18n("Animate apps that demand attention"), i18n("Attention animation intensity (%)"), i18n("Badge display"), i18n("Badge text weight"),
                i18n("Badge text size"), i18n("Running indicators"),
                i18n("Indicator style"), i18n("Indicator position"), i18n("Indicator size (logical px)"),
                i18n("Indicator color"), i18n("Screen edge"), i18n("Dock interior"), i18n("Automatic (theme)"), i18n("Custom")]
        },
        {
            moduleId: "behavior",
            text: i18n("Behavior"),
            iconName: "preferences-system",
            group: "",
            keywords: [i18n("Visibility mode"), i18n("Reserve screen space"), i18n("Plasma panel compatibility"), i18n("Experimental"), i18n("Only dodge active window"),
                i18n("Show delay (ms)"), i18n("Hide delay (ms)"), i18n("Separate pinned and running apps"),
                i18n("Single window click action"), i18n("Grouped window click action")]
        },
        {
            moduleId: "monitors",
            text: i18n("Monitors & Desktops"),
            iconName: "video-display",
            group: "",
            keywords: [i18n("Monitor mode"), i18n("Selected monitors"), i18n("Follow trigger"), i18n("Screen transition"),
                i18n("Virtual desktops"), i18n("Display mode"), i18n("Other desktop opacity")]
        },
        {
            moduleId: "preview",
            text: i18n("Window Preview"),
            iconName: "view-preview",
            group: "",
            keywords: [i18n("Show window previews on hover"), i18n("Thumbnail width (px)"), i18n("Hover delay (ms)"),
                i18n("Hide delay (ms)")]
        },
        {
            moduleId: "applicationlauncher",
            text: i18n("Application Launcher"),
            iconName: "start-here-kde",
            group: "",
            keywords: [i18n("macOS Launchpad"), i18n("Windows Start"), i18n("KDE Hierarchical"),
                i18n("Pinned applications"), i18n("Launcher style")]
        },
        {
            moduleId: "mediaplayer",
            text: i18n("Media Player"),
            iconName: "audio-x-generic",
            group: "",
            keywords: [i18n("MPRIS"), i18n("Playback controls"), i18n("Album artwork"),
                i18n("Automatic visibility"), i18n("Hover popup"), i18n("Media session source")]
        },
        {
            moduleId: "downloads",
            text: i18n("Downloads Stack"),
            iconName: "folder-download",
            group: "",
            keywords: [i18n("Downloads"), i18n("Fan"), i18n("Grid"), i18n("Automatic"),
                i18n("Stack"), i18n("Download progress"), i18n("Sort order"),
                i18n("Completion animation"), i18n("XDG")]
        },
        {
            moduleId: "about",
            text: i18n("About KDockW"),
            iconName: "help-about",
            group: i18nc("@title:group", "About"),
            keywords: [i18n("Version"), i18n("Authors"), i18n("License")]
        },
        {
            moduleId: "aboutkde",
            text: i18n("About KDE"),
            iconName: "kde",
            group: i18nc("@title:group", "About"),
            keywords: [i18n("KDE")]
        }
    ]

    readonly property var pageUrls: ({
        "general": "settings/GeneralPage.qml",
        "icons": "settings/IconsPage.qml",
        "layout": "settings/LayoutPage.qml",
        "panelstyle": "settings/PanelStylePage.qml",
        "shadow": "settings/ShadowPage.qml",
        "graphics": "settings/GraphicsPage.qml",
        "animations": "settings/AnimationsPage.qml",
        "behavior": "settings/BehaviorPage.qml",
        "monitors": "settings/MonitorsPage.qml",
        "preview": "settings/PreviewPage.qml",
        "applicationlauncher": "settings/ApplicationLauncherPage.qml",
        "mediaplayer": "settings/MediaPlayerPage.qml",
        "downloads": "settings/DownloadsPage.qml"
    })

    // Page components created on first use, keyed by module id.
    property var pageComponents: ({})

    // Entries matching the search text. The current page always stays listed
    // so the selection never disappears from the sidebar.
    readonly property var visibleModules: {
        const query = searchField.text.trim().toLowerCase();
        if (query.length === 0) {
            return modules;
        }
        return modules.filter(entry => entry.moduleId === currentModule
                              || entry.text.toLowerCase().includes(query)
                              || entry.keywords.some(keyword => keyword.toLowerCase().includes(query)));
    }

    // Unknown ids (e.g. the former "appearance" module) open the first page.
    function resolveModule(moduleId) {
        return modules.some(entry => entry.moduleId === moduleId) ? moduleId : "icons";
    }

    // Called by SettingsWindow to select a page, also while already open.
    function openModule(moduleId) {
        currentModule = resolveModule(moduleId);
    }

    function componentFor(moduleId) {
        if (moduleId === "about") {
            return aboutPageComponent;
        }
        if (moduleId === "aboutkde") {
            return aboutKdeComponent;
        }
        if (!pageComponents[moduleId]) {
            pageComponents[moduleId] = Qt.createComponent(Qt.resolvedUrl(pageUrls[moduleId]));
        }
        return pageComponents[moduleId];
    }

    function moduleIndex(moduleId) {
        return visibleModules.findIndex(entry => entry.moduleId === moduleId);
    }

    Component.onCompleted: openModule(defaultModule)

    // Same as kirigami-addons' ConfigWindow: Escape closes the window. Key
    // events not taken by the focused control propagate up to contentItem,
    // which also works while the window lacks shortcut focus.
    contentItem.Keys.onEscapePressed: root.close()

    Component {
        id: aboutPageComponent
        FormCard.AboutPage {
            id: aboutPage
            objectName: "aboutPage"
            aboutData: SettingsWindow.aboutData

            function updateChannelLabel(channel) {
                return channel === 1 ? i18n("Beta") : i18n("Stable")
            }

            FormCard.FormHeader {
                objectName: "updateChecksSectionHeader"
                title: i18n("Update Checks")
            }

            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    objectName: "automaticUpdateChecksSwitch"
                    text: i18n("Automatically check for updates")
                    description: i18n("Check for KDockW releases about every 3 hours while the dock is running.")
                    checked: UpdateChecker.automaticChecksEnabled
                    onToggled: UpdateChecker.automaticChecksEnabled = checked
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormComboBoxDelegate {
                    id: updateChannelSelector
                    objectName: "updateChannelSelector"
                    text: i18n("Update channel")
                    description: UpdateChecker.updateChannel === 1
                        ? i18n("Receive notifications for beta versions, release candidates and stable releases. Pre-release versions may contain bugs.")
                        : i18n("Receive notifications only for stable releases.")
                    displayMode: FormCard.FormComboBoxDelegate.ComboBox
                    comboBoxDelegate: Delegates.RoundedItemDelegate {
                        required property int index
                        text: aboutPage.updateChannelLabel(index)
                        highlighted: updateChannelSelector.highlightedIndex === index
                    }
                    model: [0, 1]
                    currentIndex: UpdateChecker.updateChannel
                    displayText: aboutPage.updateChannelLabel(UpdateChecker.updateChannel)
                    onActivated: index => {
                        if (index === 0 || index === 1)
                            UpdateChecker.updateChannel = index
                    }
                }

                FormCard.FormTextDelegate {
                    objectName: "updateChannelWarning"
                    visible: UpdateChecker.updateChannel === 1
                    text: i18n("Pre-release versions may contain bugs.")
                    textItem.color: Kirigami.Theme.neutralTextColor
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormSwitchDelegate {
                    objectName: "updateNotificationsSwitch"
                    text: i18n("Notify about new versions")
                    description: i18n("Show a KDE notification when a newer release is available in the selected channel.")
                    checked: UpdateChecker.notificationsEnabled
                    onToggled: UpdateChecker.notificationsEnabled = checked
                }

                FormCard.FormDelegateSeparator {
                    visible: UpdateChecker.diagnosticMode
                }

                FormCard.AbstractFormDelegate {
                    objectName: "diagnosticUpdateControlsDelegate"
                    visible: UpdateChecker.diagnosticMode
                    contentItem: Loader {
                        active: UpdateChecker.diagnosticMode
                        width: parent ? parent.width : 0
                        source: active ? "qrc:/qml/settings/DiagnosticUpdateNotificationControls.qml" : ""
                    }
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormTextDelegate {
                    objectName: "updateCheckerStatus"
                    text: UpdateChecker.statusMessage
                    description: i18n("Installed version: %1", UpdateChecker.installedVersion)
                }

                FormCard.FormTextDelegate {
                    objectName: "updateCheckerStatusDetail"
                    visible: UpdateChecker.statusDetail.length > 0
                    text: UpdateChecker.statusDetail
                    textItem.wrapMode: Text.Wrap
                    textItem.elide: Text.ElideNone
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormTextDelegate {
                    objectName: "lastSuccessfulUpdateCheck"
                    text: i18n("Last check")
                    description: UpdateChecker.lastSuccessfulCheck
                }

                FormCard.FormDelegateSeparator {
                    visible: UpdateChecker.updateAvailable
                }

                FormCard.FormTextDelegate {
                    objectName: "availableRelease"
                    visible: UpdateChecker.updateAvailable
                    text: i18n("Version %1 is available", UpdateChecker.latestReleaseDisplayVersion)
                    description: UpdateChecker.latestReleasePrerelease
                        ? i18n("Pre-release from the Beta channel.")
                        : i18n("Stable release.")
                }

                FormCard.FormDelegateSeparator {}

                FormCard.AbstractFormDelegate {
                    objectName: "checkForUpdatesDelegate"
                    contentItem: QQC2.Button {
                        text: UpdateChecker.checking ? i18n("Checking…") : i18n("Check for updates")
                        enabled: !UpdateChecker.checking
                        onClicked: UpdateChecker.checkManually()
                        Accessible.name: i18n("Check for updates")
                    }
                }

                FormCard.AbstractFormDelegate {
                    objectName: "openReleasePageDelegate"
                    visible: UpdateChecker.updateAvailable
                    contentItem: QQC2.Button {
                        text: i18n("Open release page")
                        onClicked: UpdateChecker.openReleasePage()
                    }
                }
            }
        }
    }
    Component {
        id: aboutKdeComponent
        FormCard.AboutKDE {}
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // Sidebar: search pill on top, entries with color icons, the
        // selected entry filled with the accent color.
        Rectangle {
            Layout.preferredWidth: Kirigami.Units.gridUnit * 14
            Layout.fillHeight: true
            color: Kirigami.Theme.backgroundColor

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                Kirigami.SearchField {
                    id: searchField
                    objectName: "settingsSearchField"
                    Layout.fillWidth: true
                    Layout.topMargin: Kirigami.Units.largeSpacing
                    Layout.leftMargin: Kirigami.Units.largeSpacing
                    Layout.rightMargin: Kirigami.Units.largeSpacing
                    Layout.bottomMargin: Kirigami.Units.smallSpacing
                    Accessible.name: i18n("Search settings")
                    placeholderText: i18n("Search…")
                    // Filtering follows `text` live; only Return opens a
                    // match (the default auto-accept would switch pages
                    // while the user is still typing).
                    autoAccept: false

                    background: Rectangle {
                        radius: height / 2
                        color: Qt.alpha(Kirigami.Theme.textColor, searchField.hovered ? 0.1 : 0.07)
                        border.width: searchField.activeFocus ? 2 : 0
                        border.color: Kirigami.Theme.focusColor
                    }

                    KeyNavigation.down: sidebarList
                    KeyNavigation.tab: sidebarList
                    // Return opens the first match other than the current page.
                    onAccepted: {
                        const match = root.visibleModules.find(entry => entry.moduleId !== root.currentModule)
                        if (match && text.trim().length > 0) {
                            root.openModule(match.moduleId)
                        }
                    }
                }

                QQC2.ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    // The list follows the ScrollView's available width; the
                    // delegate already stops short of the side margins, so
                    // no horizontal scrollbar appears.
                    QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

                    ListView {
                        id: sidebarList

                        clip: true
                        model: root.visibleModules
                        currentIndex: root.moduleIndex(root.currentModule)
                        activeFocusOnTab: true
                        keyNavigationEnabled: false
                        leftMargin: Kirigami.Units.smallSpacing
                        rightMargin: Kirigami.Units.smallSpacing
                        bottomMargin: Kirigami.Units.smallSpacing
                        Accessible.role: Accessible.List
                        Accessible.name: i18n("Settings pages")

                        function step(delta) {
                            const count = root.visibleModules.length
                            if (count === 0) {
                                return
                            }
                            const index = Math.max(0, Math.min(count - 1, currentIndex + delta))
                            root.openModule(root.visibleModules[index].moduleId)
                            positionViewAtIndex(index, ListView.Contain)
                        }

                        Keys.onUpPressed: event => {
                            if (currentIndex <= 0) {
                                searchField.forceActiveFocus()
                            } else {
                                step(-1)
                            }
                        }
                        Keys.onDownPressed: step(1)
                        Keys.onReturnPressed: contentLoader.forceActiveFocus()
                        Keys.onEnterPressed: contentLoader.forceActiveFocus()

                        delegate: ColumnLayout {
                            id: entryItem

                            required property var modelData
                            required property int index

                            readonly property bool startsGroup: modelData.group.length > 0
                                && (index === 0 || root.visibleModules[index - 1].group !== modelData.group)

                            width: ListView.view.width - ListView.view.leftMargin - ListView.view.rightMargin
                            spacing: 0

                            // Group title (e.g. "About"), not a page.
                            QQC2.Label {
                                Layout.fillWidth: true
                                Layout.topMargin: Kirigami.Units.largeSpacing * 2
                                Layout.bottomMargin: Kirigami.Units.smallSpacing
                                Layout.leftMargin: Kirigami.Units.largeSpacing
                                visible: entryItem.startsGroup
                                text: entryItem.modelData.group
                                elide: Text.ElideRight
                                font.pointSize: Kirigami.Theme.smallFont.pointSize
                                font.weight: Font.DemiBold
                                color: Kirigami.ColorUtils.linearInterpolation(
                                    Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.7)
                                Accessible.role: Accessible.Heading
                            }

                            Delegates.RoundedItemDelegate {
                                id: entryDelegate
                                Layout.fillWidth: true

                                // The selected entry uses the Selection colors:
                                // accent background, matching text color.
                                Kirigami.Theme.colorSet: checked ? Kirigami.Theme.Selection : Kirigami.Theme.Window
                                Kirigami.Theme.inherit: false

                                verticalPadding: Math.round(Kirigami.Units.smallSpacing / 2)
                                implicitHeight: Math.max(Math.round(Kirigami.Units.gridUnit * 1.5),
                                                         Kirigami.Units.iconSizes.smallMedium + 2 * verticalPadding)
                                    + topInset + bottomInset
                                icon.width: Kirigami.Units.iconSizes.smallMedium
                                icon.height: Kirigami.Units.iconSizes.smallMedium

                                text: entryItem.modelData.text
                                icon.name: entryItem.modelData.iconName
                                checkable: true
                                checked: entryItem.modelData.moduleId === root.currentModule
                                highlighted: checked
                                focusPolicy: Qt.NoFocus

                                Accessible.name: text
                                Accessible.description: i18n("Settings page: %1", text)

                                // Clicking the selected entry must keep it checked.
                                onToggled: checked = Qt.binding(() => entryItem.modelData.moduleId === root.currentModule)
                                onClicked: root.openModule(entryItem.modelData.moduleId)

                                // Keyboard focus on the list marks the selected entry.
                                Rectangle {
                                    anchors.fill: parent
                                    anchors.leftMargin: entryDelegate.leftInset + 2
                                    anchors.rightMargin: entryDelegate.rightInset + 2
                                    anchors.topMargin: entryDelegate.topInset + 2
                                    anchors.bottomMargin: entryDelegate.bottomInset + 2
                                    visible: entryDelegate.checked && sidebarList.activeFocus
                                    radius: Kirigami.Units.cornerRadius
                                    color: Qt.alpha(Kirigami.Theme.backgroundColor, 0)
                                    border.width: 1
                                    border.color: Qt.alpha(Kirigami.Theme.textColor, 0.8)
                                }
                            }
                        }
                    }
                }
            }
        }

        Kirigami.Separator {
            Layout.fillHeight: true
        }

        // Content area
        Loader {
            id: contentLoader
            objectName: "settingsPageLoader"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            sourceComponent: root.currentModule.length > 0 ? root.componentFor(root.currentModule) : null
        }
    }
}
