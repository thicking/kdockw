// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors
//
// Pure geometry helpers for the Downloads Stack popup. Keeping the screen
// bounds, dock-edge, and Fan arc calculations here makes every edge testable
// without a compositor.
//
// Dock edges follow DockView.edge: 0=top, 1=bottom, 2=left, 3=right.
// All rectangles use logical screen coordinates.

.pragma library

function clamp(value, low, high) {
    return Math.max(low, Math.min(high, value))
}

function rectRight(rect) {
    return rect.x + rect.width
}

function rectBottom(rect) {
    return rect.y + rect.height
}

function anchorCenter(anchorRect) {
    return {
        x: anchorRect.x + anchorRect.width / 2,
        y: anchorRect.y + anchorRect.height / 2
    }
}

function isVerticalDock(edge) {
    return edge === 2 || edge === 3
}

function inlinePopupSize(contentWidth, contentHeight, padding, maxWidth, maxHeight) {
    padding = padding || 0
    return {
        width: clamp(contentWidth + padding * 2, 1, maxWidth),
        height: clamp(contentHeight + padding * 2, 1, maxHeight)
    }
}

/**
 * Positions a Grid popup next to the dock item and keeps it on screen.
 *
 * options: {
 *   anchorRect, screenRect, dockEdge,
 *   contentWidth, contentHeight, padding, clearance, shadowMargin, inset,
 *   minWidth, minHeight
 * }
 */
function gridGeometry(anchorRect, screenRect, options) {
    options = options || {}
    const inset = options.inset !== undefined ? options.inset : 12
    const clearance = options.clearance !== undefined ? options.clearance : 12
    const shadow = options.shadowMargin !== undefined ? options.shadowMargin : 8
    const padding = options.padding !== undefined ? options.padding : 0
    const minWidth = options.minWidth !== undefined ? options.minWidth : 240
    const minHeight = options.minHeight !== undefined ? options.minHeight : 220
    const edge = options.dockEdge || 0
    const vertical = isVerticalDock(edge)
    const center = anchorCenter(anchorRect)
    const screenRight = rectRight(screenRect)
    const screenBottom = rectBottom(screenRect)
    const maxWidth = Math.max(1, screenRect.width - inset * 2)
    const maxHeight = Math.max(1, screenRect.height - inset * 2)
    const desired = inlinePopupSize(options.contentWidth, options.contentHeight, padding, maxWidth, maxHeight)

    let width = desired.width
    let height = desired.height
    let x = 0
    let y = 0

    if (vertical) {
        const rightSpace = Math.max(0, screenRight - rectRight(anchorRect) - clearance + shadow - inset)
        const leftSpace = Math.max(0, anchorRect.x - clearance + shadow - screenRect.x - inset)
        const preferRight = edge === 2
        const preferred = preferRight ? rightSpace : leftSpace
        const alternate = preferRight ? leftSpace : rightSpace
        const usePreferred = preferred >= Math.min(minWidth, maxWidth) || preferred >= alternate
        const useRight = preferRight ? usePreferred : !usePreferred
        width = clamp(width, 1, Math.min(useRight ? rightSpace : leftSpace, maxWidth))
        height = clamp(height, 1, maxHeight)
        const globalX = useRight ? rectRight(anchorRect) + clearance - shadow
            : anchorRect.x - clearance + shadow - width
        const globalY = clamp(center.y - height / 2,
            screenRect.y + inset,
            Math.max(screenRect.y + inset, screenBottom - height - inset))
        x = globalX
        y = globalY
    } else {
        const belowSpace = Math.max(0, screenBottom - rectBottom(anchorRect) - clearance + shadow - inset)
        const aboveSpace = Math.max(0, anchorRect.y - clearance + shadow - screenRect.y - inset)
        const preferBelow = edge === 0
        const preferred = preferBelow ? belowSpace : aboveSpace
        const alternate = preferBelow ? aboveSpace : belowSpace
        const usePreferred = preferred >= Math.min(minHeight, maxHeight) || preferred >= alternate
        const useBelow = preferBelow ? usePreferred : !usePreferred
        width = clamp(width, 1, maxWidth)
        height = clamp(height, 1, Math.min(useBelow ? belowSpace : aboveSpace, maxHeight))
        const globalX = clamp(center.x - width / 2,
            screenRect.x + inset,
            Math.max(screenRect.x + inset, screenRight - width - inset))
        const globalY = useBelow ? rectBottom(anchorRect) + clearance - shadow
            : anchorRect.y - clearance + shadow - height
        x = globalX
        y = globalY
    }

    return {
        x: x,
        y: y,
        width: Math.max(1, width),
        height: Math.max(1, height)
    }
}

