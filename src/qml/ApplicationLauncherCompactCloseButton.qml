// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

/**
 * Compact circular close control for the Application Launcher. It mirrors the
 * approved window-preview close control while remaining a normal focusable
 * ToolButton.
 */
QQC2.ToolButton {
    id: control

    property var launcherPopup

    width: 28
    height: 28
    padding: 0
    hoverEnabled: true
    text: ""
    icon.name: ""
    Accessible.name: i18n("Close")
    Accessible.description: i18n("Close the Application Launcher")

    QQC2.ToolTip {
        text: i18n("Close")
        visible: control.hovered
        delay: 500
    }

    contentItem: Text {
        objectName: "applicationLauncherCompactCloseCross"
        text: "×"
        color: "#351010"
        font.pixelSize: 17
        font.weight: Font.DemiBold
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        renderType: Text.QtRendering
        visible: control.hovered || control.down
    }

    background: Rectangle {
        radius: width / 2
        color: control.down ? "#E6534D" : "#FF5F57"
        border.width: control.activeFocus ? 2 : 0
        border.color: Kirigami.Theme.focusColor
    }

    onClicked: launcherPopup.close()
}
