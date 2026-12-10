// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

import QtQuick
import QtQuick.Window
import org.kde.kirigami as Kirigami

Item {
    id: separator

    property bool verticalDock: false
    property real lineLength: Math.min(48, Kirigami.Units.gridUnit * 2)
    property real lineThickness: 1
    property real primaryPosition: 0
    property real crossAxisPosition: 0
    property color color: Kirigami.Theme.textColor

    // Both separators must land on the same physical-pixel grid: a 1 px line
    // centred on a half pixel is drawn as two dimmer pixels and reads as a
    // different length/weight from a crisp one.
    readonly property real devicePixelRatio: Math.max(1, Screen.devicePixelRatio)
    readonly property real snappedLength: Math.max(1, Math.round(lineLength * devicePixelRatio)) / devicePixelRatio
    // The separator is rasterized in window coordinates. A parent that sits on
    // a half pixel (centred row with an odd content width) makes a 1 px line
    // render as two dimmer pixels; snapping only the local coordinate cannot
    // fix that. Read the ancestors so the binding re-evaluates when the row or
    // panel settles, then snap the final scene coordinate back into the parent.
    readonly property real sceneOriginX: {
        if (!parent) return 0
        const grand = parent.parent
        const great = grand ? grand.parent : null
        const transform = (parent.primaryTranslate !== undefined ? parent.primaryTranslate : 0)
            + (parent.currentScale !== undefined ? parent.currentScale : 0)
        const dependency = parent.x + parent.y + (grand ? grand.x + grand.y : 0)
            + (great ? great.x + great.y : 0) + transform
        return dependency * 0 + parent.mapToItem(null, 0, 0).x
    }
    readonly property real sceneOriginY: {
        if (!parent) return 0
        const grand = parent.parent
        const great = grand ? grand.parent : null
        const transform = (parent.primaryTranslate !== undefined ? parent.primaryTranslate : 0)
            + (parent.currentScale !== undefined ? parent.currentScale : 0)
        const dependency = parent.x + parent.y + (grand ? grand.x + grand.y : 0)
            + (great ? great.x + great.y : 0) + transform
        return dependency * 0 + parent.mapToItem(null, 0, 0).y
    }
    function snapToPixel(value, origin) {
        return Math.round((origin + value) * devicePixelRatio) / devicePixelRatio - origin
    }

    width: verticalDock ? snappedLength : lineThickness
    height: verticalDock ? lineThickness : snappedLength
    x: snapToPixel((verticalDock ? crossAxisPosition : primaryPosition) - width / 2, sceneOriginX)
    y: snapToPixel((verticalDock ? primaryPosition : crossAxisPosition) - height / 2, sceneOriginY)

    Rectangle {
        anchors.fill: parent
        color: separator.color
        opacity: separator.opacity
        radius: Math.min(width, height) / 2
    }
}