function fanAngles(edge, center, screenRect, inset, itemWidth, itemHeight) {
    const screenRight = rectRight(screenRect)
    const screenBottom = rectBottom(screenRect)
    const verticalMargin = itemHeight + inset
    const horizontalMargin = itemWidth + inset

    // A vertical dock item near the top cannot use the upward half of the
    // arc, and one near the bottom cannot use the downward half. The same
    // applies horizontally at the ends of a top/bottom dock. Use a readable
    // half-arc instead of falling back to Grid merely because the fixed arc
    // would leave the screen.
    switch (edge) {
    case 0: // top dock: fan below
        if (center.x - screenRect.x < horizontalMargin)
            return { start: 0, end: 90 }
        if (screenRight - center.x < horizontalMargin)
            return { start: 90, end: 180 }
        return { start: 20, end: 160 }
    case 1: // bottom dock: fan above
        if (center.x - screenRect.x < horizontalMargin)
            return { start: 270, end: 360 }
        if (screenRight - center.x < horizontalMargin)
            return { start: 180, end: 270 }
        return { start: 200, end: 340 }
    case 2: // left dock: fan to the right
        if (center.y - screenRect.y < verticalMargin)
            return { start: 0, end: 90 }
        if (screenBottom - center.y < verticalMargin)
            return { start: -90, end: 0 }
        return { start: -70, end: 70 }
    case 3: // right dock: fan to the left
        if (center.y - screenRect.y < verticalMargin)
            return { start: 90, end: 180 }
        if (screenBottom - center.y < verticalMargin)
            return { start: 180, end: 270 }
        return { start: 110, end: 250 }
    }
    return { start: 20, end: 160 }
}

function degreesToRadians(value) {
    return value * Math.PI / 180.0
}

function radiusLimitForAngle(center, angleRadians, screenRect, inset, itemWidth, itemHeight) {
    const dx = Math.cos(angleRadians)
    const dy = Math.sin(angleRadians)
    const halfW = itemWidth / 2
    const halfH = itemHeight / 2
    const left = screenRect.x + inset + halfW
    const right = rectRight(screenRect) - inset - halfW
    const top = screenRect.y + inset + halfH
    const bottom = rectBottom(screenRect) - inset - halfH
    let limit = Infinity
    if (Math.abs(dx) > 0.0001) {
        const value = dx > 0 ? (right - center.x) / dx : (left - center.x) / dx
        limit = Math.min(limit, value)
    }
    if (Math.abs(dy) > 0.0001) {
        const value = dy > 0 ? (bottom - center.y) / dy : (top - center.y) / dy
        limit = Math.min(limit, value)
    }
    return Math.max(0, limit)
}

/**
 * Builds a macOS-style Fan. Returns the popup window rectangle, relative
 * positions for every visible card, and how many files fit.
 *
 * options: {
 *   anchorRect, screenRect, dockEdge, count,
 *   itemWidth, itemHeight, gap, inset, iconSize, maxItems, minRadius
 * }
 */
