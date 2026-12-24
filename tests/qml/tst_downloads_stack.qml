// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

import QtQuick
import QtTest
import com.thicking.kdockw 1.0
import "../../src/qml/DownloadsStackLayout.js" as StackLayout
import "TestUtils.js" as T

Item {
    id: stage
    width: 800
    height: 600

    function addItems(count, prefix) {
        for (let i = 0; i < count; ++i) {
            DownloadsStack.appendItem({
                display: (prefix || "file") + i + ".txt",
                name: (prefix || "file") + i + ".txt",
                fileUrl: "file:///tmp/Downloads/" + (prefix || "file") + i + ".txt",
                iconName: "text-plain",
                mimeType: "text/plain",
                size: i + 1
            })
        }
    }

    function makeAnchor(edge) {
        const size = 40
        let x = 380, y = 280
        if (edge === 0) y = 20
        else if (edge === 1) y = height - 60
        else if (edge === 2) x = 20
        else if (edge === 3) x = width - 60
        return Qt.createQmlObject(
            'import QtQuick; Rectangle { x: ' + x + '; y: ' + y + '; width: 40; height: 40;'
            + ' property rect dockIconRect: Qt.rect(0, 0, 40, 40) }', stage, "downloadsAnchor" + edge)
    }

    TestCase {
        id: testCase
        name: "DownloadsStack"
        when: windowShown

        function init() {
            KDockWMocks.resetAll()
            DownloadsStack.reset()
            DockView.edge = 1
            DockView.screenGeometry = Qt.rect(0, 0, stage.width, stage.height)
            DockSettings.downloadsStackMode = 0
            DockSettings.downloadsStackIconStyle = 1
        }

        function test_automaticChoosesFanThenGrid() {
            addItems(3, "small")
            const anchor = makeAnchor(1)
            const fan = StackLayout.fanLayout(Qt.rect(380, 540, 40, 40), Qt.rect(0, 0, 800, 600),
                                         { dockEdge: 1, count: 3, itemWidth: 106, itemHeight: 124,
                                           iconSize: 40 })
            verify(fan.valid)
            compare(StackLayout.resolveMode(0, Qt.rect(380, 540, 40, 40), Qt.rect(0, 0, 800, 600),
                                        { dockEdge: 1, count: 3, itemWidth: 106, itemHeight: 124,
                                          iconSize: 40 }), "fan")
            compare(StackLayout.resolveMode(0, Qt.rect(380, 540, 40, 40), Qt.rect(0, 0, 800, 600),
                                        { dockEdge: 1, count: 20, itemWidth: 106, itemHeight: 124,
                                          iconSize: 40 }), "grid")
            compare(StackLayout.resolveMode(2, Qt.rect(380, 540, 40, 40), Qt.rect(0, 0, 800, 600),
                                        { dockEdge: 1, count: 3, itemWidth: 106, itemHeight: 124,
                                          iconSize: 40 }), "grid")
            anchor.destroy()
        }

        function test_fanGeometryStaysOnScreenOnAllEdges() {
            const screen = Qt.rect(0, 0, 800, 600)
            const anchors = [
                Qt.rect(380, 20, 40, 40),
                Qt.rect(380, 540, 40, 40),
                Qt.rect(20, 280, 40, 40),
                Qt.rect(740, 280, 40, 40)
            ]
            for (let edge = 0; edge < 4; ++edge) {
                const layout = StackLayout.fanLayout(anchors[edge], screen, {
                    dockEdge: edge, count: 16, itemWidth: 106, itemHeight: 124,
                    iconSize: 40, maxItems: 12
                })
                verify(layout)
                verify(layout.windowRect.x >= 0)
                verify(layout.windowRect.y >= 0)
                verify(layout.windowRect.x + layout.windowRect.width <= screen.width + 0.5)
                verify(layout.windowRect.y + layout.windowRect.height <= screen.height + 0.5)
                compare(layout.positions.length, layout.visibleCount + (layout.hiddenCount > 0 ? 1 : 0))
                for (const position of layout.positions) {
                    verify(position.x >= 0)
                    verify(position.y >= 0)
                    verify(position.x + 106 <= layout.windowRect.width + 0.5)
                    verify(position.y + 124 <= layout.windowRect.height + 0.5)
                }
            }
        }

        function test_fanShiftsArcAtScreenCorners() {
            const screen = Qt.rect(0, 0, 800, 600)
            const topLeft = StackLayout.fanLayout(Qt.rect(10, 5, 40, 40), screen, {
                dockEdge: 2, count: 8, itemWidth: 106, itemHeight: 124,
                iconSize: 40, maxItems: 12
            })
            const bottomRight = StackLayout.fanLayout(Qt.rect(750, 555, 40, 40), screen, {
                dockEdge: 3, count: 8, itemWidth: 106, itemHeight: 124,
                iconSize: 40, maxItems: 12
            })
            for (const layout of [topLeft, bottomRight]) {
                verify(layout.valid)
                verify(layout.visibleCount > 0)
                verify(layout.windowRect.x >= 0)
                verify(layout.windowRect.y >= 0)
                verify(layout.windowRect.x + layout.windowRect.width <= screen.width + 0.5)
                verify(layout.windowRect.y + layout.windowRect.height <= screen.height + 0.5)
            }
        }

        function test_fanCapsVisibleItemsWhenSpaceIsTight() {
            const layout = StackLayout.fanLayout(Qt.rect(380, 540, 40, 40), Qt.rect(0, 0, 800, 600), {
                dockEdge: 1, count: 20, itemWidth: 106, itemHeight: 124, iconSize: 40, maxItems: 12
            })
            verify(layout.visibleCount > 0)
            verify(layout.visibleCount < 20)
            verify(layout.hiddenCount > 0)
            verify(layout.positions.length === layout.visibleCount + 1)
        }

        function absCenter(layout, position) {
            return Qt.point(layout.windowRect.x + position.centerX,
                            layout.windowRect.y + position.centerY)
        }

        function test_curvedGeometryStaysOnScreenOnAllEdges() {
            const screen = Qt.rect(0, 0, 800, 600)
            const anchors = [
                Qt.rect(380, 20, 40, 40),
                Qt.rect(380, 540, 40, 40),
                Qt.rect(20, 280, 40, 40),
                Qt.rect(740, 280, 40, 40)
            ]
            for (let edge = 0; edge < 4; ++edge) {
                const layout = StackLayout.curvedLayout(anchors[edge], screen, {
                    dockEdge: edge, count: 20, itemWidth: 224, itemHeight: 52,
                    gap: 6, inset: 12, maxItems: 9, maxAngleDeg: 24
                })
                verify(layout)
                verify(layout.valid)
                verify(layout.visibleCount > 0)
                verify(layout.visibleCount <= 9)
                verify(layout.windowRect.x >= 0)
                verify(layout.windowRect.y >= 0)
                verify(layout.windowRect.x + layout.windowRect.width <= screen.width + 0.5)
                verify(layout.windowRect.y + layout.windowRect.height <= screen.height + 0.5)
                compare(layout.positions.length, layout.visibleCount + (layout.hiddenCount > 0 ? 1 : 0))
                for (const position of layout.positions) {
                    verify(position.visual.x >= -0.5)
                    verify(position.visual.y >= -0.5)
                    verify(position.visual.x + position.visual.width <= layout.windowRect.width + 0.5)
                    verify(position.visual.y + position.visual.height <= layout.windowRect.height + 0.5)
                }
            }
        }

        function test_curvedCapsItemsAndRemainsDistinctFromFan() {
            const screen = Qt.rect(0, 0, 800, 600)
            const layout = StackLayout.curvedLayout(Qt.rect(380, 540, 40, 40), screen, {
                dockEdge: 1, count: 20, itemWidth: 224, itemHeight: 52,
                gap: 6, inset: 12, maxItems: 9, maxAngleDeg: 24
            })
            verify(layout.visibleCount < 20)
            verify(layout.hiddenCount > 0)
            verify(layout.positions.length === layout.visibleCount + 1)
            verify(layout.radius > 0)
        }

        function test_curvedColumnFollowsVerticalDocks() {
            const screen = Qt.rect(0, 0, 800, 600)
            for (const edge of [2, 3]) {
                const anchor = edge === 2 ? Qt.rect(20, 280, 40, 40)
                                          : Qt.rect(740, 280, 40, 40)
                const layout = StackLayout.curvedLayout(anchor, screen, {
                    dockEdge: edge, count: 12, itemWidth: 224, itemHeight: 52,
                    gap: 6, inset: 12, maxItems: 9, maxAngleDeg: 24
                })
                verify(layout)
                verify(layout.valid)
                const first = layout.positions[0]
                const second = layout.positions[1]
                verify(Math.abs(second.centerY - first.centerY) >= 52)
                verify(Math.abs(second.centerX - first.centerX) > 0.5)
                verify(Math.abs(absCenter(layout, first).y - (anchor.y + anchor.height / 2)) < 1)
            }
        }

        function test_curvedClassicUsesLargeIconsAndVariableLabels() {
            const screen = Qt.rect(0, 0, 1200, 800)
            const anchor = Qt.rect(980, 740, 40, 40)
            const rowWidths = [180, 260, 140, 220, 200, 160, 240, 120, 210]
            const layout = StackLayout.curvedLayout(anchor, screen, {
                dockEdge: 1, count: 20, style: "classic", direction: 3,
                iconSize: 52, labelSide: "left", rowWidths: rowWidths,
                moreWidth: 200, gap: 10, inset: 12, maxItems: 9, maxAngleDeg: 24
            })
            verify(layout)
            verify(layout.valid)
            compare(layout.style, "classic")
            compare(layout.positions.length, layout.visibleCount + 1)
            compare(layout.positions[0].height, 52)
            compare(layout.positions[0].width, rowWidths[0])
            compare(layout.positions[1].width, rowWidths[1])
            compare(layout.positions[layout.visibleCount].width, 200)
            verify(layout.positions[0].centerY > layout.positions[1].centerY)
            verify(layout.positions[0].centerY > layout.positions[layout.positions.length - 1].centerY)
            const last = layout.positions[layout.positions.length - 1]
            verify(layout.positions[0].rotation >= 0)
            verify(last.rotation > layout.positions[0].rotation + 10)
            verify(last.rotation <= 24.5)
            compare(layout.positions[0].pivotX, rowWidths[0] - 26)
            verify(Math.abs(absCenter(layout, layout.positions[0]).x
                - (anchor.x + 20)) < 1)
        }

        function test_curvedClassicLabelSideMirrorsIconCenters() {
            const screen = Qt.rect(0, 0, 1600, 1000)
            const anchor = Qt.rect(800, 900, 40, 40)
            const rowWidths = [180, 240, 140, 200, 160, 220]
            const base = {
                dockEdge: 1, count: 6, style: "classic", iconSize: 52,
                gap: 10, inset: 12, maxItems: 9, maxAngleDeg: 24,
                direction: 3, rowWidths: rowWidths, moreWidth: 200
            }
            const left = StackLayout.curvedLayout(anchor, screen,
                Object.assign({}, base, { labelSide: "left" }))
            const right = StackLayout.curvedLayout(anchor, screen,
                Object.assign({}, base, { labelSide: "right" }))
            verify(left.valid && right.valid)
            compare(left.labelSide, "left")
            compare(right.labelSide, "right")
            for (let i = 0; i < left.positions.length; ++i) {
                const lc = absCenter(left, left.positions[i])
                const rc = absCenter(right, right.positions[i])
                verify(Math.abs(lc.x - rc.x) < 0.5,
                       "label side must not move the icon center: " + i)
                verify(Math.abs(lc.y - rc.y) < 0.5)
                const width = left.positions[i].width
                compare(left.positions[i].pivotX, width - 26)
                compare(right.positions[i].pivotX, 26)
                compare(left.positions[i].rotation, right.positions[i].rotation)
            }
        }

        function test_curvedLabelSideIsIndependentOfBendDirection() {
            const screen = Qt.rect(0, 0, 1600, 1000)
            const anchor = Qt.rect(800, 900, 40, 40)
            const base = {
                dockEdge: 1, count: 6, style: "classic", iconSize: 52,
                gap: 10, inset: 12, maxItems: 9, maxAngleDeg: 24,
                rowWidths: [180, 180, 180, 180, 180, 180], moreWidth: 180
            }
            for (const direction of [1, 2, 3]) {
                const left = StackLayout.curvedLayout(anchor, screen,
                    Object.assign({}, base, { direction: direction, labelSide: "left" }))
                const right = StackLayout.curvedLayout(anchor, screen,
                    Object.assign({}, base, { direction: direction, labelSide: "right" }))
                verify(left.valid && right.valid)
                compare(left.direction, right.direction)
                for (let i = 0; i < left.positions.length; ++i) {
                    const lc = absCenter(left, left.positions[i])
                    const rc = absCenter(right, right.positions[i])
                    verify(Math.abs(lc.x - rc.x) < 0.5)
                    verify(Math.abs(lc.y - rc.y) < 0.5)
                }
            }
        }

        function test_curvedCardsIgnoreLabelSide() {
            const screen = Qt.rect(0, 0, 1600, 1000)
            const anchor = Qt.rect(800, 900, 40, 40)
            const base = {
                dockEdge: 1, count: 6, style: "cards", itemWidth: 224,
                itemHeight: 52, gap: 6, inset: 12, maxItems: 9,
                maxAngleDeg: 24, direction: 3
            }
            const left = StackLayout.curvedLayout(anchor, screen,
                Object.assign({}, base, { labelSide: "left" }))
            const right = StackLayout.curvedLayout(anchor, screen,
                Object.assign({}, base, { labelSide: "right" }))
            verify(left.valid && right.valid)
            for (let i = 0; i < left.positions.length; ++i) {
                compare(left.positions[i].x, right.positions[i].x)
                compare(left.positions[i].y, right.positions[i].y)
                compare(left.positions[i].pivotX, right.positions[i].pivotX)
                compare(left.positions[i].rotation, right.positions[i].rotation)
            }
        }

        function test_curvedExplicitLabelSidesStayOnScreen() {
            const screen = Qt.rect(0, 0, 1200, 800)
            const anchors = [
                Qt.rect(580, 20, 40, 40),
                Qt.rect(580, 740, 40, 40),
                Qt.rect(20, 380, 40, 40),
                Qt.rect(1140, 380, 40, 40)
            ]
            for (let edge = 0; edge < 4; ++edge) {
                for (const side of ["left", "right"]) {
                    const layout = StackLayout.curvedLayout(anchors[edge], screen, {
                        dockEdge: edge, count: 8, style: "classic", iconSize: 52,
                        labelSide: side, rowWidths: [180, 180, 180, 180, 180, 180, 180, 180],
                        moreWidth: 180, gap: 10, inset: 12, maxItems: 9,
                        maxAngleDeg: 24, direction: 0
                    })
                    if (!layout.valid)
                        continue
                    verify(layout.windowRect.x >= 0)
                    verify(layout.windowRect.y >= 0)
                    verify(layout.windowRect.x + layout.windowRect.width <= screen.width + 0.5)
                    verify(layout.windowRect.y + layout.windowRect.height <= screen.height + 0.5)
                    for (const position of layout.positions) {
                        verify(layout.windowRect.x + position.visual.x >= -0.5)
                        verify(layout.windowRect.y + position.visual.y >= -0.5)
                        verify(layout.windowRect.x + position.visual.x + position.visual.width
                            <= screen.width + 0.5)
                        verify(layout.windowRect.y + position.visual.y + position.visual.height
                            <= screen.height + 0.5)
                    }
                }
            }
        }

        function test_curvedVerticalDockRejectsTowardDockLabels() {
            const screen = Qt.rect(0, 0, 1200, 800)
            const leftDock = Qt.rect(20, 380, 40, 40)
            const rightDock = Qt.rect(1140, 380, 40, 40)
            const options = {
                count: 8, style: "classic", iconSize: 52,
                rowWidths: [180, 180, 180, 180, 180, 180, 180, 180],
                moreWidth: 180, gap: 10, inset: 12, maxItems: 9,
                maxAngleDeg: 24, direction: 0
            }
            const leftAway = StackLayout.curvedLayout(leftDock, screen,
                Object.assign({}, options, { dockEdge: 2, labelSide: "right" }))
            const leftToward = StackLayout.curvedLayout(leftDock, screen,
                Object.assign({}, options, { dockEdge: 2, labelSide: "left" }))
            const rightAway = StackLayout.curvedLayout(rightDock, screen,
                Object.assign({}, options, { dockEdge: 3, labelSide: "left" }))
            const rightToward = StackLayout.curvedLayout(rightDock, screen,
                Object.assign({}, options, { dockEdge: 3, labelSide: "right" }))
            verify(leftAway.valid && rightAway.valid)
            verify(!leftToward.valid)
            verify(!rightToward.valid)
        }

        function test_curvedStraightIsExactlyStraight() {
            const screen = Qt.rect(0, 0, 1200, 800)
            const anchor = Qt.rect(580, 740, 40, 40)
            for (const style of ["cards", "classic"]) {
                const layout = StackLayout.curvedLayout(anchor, screen, {
                    dockEdge: 1, count: 12, style: style, iconSize: 52,
                    labelSide: "left", direction: 2, gap: 10, inset: 12,
                    maxItems: 9, maxAngleDeg: 24
                })
                verify(layout.valid)
                compare(layout.radius, 0)
                compare(layout.angleStep, 0)
                for (const p of layout.positions) {
                    compare(p.rotation, 0)
                    verify(Math.abs(p.centerX - layout.positions[0].centerX) < 0.5)
                }
            }
        }

        function test_curvedRadialArcIsConsistent() {
            const screen = Qt.rect(0, 0, 1600, 1000)
            const anchor = Qt.rect(800, 900, 40, 40)
            const layout = StackLayout.curvedLayout(anchor, screen, {
                dockEdge: 1, count: 20, style: "classic", direction: 3,
                iconSize: 52, labelSide: "left",
                rowWidths: [180, 260, 140, 220, 200, 160, 240, 120, 210],
                moreWidth: 200, gap: 10, inset: 12, maxItems: 9, maxAngleDeg: 24
            })
            verify(layout.valid)
            verify(layout.radius > 100)
            verify(Math.abs(layout.maxAngle - 24 * Math.PI / 180) < 0.001)
            for (let i = 0; i < layout.positions.length; ++i) {
                const p = layout.positions[i]
                const dx = p.centerX - layout.arcCenter.x
                const dy = p.centerY - layout.arcCenter.y
                verify(Math.abs(Math.hypot(dx, dy) - layout.radius) < 0.5)
                const expectedAngle = i * layout.angleStep
                verify(Math.abs(p.rotation * Math.PI / 180 - expectedAngle) < 0.002)
                if (i > 0) {
                    const a = layout.positions[i - 1]
                    verify(Math.abs(Math.hypot(p.centerX - a.centerX,
                        p.centerY - a.centerY) - (52 + 10)) < 0.5)
                }
            }
        }

        function test_curvedWidthDoesNotMoveIconCenters() {
            const screen = Qt.rect(0, 0, 1200, 800)
            const anchor = Qt.rect(580, 740, 40, 40)
            const base = {
                dockEdge: 1, count: 6, style: "classic", iconSize: 52,
                labelSide: "left", gap: 10, inset: 12, maxItems: 9,
                direction: 3, maxAngleDeg: 24
            }
            for (const side of ["left", "right"]) {
                const sideBase = Object.assign({}, base, { labelSide: side })
                const shortLayout = StackLayout.curvedLayout(anchor, screen, Object.assign({}, sideBase, {
                    rowWidths: [120, 120, 120, 120, 120, 120],
                    moreWidth: 120
                }))
                const longLayout = StackLayout.curvedLayout(anchor, screen, Object.assign({}, sideBase, {
                    rowWidths: [240, 240, 240, 240, 240, 240],
                    moreWidth: 240
                }))
                verify(shortLayout.valid && longLayout.valid)
                for (let i = 0; i < shortLayout.positions.length; ++i) {
                    const s = absCenter(shortLayout, shortLayout.positions[i])
                    const l = absCenter(longLayout, longLayout.positions[i])
                    verify(Math.abs(s.x - l.x) < 0.5)
                    verify(Math.abs(s.y - l.y) < 0.5)
                }
            }
        }

        function test_curvedReducesSpaceWhenTight() {
            const screen = Qt.rect(0, 0, 360, 800)
            const anchor = Qt.rect(300, 740, 40, 40)
            const layout = StackLayout.curvedLayout(anchor, screen, {
                dockEdge: 1, count: 20, style: "classic", iconSize: 52,
                labelSide: "left",
                rowWidths: [240, 240, 240, 240, 240, 240, 240, 240, 240],
                moreWidth: 240, gap: 10, inset: 12, maxItems: 9,
                direction: 1, maxAngleDeg: 24
            })
            verify(layout)
            verify(layout.valid)
            verify(layout.windowRect.x >= 0)
            verify(layout.windowRect.x + layout.windowRect.width <= 360 + 0.5)
            for (const p of layout.positions) {
                verify(p.visual.x >= -0.5)
                verify(p.visual.x + p.visual.width <= 360 + 0.5)
            }
        }

        function test_curvedVerticalDockDoesNotCrossTheDock() {
            const screen = Qt.rect(0, 0, 1200, 800)
            for (const edge of [2, 3]) {
                const anchor = edge === 2 ? Qt.rect(20, 380, 40, 40) : Qt.rect(1140, 380, 40, 40)
                const layout = StackLayout.curvedLayout(anchor, screen, {
                    dockEdge: edge, count: 12, style: "classic", iconSize: 52,
                    labelSide: edge === 2 ? "right" : "left",
                    direction: edge === 2 ? 1 : 3, gap: 10, inset: 12,
                    maxItems: 9, maxAngleDeg: 24
                })
                verify(layout.valid)
                for (const p of layout.positions) {
                    const visual = p.visual
                    if (edge === 2)
                        verify(layout.windowRect.x + visual.x
                            >= anchor.x + anchor.width + 0.5)
                    else
                        verify(layout.windowRect.x + visual.x + visual.width
                            <= anchor.x + 0.5)
                }
            }
        }

        function test_curvedDirectionSettingsAndAutomaticRoom() {
            const screen = Qt.rect(0, 0, 1200, 800)
            const anchor = Qt.rect(600, 740, 40, 40)
            const base = {
                dockEdge: 1, count: 8, style: "cards", iconSize: 52,
                gap: 6, inset: 12, maxItems: 9, maxAngleDeg: 24
            }
            const left = StackLayout.curvedLayout(anchor, screen,
                Object.assign({}, base, { direction: 1 }))
            const right = StackLayout.curvedLayout(anchor, screen,
                Object.assign({}, base, { direction: 3 }))
            const straight = StackLayout.curvedLayout(anchor, screen,
                Object.assign({}, base, { direction: 2 }))
            verify(left.valid && right.valid && straight.valid)
            verify(left.positions[left.positions.length - 1].centerX < left.positions[0].centerX)
            verify(right.positions[right.positions.length - 1].centerX > right.positions[0].centerX)
            for (const p of straight.positions)
                verify(Math.abs(p.centerX - straight.positions[0].centerX) < 0.5)

            const nearLeft = StackLayout.curvedLayout(Qt.rect(80, 740, 40, 40), screen, base)
            const nearRight = StackLayout.curvedLayout(Qt.rect(1080, 740, 40, 40), screen, base)
            compare(nearLeft.direction, 1)
            compare(nearRight.direction, -1)
        }

        function test_curvedAnchorOrderOnEveryEdge() {
            const screen = Qt.rect(0, 0, 1200, 800)
            const bottom = StackLayout.curvedLayout(Qt.rect(580, 740, 40, 40), screen, {
                dockEdge: 1, count: 8, style: "cards", gap: 6, inset: 12,
                maxItems: 9, maxAngleDeg: 24, direction: 3
            })
            const top = StackLayout.curvedLayout(Qt.rect(580, 20, 40, 40), screen, {
                dockEdge: 0, count: 8, style: "cards", gap: 6, inset: 12,
                maxItems: 9, maxAngleDeg: 24, direction: 3
            })
            verify(bottom.valid && top.valid)
            verify(bottom.positions[0].centerY > bottom.positions[bottom.positions.length - 1].centerY)
            verify(top.positions[0].centerY < top.positions[top.positions.length - 1].centerY)

            for (const edge of [2, 3]) {
                const anchor = edge === 2 ? Qt.rect(20, 380, 40, 40) : Qt.rect(1140, 380, 40, 40)
                const layout = StackLayout.curvedLayout(anchor, screen, {
                    dockEdge: edge, count: 8, style: "cards", gap: 6, inset: 12,
                    maxItems: 9, maxAngleDeg: 24, direction: 0
                })
                verify(layout.valid)
                verify(Math.abs(absCenter(layout, layout.positions[0]).y
                    - (anchor.y + anchor.height / 2)) < 1)
            }
        }

        function test_curvedMirrorAndCardsRotationPolicy() {
            const screen = Qt.rect(0, 0, 1600, 1000)
            const anchor = Qt.rect(800, 900, 40, 40)
            const options = {
                dockEdge: 1, count: 8, style: "classic", iconSize: 52,
                labelSide: "left", gap: 10, inset: 12, maxItems: 9,
                maxAngleDeg: 24
            }
            const left = StackLayout.curvedLayout(anchor, screen,
                Object.assign({}, options, { direction: 1 }))
            const right = StackLayout.curvedLayout(anchor, screen,
                Object.assign({}, options, { direction: 3 }))
            verify(left.valid && right.valid)
            for (let i = 0; i < left.positions.length; ++i) {
                const lc = absCenter(left, left.positions[i])
                const rc = absCenter(right, right.positions[i])
                verify(Math.abs((lc.x - (anchor.x + 20)) + (rc.x - (anchor.x + 20))) < 1)
                verify(Math.abs(left.positions[i].rotation + right.positions[i].rotation) < 0.5)
            }
            const cards = StackLayout.curvedLayout(anchor, screen, {
                dockEdge: 1, count: 8, style: "cards", gap: 6,
                inset: 12, maxItems: 9, maxAngleDeg: 24, direction: 3
            })
            verify(cards.valid)
            verify(Math.abs(cards.positions[cards.positions.length - 1].rotation) <= 11.0)
        }

        function test_gridGeometryStaysOnScreenOnAllEdges() {
            const screen = Qt.rect(0, 0, 800, 600)
            const anchors = [
                Qt.rect(380, 20, 40, 40),
                Qt.rect(380, 540, 40, 40),
                Qt.rect(20, 280, 40, 40),
                Qt.rect(740, 280, 40, 40)
            ]
            for (let edge = 0; edge < 4; ++edge) {
                const geometry = StackLayout.gridGeometry(anchors[edge], screen, {
                    dockEdge: edge, contentWidth: 336, contentHeight: 360,
                    padding: 16, clearance: 12, shadowMargin: 8, inset: 12
                })
                verify(geometry.x >= 0)
                verify(geometry.y >= 0)
                verify(geometry.x + geometry.width <= screen.width + 0.5)
                verify(geometry.y + geometry.height <= screen.height + 0.5)
                verify(geometry.width > 0)
                verify(geometry.height > 0)
            }
        }

        function test_popupFanAndGridModes() {
            addItems(4, "fan")
            const anchor = makeAnchor(1)
            const component = Qt.createComponent("../../src/qml/DownloadsStackPopup.qml")
            compare(component.status, Component.Ready, component.errorString())
            const popup = createTemporaryObject(component, stage, {
                dockRoot: stage,
                anchorItem: anchor,
                verticalDock: false,
                dockEdge: 1
            })
            verify(popup)

            DockSettings.downloadsStackMode = 1
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            compare(popup.currentMode, "fan")
            compare(popup.fanSlots.length, 4)
            verify(popup.x >= 0)
            verify(popup.y >= 0)
            verify(popup.x + popup.width <= stage.width + 0.5)
            verify(popup.y + popup.height <= stage.height + 0.5)
            popup.close()
            tryCompare(popup, "visible", false)

            DownloadsStack.resetItems()
            addItems(12, "grid")
            DockSettings.downloadsStackMode = 2
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            compare(popup.currentMode, "grid")
            verify(popup.gridColumns >= 3)
            verify(popup.gridVisibleRows >= 1)
            verify(popup.x >= 0)
            verify(popup.y >= 0)
            verify(popup.x + popup.width <= stage.width + 0.5)
            verify(popup.y + popup.height <= stage.height + 0.5)
            popup.close()
            tryCompare(popup, "visible", false)

            DockSettings.downloadsStackMode = 3
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            compare(popup.currentMode, "curved")
            verify(popup.curvedSlots.length > 0)
            verify(popup.x >= 0)
            verify(popup.y >= 0)
            verify(popup.x + popup.width <= stage.width + 0.5)
            verify(popup.y + popup.height <= stage.height + 0.5)

            DockSettings.downloadsStackCurvedStyle = 1
            DockSettings.downloadsStackCurvedDirection = 1
            popup.refreshLayout()
            compare(popup.curvedStyle, "classic")
            compare(popup.curvedResult.style, "classic")
            compare(popup.curvedResult.direction, -1)
            verify(popup.curvedSlots.length > 0)
            verify(popup.curvedSlots[0].more === false)
            verify(popup.curvedSlots[0].labelWidth > 0)
            let rows = T.findAll(popup.contentItem, o => o.objectName === "downloadsStackCurvedRow")
            verify(rows.length > 1)
            compare(rows[0].finalRotation, 0)
            verify(rows[rows.length - 1].finalRotation < -5)
            compare(rows[0].pivotX, rows[0].width - popup.classicIconSize / 2)
            const classicLabel = T.findFirst(popup.contentItem,
                o => o.objectName === "downloadsStackCurvedClassicLabel")
            verify(classicLabel)
            compare(classicLabel.renderType, Text.QtRendering)
            compare(classicLabel.renderTypeQuality, Text.VeryHighRenderTypeQuality)
            DockSettings.downloadsStackCurvedDirection = 2
            popup.refreshLayout()
            rows = T.findAll(popup.contentItem, o => o.objectName === "downloadsStackCurvedRow")
            for (const row of rows)
                compare(row.finalRotation, 0)

            DockSettings.downloadsStackCurvedStyle = 0
            DockSettings.downloadsStackCurvedDirection = 3
            popup.refreshLayout()
            compare(popup.curvedStyle, "cards")
            compare(popup.curvedResult.style, "cards")
            compare(popup.curvedResult.direction, 1)
            verify(popup.curvedSlots[0].labelWidth === 0)
            const cardsLabel = T.findFirst(popup.contentItem,
                o => o.objectName === "downloadsStackCurvedCardsLabel")
            verify(cardsLabel)
            compare(cardsLabel.renderType, Text.QtRendering)
            compare(cardsLabel.renderTypeQuality, Text.VeryHighRenderTypeQuality)
            const moreSlot = popup.curvedSlots[popup.curvedSlots.length - 1]
            verify(moreSlot.more)
            popup.activateCurvedSlot(moreSlot)
            compare(popup.currentMode, "grid")

            popup.close()
            tryCompare(popup, "visible", false)
            anchor.destroy()
        }

        function makeDownloadsPopup(anchor, edge) {
            const component = Qt.createComponent("../../src/qml/DownloadsStackPopup.qml")
            compare(component.status, Component.Ready, component.errorString())
            return createTemporaryObject(component, stage, {
                dockRoot: stage,
                anchorItem: anchor,
                verticalDock: false,
                dockEdge: edge
            })
        }

        function test_popupArcModesDisableTheWindowGlass() {
            addItems(4, "glass")
            const anchor = makeAnchor(1)
            const popup = makeDownloadsPopup(anchor, 1)
            verify(popup)
            DockView.popupBlurEnabled = true
            DockView.popupContrastEnabled = true
            DockSettings.downloadsStackMode = 1
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            compare(popup.currentMode, "fan")
            verify(popup.popupGlass)
            compare(popup.popupGlass.blurEnabled, false,
                    "Fan must not blur the whole rectangular popup surface")
            compare(popup.popupGlass.contrastEnabled, false,
                    "Fan must not apply background contrast to the whole popup")
            tryVerify(() => DockView.popupGlassCalls.length > 0)
            let last = DockView.popupGlassCalls[DockView.popupGlassCalls.length - 1]
            compare(last.blur, false)
            compare(last.contrast, false)

            // Switching to grid restores the existing glass and background.
            DockSettings.downloadsStackMode = 2
            popup.modeOverride = ""
            popup.refreshLayout()
            compare(popup.currentMode, "grid")
            compare(popup.popupGlass.blurEnabled, true)
            compare(popup.popupGlass.contrastEnabled, true)
            tryVerify(() => {
                const call = DockView.popupGlassCalls[DockView.popupGlassCalls.length - 1]
                return call && call.blur === true && call.contrast === true
            })
            const background = popup.background
            verify(background)
            verify(background.children[0].visible, "grid keeps its background rectangle")

            // Back to Fan: the glass must be removed again.
            DockSettings.downloadsStackMode = 1
            popup.modeOverride = ""
            popup.refreshLayout()
            compare(popup.currentMode, "fan")
            compare(popup.popupGlass.blurEnabled, false)
            compare(popup.popupGlass.contrastEnabled, false)
            tryVerify(() => {
                const call = DockView.popupGlassCalls[DockView.popupGlassCalls.length - 1]
                return call && call.blur === false && call.contrast === false
            })
            verify(!background.children[0].visible, "Fan has no rectangular background")

            // Curved is the same free-floating arc family.
            DockSettings.downloadsStackMode = 3
            popup.modeOverride = ""
            popup.refreshLayout()
            compare(popup.currentMode, "curved")
            compare(popup.popupGlass.blurEnabled, false)
            compare(popup.popupGlass.contrastEnabled, false)
            popup.close()
            tryCompare(popup, "visible", false)
            anchor.destroy()
        }

        function test_popupCloseDoesNotDisableGlassOnHiddenWindow() {
            // Regression for ISSUE-09 / KDE bug 522547: disabling blur on a
            // hidden popup surface leaves a stale ext_background_effect object
            // in KWindowSystem < 6.32, and the next enable crashes the dock.
            // Closing the popup must not call setPopupGlass at all.
            addItems(4, "hidden-glass")
            const anchor = makeAnchor(1)
            const popup = makeDownloadsPopup(anchor, 1)
            verify(popup)
            DockView.popupBlurEnabled = true
            DockView.popupContrastEnabled = true
            DockSettings.downloadsStackMode = 2
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            tryVerify(() => {
                const call = DockView.popupGlassCalls[DockView.popupGlassCalls.length - 1]
                return call && call.blur === true && call.contrast === true
            })
            const callsBeforeClose = DockView.popupGlassCalls.length
            popup.close()
            tryCompare(popup, "visible", false)
            compare(DockView.popupGlassCalls.length, callsBeforeClose,
                    "closing a popup must not touch KWindowEffects on the hidden surface")
            // Reopening applies the glass again on the visible surface.
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            tryVerify(() => DockView.popupGlassCalls.length > callsBeforeClose
                && DockView.popupGlassCalls[DockView.popupGlassCalls.length - 1].blur === true)
            popup.close()
            tryCompare(popup, "visible", false)
            anchor.destroy()
        }

        function test_popupDefersArcClearWhileNativeDragIsActive_data() {
            return [{ tag: "fan", mode: 1 }, { tag: "curved", mode: 3 }]
        }

        function test_popupDefersArcClearWhileNativeDragIsActive(data) {
            addItems(4, "defer" + data.mode)
            const anchor = makeAnchor(1)
            const popup = makeDownloadsPopup(anchor, 1)
            verify(popup)
            DockSettings.downloadsStackMode = data.mode
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            const slotsProperty = data.mode === 1 ? "fanSlots" : "curvedSlots"
            const before = popup[slotsProperty].length
            verify(before > 0, "expected arc slots before the drag")

            // The native drag has started; the popup closes (compositor/window
            // dismissal). Its cards and drag source must survive until the
            // native operation reports completion or cancellation.
            popup.arcDragStarted()
            compare(popup.activeArcDrags, 1)
            popup.close()
            tryCompare(popup, "visible", false)
            compare(popup[slotsProperty].length, before,
                    "closing during a native drag must not destroy the drag source")
            compare(popup.pendingArcClear, true)

            popup.arcDragFinished()
            compare(popup.activeArcDrags, 0)
            compare(popup.pendingArcClear, false)
            compare(popup[slotsProperty].length, 0,
                    "the deferred clear must run after drag completion")
            anchor.destroy()
        }

        function test_popupClearsArcStateImmediatelyWithoutDrag() {
            addItems(4, "immediate")
            const anchor = makeAnchor(1)
            const popup = makeDownloadsPopup(anchor, 1)
            verify(popup)
            DockSettings.downloadsStackMode = 1
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            verify(popup.fanSlots.length > 0)
            popup.close()
            tryCompare(popup, "visible", false)
            compare(popup.fanSlots.length, 0)
            compare(popup.pendingArcClear, false)
            anchor.destroy()
        }

        function test_popupArcModeEmptyFolderFallsBackToGrid() {
            // No items: the fan layout is invalid, so the popup keeps the grid
            // and its existing background/glass. Only arc modes drop them.
            const anchor = makeAnchor(1)
            const popup = makeDownloadsPopup(anchor, 1)
            verify(popup)
            DockView.popupBlurEnabled = true
            DockView.popupContrastEnabled = true
            DockSettings.downloadsStackMode = 1
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            compare(popup.currentMode, "grid")
            compare(popup.popupGlass.blurEnabled, true)
            compare(popup.popupGlass.contrastEnabled, true)
            verify(popup.background.children[0].visible)
            popup.close()
            tryCompare(popup, "visible", false)
            anchor.destroy()
        }

        function test_popupFanEmptyAreaClosesWithoutActivation_data() {
            return [{ tag: "top", edge: 0 }, { tag: "bottom", edge: 1 },
                    { tag: "left", edge: 2 }, { tag: "right", edge: 3 }]
        }

        function test_popupFanEmptyAreaClosesWithoutActivation(data) {
            addItems(4, "empty" + data.edge)
            DockView.edge = data.edge
            const anchor = makeAnchor(data.edge)
            const popup = makeDownloadsPopup(anchor, data.edge)
            verify(popup)
            DockSettings.downloadsStackMode = 1
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            compare(popup.currentMode, "fan")
            const backdrop = T.findFirst(popup.contentItem,
                o => o.objectName === "downloadsStackFanBackdrop")
            verify(backdrop, "Fan must expose the empty-space backdrop")
            const cards = T.findAll(popup.contentItem, o => o.objectName === "downloadsStackFanCard")
            verify(cards.length > 0)
            // The layout keeps an inset margin around the card bounding box;
            // the near corner is outside every card.
            verify(cards.every(card => !card.contains(
                card.mapFromItem(backdrop, 2, 2))))
            const before = DownloadsStack.calls.filter(c => c.name === "openItem").length
            mouseClick(backdrop, 2, 2, Qt.LeftButton)
            tryCompare(popup, "visible", false)
            compare(DownloadsStack.calls.filter(c => c.name === "openItem").length, before,
                    "an empty-area click must not activate a download")
            anchor.destroy()
        }

        function test_popupFanCardClickStillActivates() {
            addItems(4, "card")
            const anchor = makeAnchor(1)
            const popup = makeDownloadsPopup(anchor, 1)
            verify(popup)
            DockSettings.downloadsStackMode = 1
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            const cards = T.findAll(popup.contentItem, o => o.objectName === "downloadsStackFanCard")
            verify(cards.length > 0)
            // The last delegate is painted last and is the topmost card at its
            // own centre even where the arc packs neighbours tightly.
            const target = cards[cards.length - 1]
            const expectedRow = target.modelData.row
            mouseClick(target, target.width / 2, target.height / 2, Qt.LeftButton)
            tryCompare(popup, "visible", false)
            verify(DownloadsStack.calls.some(c => c.name === "openItem" && c.row === expectedRow),
                   "the card click must keep its activation path")
            anchor.destroy()
        }

        function test_popupFanEmptyHoverDoesNotHoverCards() {
            addItems(4, "hover")
            const anchor = makeAnchor(1)
            const popup = makeDownloadsPopup(anchor, 1)
            verify(popup)
            DockSettings.downloadsStackMode = 1
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            const backdrop = T.findFirst(popup.contentItem,
                o => o.objectName === "downloadsStackFanBackdrop")
            const cards = T.findAll(popup.contentItem, o => o.objectName === "downloadsStackFanCard")
            verify(backdrop && cards.length > 0)
            mouseMove(backdrop, 2, 2)
            compare(cards.every(card => !card.hovered), true,
                    "empty space must not hover a download card")
            popup.close()
            tryCompare(popup, "visible", false)
            anchor.destroy()
        }

        function test_popupSurfacePreservesDockAlpha() {
            const previousColor = DockView.backgroundColor
            const previousOpacity = DockSettings.backgroundOpacity
            const anchor = makeAnchor(1)
            const component = Qt.createComponent("../../src/qml/DownloadsStackPopup.qml")
            compare(component.status, Component.Ready, component.errorString())
            const popup = createTemporaryObject(component, stage, {
                dockRoot: stage,
                anchorItem: anchor,
                verticalDock: false,
                dockEdge: 1
            })
            verify(popup)
            for (const alpha of [0.25, 0.50, 0.75, 0.95, 1.0]) {
                DockView.backgroundColor = Qt.rgba(0.24, 0.28, 0.32, alpha)
                compare(Math.round(popup.surfaceColor.a * 100), Math.round(alpha * 100),
                    "the popup must keep the dock surface alpha instead of compositing it away")
            }
            compare(Math.round(popup.surfaceColor.r * 255), Math.round(0.24 * 255))
            DockSettings.backgroundOpacity = 0.0
            DockView.backgroundColor = Qt.rgba(0.24, 0.28, 0.32, 0.0)
            compare(popup.surfaceColor.a, 0.0,
                "a transparent dock must produce a transparent popup surface")
            popup.destroy()
            anchor.destroy()
            DockView.backgroundColor = previousColor
            DockSettings.backgroundOpacity = previousOpacity
        }

        function test_popupClassicLabelPositionAndFallback() {
            addItems(1, "label")
            const anchor = makeAnchor(2)
            anchor.x = 20
            anchor.y = 280
            const component = Qt.createComponent("../../src/qml/DownloadsStackPopup.qml")
            compare(component.status, Component.Ready, component.errorString())
            const popup = createTemporaryObject(component, stage, {
                dockRoot: stage,
                anchorItem: anchor,
                verticalDock: true,
                dockEdge: 2
            })
            verify(popup)
            DockSettings.downloadsStackMode = 3
            DockSettings.downloadsStackCurvedStyle = 1
            DockSettings.downloadsStackCurvedDirection = 3
            DockSettings.downloadsStackLabelPosition = 1
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            compare(popup.currentMode, "curved")
            compare(popup.curvedResult.labelSide, "right",
                    "a label toward a left-side dock must fall back away from it")
            compare(DockSettings.downloadsStackLabelPosition, 1,
                    "the safe fallback must not rewrite the saved label position")
            compare(DockSettings.downloadsStackCurvedDirection, 3)
            verify(popup.curvedResult.direction === 1)
            let rows = T.findAll(popup.contentItem, o => o.objectName === "downloadsStackCurvedRow")
            verify(rows.length === 1)
            compare(rows[0].labelLeft, false)
            compare(rows[0].pivotX, popup.classicIconSize / 2)

            DockSettings.downloadsStackLabelPosition = 2
            popup.refreshLayout()
            compare(popup.curvedResult.labelSide, "right")
            rows = T.findAll(popup.contentItem, o => o.objectName === "downloadsStackCurvedRow")
            compare(rows[0].labelLeft, false)

            DockSettings.downloadsStackCurvedDirection = 1
            popup.refreshLayout()
            compare(popup.curvedResult.direction, -1)
            compare(popup.curvedResult.labelSide, "right")
            compare(DockSettings.downloadsStackLabelPosition, 2)
            compare(DockSettings.downloadsStackCurvedDirection, 1)

            popup.close()
            tryCompare(popup, "visible", false)
            anchor.destroy()
        }

        function test_folderNavigationAndBack() {
            DownloadsStack.resetItems()
            DownloadsStack.appendItem({
                display: "Archives",
                name: "Archives",
                fileUrl: "file:///tmp/Downloads/Archives",
                iconName: "folder",
                isDirectory: true,
                mimeType: "inode/directory"
            })
            DownloadsStack.appendItem({
                display: "readme.txt",
                name: "readme.txt",
                fileUrl: "file:///tmp/Downloads/readme.txt",
                iconName: "text-plain",
                mimeType: "text/plain"
            })
            const anchor = makeAnchor(1)
            const component = Qt.createComponent("../../src/qml/DownloadsStackPopup.qml")
            const popup = createTemporaryObject(component, stage, {
                dockRoot: stage,
                anchorItem: anchor,
                verticalDock: false,
                dockEdge: 1
            })
            DockSettings.downloadsStackMode = 2
            popup.openFor(anchor)
            tryCompare(popup, "visible", true)
            compare(popup.currentItemCount, 2)

            popup.activateRow(0)
            tryCompare(popup, "browsingFolder", true)
            tryCompare(popup.folderBrowserModel, "count", 2)
            compare(popup.currentMode, "grid")
            compare(popup.currentTitle, "Archives")
            verify(popup.folderBrowserModel.currentUrl.toString().endsWith("/Archives"))

            popup.activateBrowserRow(0)
            tryCompare(popup.folderBrowserModel, "count", 1)
            verify(popup.folderBrowserModel.currentUrl.toString().endsWith("/Archives/Nested"))

            popup.folderGoBack()
            tryCompare(popup.folderBrowserModel, "count", 2)
            verify(popup.folderBrowserModel.currentUrl.toString().endsWith("/Archives"))

            popup.folderGoBack()
            tryCompare(popup, "browsingFolder", false)
            compare(popup.currentItemCount, 2)
            popup.close()
            tryCompare(popup, "visible", false)
            anchor.destroy()
        }

        function test_iconStylesAndCompletionAnimation() {
            addItems(2, "icon")
            const component = Qt.createComponent("../../src/qml/DownloadsStackItem.qml")
            compare(component.status, Component.Ready, component.errorString())
            const item = createTemporaryObject(component, stage, {
                iconSize: 48,
                verticalDock: false,
                dockEdge: 1
            })
            verify(item)
            verify(item.stackStyle)
            verify(item.hasStackContent)
            compare(item.stackItems.length, 2)

            DockSettings.downloadsStackIconStyle = 0
            verify(!item.stackStyle)
            verify(!item.hasStackContent)

            DownloadsStack.activeDownload = true
            DownloadsStack.progressKnown = true
            DownloadsStack.progress = 0.5
            verify(item.progressVisible)
            verify(item.progressRingVisible)
            verify(item.progressBadgeVisible)
            compare(item.progressBadgeText, "50%")
            DownloadsStack.progressKnown = false
            compare(item.progressBadgeText, "…")
            DownloadsStack.activeDownload = false
            verify(!item.progressVisible)

            DockSettings.downloadsStackIconStyle = 2
            DockSettings.downloadsStackCustomIconName = "folder-download"
            verify(item.customStyle)
            compare(item.resolvedThemeIconName, "folder-download")
            verify(item.themeIconSource.indexOf("folder-download") >= 0)
            DockSettings.downloadsStackCustomIconPath = Qt.resolvedUrl("fixtures/icon-alpha.png").toString()
            verify(item.hasCustomImage)
            verify(item.customImageSource.length > 0)

            const completed = []
            DownloadsStack.downloadCompleted.connect(function(fileName) {
                completed.push(fileName)
            })
            DownloadsStack.downloadCompleted("icon1.txt")
            tryCompare(item, "completionAnimationRunning", true)
            compare(completed.length, 1)
        }
    }
}
