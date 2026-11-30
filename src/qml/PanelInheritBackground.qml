// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

import QtQuick
import org.kde.ksvg as KSvg
import com.thicking.kdockw 1.0

// Plasma panel artwork for the Panel Inherit background style.
//
// KSvg's global ImageSet defaults to an application-specific svgtheme
// directory, so point it at the Plasma desktop themes and select the theme the
// user configured in plasmarc. DockTheme watches plasmarc, so changing the
// Plasma theme live repaints the dock and the settings miniature.
KSvg.FrameSvgItem {
    id: root

    imagePath: "widgets/panel-background"

    function applyPlasmaTheme() {
        KSvg.ImageSet.basePath = "plasma/desktoptheme/"
        if (typeof DockTheme !== "undefined") {
            KSvg.ImageSet.imageSetName = DockTheme.themeName
        }
    }

    Component.onCompleted: applyPlasmaTheme()

    Connections {
        target: typeof DockTheme !== "undefined" ? DockTheme : null
        function onThemeNameChanged() {
            root.applyPlasmaTheme()
        }
    }
}