function fanLayout(anchorRect, screenRect, options) {
    options = options || {}
    const edge = options.dockEdge !== undefined ? options.dockEdge : 1
    const count = Math.max(0, options.count || 0)
    const itemWidth = options.itemWidth || 104
    const itemHeight = options.itemHeight || 122
    const gap = options.gap !== undefined ? options.gap : 8
    const inset = options.inset !== undefined ? options.inset : 10
    const iconSize = options.iconSize || 48
    const maxItems = options.maxItems !== undefined ? options.maxItems : 12
    const maxRadius = options.maxRadius !== undefined ? options.maxRadius : 620
    const minRadius = options.minRadius !== undefined
        ? options.minRadius : Math.max(92, iconSize * 1.35 + itemHeight * 0.55)
    const center = anchorCenter(anchorRect)
    const angles = fanAngles(edge, center, screenRect, inset, itemWidth, itemHeight)
    const maxVisible = Math.min(count, maxItems)

    if (count <= 0) {
        return {
            valid: false, visibleCount: 0, hiddenCount: 0, radius: 0,
            positions: [], windowRect: { x: 0, y: 0, width: 1, height: 1 },
            anchor: { x: 0, y: 0 }, requiredRadius: 0, availableRadius: 0
        }
    }

    let best = null
    for (let visible = maxVisible; visible >= 1; --visible) {
        const hidden = count - visible
        const slots = visible + (hidden > 0 ? 1 : 0)
        const stepDegrees = slots > 1 ? (angles.end - angles.start) / (slots - 1) : 0
        const step = degreesToRadians(stepDegrees)
        const slotExtent = Math.max(itemWidth, itemHeight) + gap
        const requiredRadius = slots > 1
            ? slotExtent / (2 * Math.max(0.0001, Math.sin(step / 2)))
            : minRadius

        let availableRadius = Infinity
        const slotAngles = []
        for (let i = 0; i < slots; ++i) {
            const angle = degreesToRadians(slots > 1 ? angles.start + stepDegrees * i
                                                      : (angles.start + angles.end) / 2)
            slotAngles.push(angle)
            availableRadius = Math.min(availableRadius,
                radiusLimitForAngle(center, angle, screenRect, inset, itemWidth, itemHeight))
        }

        const radius = Math.min(Math.max(requiredRadius, minRadius), availableRadius, maxRadius)
        const effectiveRequired = Math.max(requiredRadius, minRadius)
        // Fan cards include a two-line name pill. Do not accept overlap just
        // because a card is still technically on screen: neighbouring cards
        // would cover each other's names. Reduce the visible count instead.
        // Keep the arc compact near corners instead of stretching one short
        // half-arc across the whole display.
        const fits = availableRadius + 0.5 >= effectiveRequired
            && maxRadius + 0.5 >= effectiveRequired
            && availableRadius >= minRadius * 0.55
        const slotRects = []
        for (let i = 0; i < slots; ++i) {
            const x = center.x + Math.cos(slotAngles[i]) * radius
            const y = center.y + Math.sin(slotAngles[i]) * radius
            slotRects.push({
                x: x - itemWidth / 2,
                y: y - itemHeight / 2,
                width: itemWidth,
                height: itemHeight
            })
        }

        let minX = Infinity, minY = Infinity, maxX = -Infinity, maxY = -Infinity
        for (const rect of slotRects) {
            minX = Math.min(minX, rect.x)
            minY = Math.min(minY, rect.y)
            maxX = Math.max(maxX, rectRight(rect))
            maxY = Math.max(maxY, rectBottom(rect))
        }
        const margin = Math.max(4, inset)
        const bbox = {
            x: minX - margin,
            y: minY - margin,
            width: maxX - minX + margin * 2,
            height: maxY - minY + margin * 2
        }
        const screenRight = rectRight(screenRect)
        const screenBottom = rectBottom(screenRect)
        let windowX = clamp(bbox.x, screenRect.x + 2,
            Math.max(screenRect.x + 2, screenRight - bbox.width - 2))
        let windowY = clamp(bbox.y, screenRect.y + 2,
            Math.max(screenRect.y + 2, screenBottom - bbox.height - 2))
        let windowWidth = Math.min(bbox.width, screenRect.width - 4)
        let windowHeight = Math.min(bbox.height, screenRect.height - 4)

        const positions = slotRects.map(rect => ({
            x: rect.x - windowX,
            y: rect.y - windowY
        }))
        const layout = {
            valid: fits,
            visibleCount: visible,
            hiddenCount: hidden,
            radius: radius,
            requiredRadius: requiredRadius,
            availableRadius: availableRadius,
            positions: positions,
            windowRect: {
                x: windowX,
                y: windowY,
                width: Math.max(1, windowWidth),
                height: Math.max(1, windowHeight)
            },
            anchor: {
                x: center.x - windowX,
                y: center.y - windowY
            }
        }
        if (!best) {
            best = layout
        }
        if (layout.valid) {
            best = layout
            break
        }
    }
    return best
}

/**
 * Curved is a compact curved column of horizontal rows. It is deliberately
 * different from the radial Fan: the rows advance along one primary axis and
 * bow gently toward the screen centre.
 *
 * options: {
 *   anchorRect, screenRect, dockEdge, count,
 *   itemWidth, itemHeight, gap, inset, maxItems, maxCurve
 * }
 */
