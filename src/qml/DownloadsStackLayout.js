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
 * Curved places complete entries on one circular arc. The icon/card center
 * is the point on the arc; Classic rotates the complete icon+label entry
 * around the icon center, while Cards use a reduced rotation so the wide
 * cards remain readable. Straight is the zero-angle degenerate case.
 *
 * options: {
 *   anchorRect, screenRect, dockEdge, count, style, direction,
 *   iconSize, labelSide, itemWidth, itemHeight, gap, inset, maxItems,
 *   maxAngleDeg, rowWidths, moreWidth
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
    const maxAngleDeg = options.maxAngleDeg !== undefined ? options.maxAngleDeg : 24
    const maxAngle = maxAngleDeg * Math.PI / 180
    const moreWidth = options.moreWidth || itemWidth
    const center = anchorCenter(anchorRect)
    const screenRight = rectRight(screenRect)
    const screenBottom = rectBottom(screenRect)
    const rowHeight = classic ? iconSize : itemHeight
    const step = rowHeight + gap
    // Classic rotates the complete entry; Cards use a gentler orientation so
    // wide, text-heavy cards remain readable while still visibly following
    // the same arc.
    const rotationFactor = classic ? 1.0 : 0.45

    const invalid = function(hidden) {
        return {
            valid: false, visibleCount: 0, hiddenCount: hidden, style: style,
            labelSide: labelSide, direction: 0, radius: 0, angleStep: 0, maxAngle: 0,
            positions: [], windowRect: { x: 0, y: 0, width: 1, height: 1 },
            arcCenter: { x: 0, y: 0 }, anchor: { x: 0, y: 0 }
        }
    }
    if (count <= 0) {
        return invalid(0)
    }

    let startCenterY
    let verticalSign = -1
    if (edge === 0) {
        startCenterY = rectBottom(anchorRect) + gap + rowHeight / 2
        verticalSign = 1
    } else if (edge === 1) {
        startCenterY = anchorRect.y - gap - rowHeight / 2
        verticalSign = -1
    } else {
        const upSpace = center.y - screenRect.y - inset
        const downSpace = screenBottom - inset - center.y
        verticalSign = upSpace >= downSpace ? -1 : 1
        startCenterY = center.y
    }

    let baseCenterX
    if (edge === 2) {
        baseCenterX = rectRight(anchorRect) + gap + (classic ? iconSize / 2 : itemWidth / 2)
    } else if (edge === 3) {
        baseCenterX = anchorRect.x - gap - (classic ? iconSize / 2 : itemWidth / 2)
    } else {
        const half = classic ? iconSize / 2 : itemWidth / 2
        baseCenterX = clamp(center.x, screenRect.x + inset + half,
            Math.max(screenRect.x + inset + half, screenRight - inset - half))
    }

    const rowWidth = function(index) {
        if (options.rowWidths && index < options.rowWidths.length) {
            return Math.max(1, options.rowWidths[index])
        }
        return classic ? iconSize + gap + 120 : itemWidth
    }

    const pivotForRow = function(width) {
        return classic
            ? { x: labelSide === "left" ? width - iconSize / 2 : iconSize / 2,
                y: rowHeight / 2 }
            : { x: width / 2, y: rowHeight / 2 }
    }

    const baseRowWidth = rowWidth(0)
    const basePivot = pivotForRow(baseRowWidth)
    const baseLeft = baseCenterX - basePivot.x
    const baseRight = baseCenterX - basePivot.x + baseRowWidth
    const leftRoom = baseLeft - screenRect.x - inset
    const rightRoom = screenRight - inset - baseRight

    const rotatedVisual = function(cx, cy, width, height, pivotX, pivotY, angleDeg) {
        const a = angleDeg * Math.PI / 180
        const cos = Math.cos(a)
        const sin = Math.sin(a)
        const corners = [[0, 0], [width, 0], [0, height], [width, height]]
        let minX = Infinity, minY = Infinity, maxX = -Infinity, maxY = -Infinity
        for (const corner of corners) {
            const dx = corner[0] - pivotX
            const dy = corner[1] - pivotY
            const x = cx + dx * cos - dy * sin
            const y = cy + dx * sin + dy * cos
            minX = Math.min(minX, x)
            minY = Math.min(minY, y)
            maxX = Math.max(maxX, x)
            maxY = Math.max(maxY, y)
        }
        return { x: minX, y: minY, width: maxX - minX, height: maxY - minY }
    }

    const buildCandidate = function(sign, visible) {
        const hidden = count - visible
        const slots = visible + (hidden > 0 ? 1 : 0)
        let angle = maxAngle
        // A bend toward a vertical dock must not cross the dock. Reduce the
        // whole arc angle while keeping the saved direction and all rows.
        if (slots > 1 && edge === 2 && sign < 0) {
            const room = Math.max(0, baseLeft - (rectRight(anchorRect) + 2))
            angle = Math.min(angle, 2 * room / (step * (slots - 1)))
        } else if (slots > 1 && edge === 3 && sign > 0) {
            const room = Math.max(0, (anchorRect.x - 2) - baseRight)
            angle = Math.min(angle, 2 * room / (step * (slots - 1)))
        }
        if (slots <= 1 || sign === 0) {
            angle = 0
        }
        const radius = slots > 1 && angle > 0.00001
            ? step * (slots - 1) / angle : 0
        const angleStep = slots > 1 ? angle / (slots - 1) : 0

        const positions = []
        let minX = Infinity, minY = Infinity, maxX = -Infinity, maxY = -Infinity
        for (let i = 0; i < slots; ++i) {
            const width = (hidden > 0 && i === slots - 1) ? moreWidth : rowWidth(i)
            const pivot = pivotForRow(width)
            let cx
            let cy
            let rotation = 0
            if (sign === 0 || radius <= 0) {
                cx = baseCenterX
                cy = startCenterY + verticalSign * i * step
            } else {
                const phi = i * angleStep
                cx = baseCenterX + sign * radius * (1 - Math.cos(phi))
                cy = startCenterY + verticalSign * radius * Math.sin(phi)
                const orientation = sign * (verticalSign < 0 ? 1 : -1)
                rotation = orientation * phi * 180 / Math.PI * rotationFactor
            }
            const visual = rotatedVisual(cx, cy, width, rowHeight,
                pivot.x, pivot.y, rotation)
            minX = Math.min(minX, visual.x)
            minY = Math.min(minY, visual.y)
            maxX = Math.max(maxX, visual.x + visual.width)
            maxY = Math.max(maxY, visual.y + visual.height)
            positions.push({
                centerX: cx, centerY: cy,
                x: cx - pivot.x, y: cy - pivot.y,
                width: width, height: rowHeight,
                pivotX: pivot.x, pivotY: pivot.y,
                rotation: rotation, visual: visual
            })
        }

        const margin = Math.max(6, inset) + (classic ? 4 : 0)
        const bbox = {
            x: minX - margin, y: minY - margin,
            width: maxX - minX + margin * 2,
            height: maxY - minY + margin * 2
        }
        const fitsSize = bbox.width <= screenRect.width - 4
            && bbox.height <= screenRect.height - 4
        let windowX = bbox.x
        let shiftX = 0
        if ((edge === 0 || edge === 1) && fitsSize) {
            windowX = clamp(bbox.x, screenRect.x + 2, screenRight - bbox.width - 2)
            shiftX = windowX - bbox.x
        }
        const windowY = bbox.y
        const shiftY = 0
        const insideScreen = fitsSize
            && bbox.y >= screenRect.y + 2
            && bbox.y + bbox.height <= screenBottom - 2
            && (edge === 0 || edge === 1
                ? true
                : bbox.x >= screenRect.x + 2
                    && bbox.x + bbox.width <= screenRight - 2)
        let outsideDock = true
        if (edge === 2) {
            outsideDock = minX + shiftX >= rectRight(anchorRect) + 0.5
        } else if (edge === 3) {
            outsideDock = maxX + shiftX <= anchorRect.x - 0.5
        }
        return {
            valid: insideScreen && outsideDock,
            visibleCount: visible, hiddenCount: hidden,
            style: style, direction: sign,
            radius: radius, angleStep: angleStep, maxAngle: angle,
            positions: positions, shiftX: shiftX, shiftY: shiftY,
            windowRect: { x: windowX, y: windowY, width: bbox.width, height: bbox.height },
            arcCenter: { x: baseCenterX + sign * radius, y: startCenterY },
            anchor: { x: center.x, y: center.y }
        }
    }

    let signs
    if (directionSetting === 1) {
        signs = [-1]
    } else if (directionSetting === 3) {
        signs = [1]
    } else if (directionSetting === 2) {
        signs = [0]
    } else {
        signs = rightRoom >= leftRoom ? [1, -1] : [-1, 1]
    }

    let best = null
    for (const sign of signs) {
        for (let visible = Math.min(count, maxItems); visible >= 1; --visible) {
            const candidate = buildCandidate(sign, visible)
            if (!candidate.valid) {
                continue
            }
            if (!best || candidate.visibleCount > best.visibleCount) {
                best = candidate
            }
            break
        }
    }
    if (!best) {
        return invalid(count)
    }

    const windowX = best.windowRect.x
    const windowY = best.windowRect.y
    const positions = best.positions.map(position => {
        const visual = position.visual
        return {
            x: position.x + best.shiftX - windowX,
            y: position.y + best.shiftY - windowY,
            width: position.width,
            height: position.height,
            pivotX: position.pivotX,
            pivotY: position.pivotY,
            rotation: position.rotation,
            centerX: position.centerX + best.shiftX - windowX,
            centerY: position.centerY + best.shiftY - windowY,
            visual: {
                x: visual.x + best.shiftX - windowX,
                y: visual.y + best.shiftY - windowY,
                width: visual.width, height: visual.height
            }
        }
    })
    return {
        valid: true,
        visibleCount: best.visibleCount,
        hiddenCount: best.hiddenCount,
        style: best.style,
        labelSide: labelSide,
        direction: best.direction,
        radius: best.radius,
        angleStep: best.angleStep,
        maxAngle: best.maxAngle,
        positions: positions,
        windowRect: { x: windowX, y: windowY,
                      width: best.windowRect.width, height: best.windowRect.height },
        arcCenter: { x: best.arcCenter.x + best.shiftX - windowX,
                     y: best.arcCenter.y + best.shiftY - windowY },
        anchor: { x: best.anchor.x - windowX, y: best.anchor.y - windowY }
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