function curvedLayout(anchorRect, screenRect, options) {
    options = options || {}
    const edge = options.dockEdge !== undefined ? options.dockEdge : 1
    const count = Math.max(0, options.count || 0)
    const style = options.style === "classic" ? "classic" : "cards"
    const classic = style === "classic"
    const directionSetting = options.direction !== undefined ? options.direction : 0
    const itemWidth = options.itemWidth || 224
    const itemHeight = options.itemHeight || 52
    const iconSize = options.iconSize || 52
    const labelSide = options.labelSide === "right" ? "right" : "left"
    const gap = options.gap !== undefined ? options.gap : 6
    const inset = options.inset !== undefined ? options.inset : 10
    const maxItems = options.maxItems !== undefined ? options.maxItems : 9
    const maxCurve = options.maxCurve !== undefined ? options.maxCurve : 38
    const moreWidth = options.moreWidth || itemWidth
    const center = anchorCenter(anchorRect)
    const screenRight = rectRight(screenRect)
    const screenBottom = rectBottom(screenRect)
    const rowHeight = classic ? iconSize : itemHeight

    const invalid = function(hidden) {
        return {
            valid: false, visibleCount: 0, hiddenCount: hidden, style: style,
            direction: 0, curve: 0, positions: [],
            windowRect: { x: 0, y: 0, width: 1, height: 1 },
            anchor: { x: 0, y: 0 }
        }
    }
    if (count <= 0) {
        return invalid(0)
    }

    let available = 0
    let startTop = 0
    let extendsUp = false
    if (edge === 0) {
        startTop = rectBottom(anchorRect) + gap
        available = screenBottom - inset - startTop
    } else if (edge === 1) {
        startTop = anchorRect.y - gap - rowHeight
        available = anchorRect.y - gap - screenRect.y - inset
    } else {
        const upSpace = center.y + rowHeight / 2 - screenRect.y - inset
        const downSpace = screenBottom - inset - (center.y - rowHeight / 2)
        extendsUp = upSpace >= downSpace
        available = Math.max(upSpace, downSpace)
        startTop = center.y - rowHeight / 2
    }

    const maxSlots = Math.max(0, Math.min(maxItems,
        Math.floor((available + gap) / (rowHeight + gap))))
    if (maxSlots < 1) {
        return invalid(count)
    }

    let visible = 0
    let hidden = count
    let slots = 0
    for (let candidate = Math.min(count, maxSlots); candidate >= 1; --candidate) {
        const candidateHidden = count - candidate
        const candidateSlots = candidate + (candidateHidden > 0 ? 1 : 0)
        const totalHeight = candidateSlots * rowHeight + (candidateSlots - 1) * gap
        if (totalHeight <= available + 0.5) {
            visible = candidate
            hidden = candidateHidden
            slots = candidateSlots
            break
        }
    }
    if (visible < 1) {
        return invalid(count)
    }

    const rowWidth = function(index) {
        if (options.rowWidths && index < options.rowWidths.length) {
            return Math.max(1, options.rowWidths[index])
        }
        return itemWidth
    }

    const baseIconCenterX = edge === 2 ? rectRight(anchorRect) + gap + iconSize / 2
        : edge === 3 ? anchorRect.x - gap - iconSize / 2
        : center.x
    const cardsBaseX = edge === 2 ? rectRight(anchorRect) + gap
        : edge === 3 ? anchorRect.x - gap - itemWidth
        : center.x - itemWidth / 2

    const baseRowWidth = rowWidth(0)
    let baseLeft
    let baseRight
    if (classic) {
        if (labelSide === "left") {
            baseLeft = baseIconCenterX + iconSize / 2 - baseRowWidth
            baseRight = baseIconCenterX + iconSize / 2
        } else {
            baseLeft = baseIconCenterX - iconSize / 2
            baseRight = baseLeft + baseRowWidth
        }
    } else {
        baseLeft = cardsBaseX
        baseRight = cardsBaseX + baseRowWidth
    }

    let direction = 0
    if (directionSetting === 1) {
        direction = -1
    } else if (directionSetting === 3) {
        direction = 1
    } else if (directionSetting === 0) {
        const leftRoom = baseLeft - screenRect.x - inset
        const rightRoom = screenRight - inset - baseRight
        if (Math.max(leftRoom, rightRoom) > 0) {
            direction = rightRoom >= leftRoom ? 1 : -1
        }
    }

    const buildRects = function(curveAmount) {
        const rects = []
        for (let i = 0; i < slots; ++i) {
            const t = slots > 1 ? i / (slots - 1) : 0
            const curve = direction * curveAmount * Math.pow(t, 1.35)
            let y
            if (edge === 0) {
                y = startTop + i * (rowHeight + gap)
            } else if (edge === 1) {
                y = startTop - i * (rowHeight + gap)
            } else {
                y = extendsUp ? startTop - i * (rowHeight + gap)
                              : startTop + i * (rowHeight + gap)
            }
            const width = (hidden > 0 && i === slots - 1) ? moreWidth : rowWidth(i)
            let x
            if (classic) {
                x = labelSide === "left"
                    ? baseIconCenterX + iconSize / 2 - width + curve
                    : baseIconCenterX - iconSize / 2 + curve
            } else {
                x = cardsBaseX + curve
            }
            rects.push({ x: x, y: y, width: width, height: rowHeight, rotation: 0 })
        }
        return rects
    }

    let effectiveCurve = maxCurve
    let rects = buildRects(effectiveCurve)
    const bounds = function(items) {
        let minX = Infinity, minY = Infinity, maxX = -Infinity, maxY = -Infinity
        for (const rect of items) {
            minX = Math.min(minX, rect.x)
            minY = Math.min(minY, rect.y)
            maxX = Math.max(maxX, rectRight(rect))
            maxY = Math.max(maxY, rectBottom(rect))
        }
        return { minX: minX, minY: minY, maxX: maxX, maxY: maxY }
    }
    let raw = bounds(rects)
    while (effectiveCurve > 0.5 && raw.maxX - raw.minX > screenRect.width - 4) {
        effectiveCurve *= 0.75
        rects = buildRects(effectiveCurve)
        raw = bounds(rects)
    }

    if (classic) {
        for (let i = 0; i < rects.length; ++i) {
            const previous = i > 0 ? rects[i - 1] : rects[Math.min(1, rects.length - 1)]
            const delta = i > 0 ? rects[i].x - previous.x : 0
            rects[i].rotation = clamp(-delta / (rowHeight + gap) * 12, -3.0, 3.0)
        }
    }

    raw = bounds(rects)
    const margin = Math.max(6, inset) + (classic ? 4 : 0)
    const bbox = {
        x: raw.minX - margin,
        y: raw.minY - margin,
        width: raw.maxX - raw.minX + margin * 2,
        height: raw.maxY - raw.minY + margin * 2
    }
    const windowX = clamp(bbox.x, screenRect.x + 2,
        Math.max(screenRect.x + 2, screenRight - bbox.width - 2))
    const windowY = clamp(bbox.y, screenRect.y + 2,
        Math.max(screenRect.y + 2, screenBottom - bbox.height - 2))
    const windowWidth = Math.min(bbox.width, screenRect.width - 4)
    const windowHeight = Math.min(bbox.height, screenRect.height - 4)
    const positions = rects.map(rect => ({
        x: rect.x - windowX,
        y: rect.y - windowY,
        width: rect.width,
        height: rect.height,
        rotation: rect.rotation
    }))
    const valid = windowWidth > 0 && windowHeight > 0
        && positions.every(position => position.x >= -0.5 && position.y >= -0.5
            && position.x + position.width <= windowWidth + 0.5
            && position.y + position.height <= windowHeight + 0.5)
    return {
        valid: valid,
        visibleCount: visible,
        hiddenCount: hidden,
        style: style,
        direction: direction,
        curve: direction * effectiveCurve,
        positions: positions,
        windowRect: { x: windowX, y: windowY,
                      width: Math.max(1, windowWidth), height: Math.max(1, windowHeight) },
        anchor: { x: center.x - windowX, y: center.y - windowY }
    }
}

/**
 * Automatic keeps a Fan for a small number of files only when every visible
 * card fits without overlap and without leaving the screen. Otherwise it
 * selects the scrollable Grid.
 */
function resolveMode(settingMode, anchorRect, screenRect, fanOptions) {
    if (settingMode === 2) {
        return "grid"
    }
    if (settingMode === 3) {
        return "curved"
    }
    const layout = fanLayout(anchorRect, screenRect, fanOptions)
    if (settingMode === 1) {
        return layout.valid ? "fan" : "grid"
    }
    const count = fanOptions && fanOptions.count !== undefined ? fanOptions.count : 0
    if (count > 0 && count <= 8 && layout.valid && layout.hiddenCount === 0) {
        return "fan"
    }
    return "grid"
}

function gridColumns(count) {
    if (count <= 9) {
        return 3
    }
    if (count <= 16) {
        return 4
    }
    return 5
}

function gridContentSize(count, cellWidth, cellHeight, headerHeight, footerHeight, maxRows, columnsOverride) {
    const columns = Math.max(1, Math.min(columnsOverride || gridColumns(count), gridColumns(count)))
    const rows = Math.max(1, Math.ceil(count / columns))
    const visibleRows = Math.min(rows, Math.max(1, maxRows))
    return {
        columns: columns,
        rows: rows,
        visibleRows: visibleRows,
        width: columns * cellWidth,
        height: headerHeight + visibleRows * cellHeight + footerHeight
    }
}
