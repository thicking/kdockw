> **Implementation update (2026-12-01).** The owner reversed the recommended deferral and returned Issue #5 to v0.8.0 for the public beta. Standard remains the default; the opt-in experimental compatibility mode is implemented on `feat/v080-always-visible-modes`. The review's evidence and risk findings remain authoritative; native VM acceptance is still pending.

# Issue #5 — Always Visible partial screen reservation

**Recommendation for v0.8.0 (historical review)** Keep Standard reservation as the default and preserve the existing no-reservation choice. The original recommendation was to defer the opt-in Plasma panel compatibility mode because overlap, dynamic release and output transitions remained unresolved. **Owner decision (2026-12-01):** return Issue #5 to v0.8.0 and implement the mode as an explicit experimental opt-in with Standard fallback, documented overlap limits and dedicated-VM acceptance. Issue #5 remains open.

**Scope** [KDockW Issue #5](https://github.com/thicking/kdockw/issues/5) describes two centered floating side panels and three floating top panels on Debian 13/Plasma 6.3 and Debian 14/Plasma 6.7. Replacing the left native panel with KDockW in Always Visible moves the upper-left panel even when their visible rectangles do not overlap. The reporter observed improved behavior for their native panels on 6.7. The original KDockW checkout was `a2169c7`, with research worktree `06d7100` on `fix/v080-always-visible`. The staged KDockW Build ID was `d8cb8cf065ee6a01813535c43482efd22fa3856f`. Historical QA recorded production CTest 311/311 and diagnostic CTest 318/318. This review used saved data and static analysis. Those baselines were not rerun.

**Evidence labels** CONFIRMED refers to an inspected source path or a named saved observation. LIKELY marks an inference. NOT VERIFIED identifies scenarios absent from usable evidence.

## How reservation and placement interact

KDockW's Always Visible mode requests a positive exclusive zone on the visual layer surface. A left dock uses Top layer and the `Left|Top|Bottom` anchor pattern. The zero longitudinal dimension lets KWin stretch the native surface along the edge even when the visible dock occupies only part of it. One saved trace records `set_anchor(7)`, `set_exclusive_edge(0)` (Left inferred), `set_exclusive_zone(76)` and `set_size(401, 0)`. The other profiles produced different zones. Visual content, input shape and reserved geometry are separate. [Wayland dock platform](../../src/platform/waylanddockplatform.cpp), [DockView](../../src/shell/dockview.cpp).

KWin has two relevant calculations:

1. Layer-shell placement allocates positive-zone surfaces against a running output rectangle in Overlay, Top, Bottom, Background order. Each allocation subtracts its zone and edge margin from that rectangle. A later positive-zone surface consumes the remaining rectangle even if its painted region could have fit beside the first surface. Zero-zone surfaces use the resulting work area. Zone `-1` uses output bounds. An exclusive edge can be inferred for an unambiguous single-edge or three-edge anchor pattern. Corner patterns in the fixture need an explicit exclusive edge. [KWin 6.6.6 layer-shell integration](https://invent.kde.org/plasma/kwin/-/blob/v6.6.6/src/layershellv1integration.cpp#L66).
2. KWin derives the longitudinal bounds of a layer-shell strut from the native window rectangle. Workspace code retains clipped strut rectangles for restricted movement and separately reduces rectangular work, placement and maximize areas. A smaller longitudinal strut therefore cannot by itself preserve the whole rectangular maximize area. [Layer-shell strut geometry](https://invent.kde.org/plasma/kwin/-/blob/v6.6.6/src/layershellv1window.cpp#L138), [Workspace areas](https://invent.kde.org/plasma/kwin/-/blob/v6.6.6/src/workspace.cpp#L2378).

Within the same protocol layer, sorting considers window stacking layer and an anchor-derived weight. The 6.6.6 weight favors the `Left|Right` anchor pattern regardless of the actual width. The stable sort preserves incoming order for ties. The 6.3.0 source predates that weight. It is present in 6.4.0 via backport `c8275e5d47`, in 6.5.0 onward via `1d3a21ba58`, and remains in 6.7.0. The move to fractional geometry in 6.7.0 retains the placement mechanism. [6.3.0](https://invent.kde.org/plasma/kwin/-/blob/v6.3.0/src/layershellv1integration.cpp), [6.4.0](https://invent.kde.org/plasma/kwin/-/blob/v6.4.0/src/layershellv1integration.cpp), [6.5.0](https://invent.kde.org/plasma/kwin/-/blob/v6.5.0/src/layershellv1integration.cpp), [6.7.0](https://invent.kde.org/plasma/kwin/-/blob/v6.7.0/src/layershellv1integration.cpp).

## Saved results

**CONFIRMED — actual KDockW plus a test panel.** Pixel analysis of the two preserved 1600×900 screenshots measured the red fixture panel at `(76,0,300,40)` with the dock first and `(0,0,300,40)` with the panel first. The dock-first Wayland trace requests a 76 px positive dock zone. This corrects the earlier x=0-in-both-orders summary and refines the historical estimate of a 70 px shift for this pair of artifacts. The fixture is a layer-shell test panel. The screenshot does not establish how the reporter's native panels are ordered. Evidence is under `.agent-work/issues/issue-5/nested-dock-first/` and `nested-panel-first/` in `shots/screen.png` and `dock.log`. The separate older Overlay and Bottom-layer controls support layer-order sensitivity and do not establish native Plasma behavior.

**Evidence coverage.** The 30 November QA and release-readiness notes are in the research worktree, and older screenshots, harness logs and fixture sources are in `.agent-work/issues/issue-5/`. The December evidence is in `.agent-work/sessions/issue-5-architecture/`:

| Saved run | What can be used |
| --- | --- |
| `matrix` | First-pass standalone geometry, zone-zero visual control, exploratory rotation, size, close/reopen, right-edge and neighbor-restart snapshots. The positive corner neighbor lacked an explicit exclusive edge in these cases. |
| `matrix-v2` | Corrected corner neighbor edge and five completed `ISSUE5_ORACLE` snapshots for the full, finite and split comparisons. A `split-long.log` file alone does not establish a completed long-case snapshot. |
| `matrix-v3` | Six completed snapshots, including the long, actually intersecting case. Source, individual client traces and `kwin.log` agree on finite single-edge anchoring and why only the corner neighbor needs a separate explicit edge request. |
| `native`, `native-v3` | Real Plasma panels plus a dock fixture. Both logs contain baseline, full dock Plasma-first and split dock Plasma-first. Both record `native-plasma-first-split` before interruption. Neither contains the native dock-first phase. |

The saved `fixture.cpp` uses raster windows with transparent pixels, the split reservation uses `WindowTransparentForInput`, and the harness queries geometry with the KWin scripting oracle. `native-panels.js` requests three floating top panels and a floating right panel. The native logs capture actual committed zone requests and resulting geometry. Neither fixture certifies Qt Quick visual/input regions, popups or the full KDockW lifecycle.

The corrected standalone matrix on KWin 6.6.6 used a 1600×900 output, a 50 px left zone and a 300×40 top-left panel. Rectangles are `(x, y, width, height)`. The final matrix log is `.agent-work/sessions/issue-5-architecture/matrix-v3/kwin.log`, lines 10–20.

| Case | Top-left panel | Visual dock / reservation | Result |
| --- | --- | --- | --- |
| Full native extent, dock first | (50, 0, 300, 40) | Native surface (0, 0, 50, 900), painted length 400 | Neighbor displaced by 50 px |
| Full native extent, panel first | (0, 0, 300, 40) | Native surface (0, 40, 50, 860) | Dock surface starts below panel |
| Partial native extent, dock first | (50, 0, 300, 40) | (0, 250, 50, 400) | Narrowing the surface alone leaves the displacement |
| Split, dock first and panel first | (0, 0, 300, 40) | Visual (0, 250, 50, 400), reservation (0, 270, 50, 400) | Neighbor stays at x=0 in both orders |
| Split, long dock | (0, 0, 300, 40) | Visual (0, 25, 50, 850), reservation (0, 45, 50, 850) | Visual dock overlaps panel by 50×15 px |

The split uses a Top visual surface with zone `-1` and a Bottom reservation surface with zone 50. For all six retained snapshots the maximized window matched the reported work, placement and maximize rectangles `(50,40,1550,860)`. A preliminary zone-zero visual control let KWin move the visual surface away from its own reserved strip. That control's neighboring corner surface lacked the explicit exclusive edge, so its vertical reservation is unusable as evidence. The earlier close and reopen snapshots indicate that a strut can disappear and return, but rotation, resize, mode changes, right-edge behavior and the complete lifecycle were not verified with the corrected fixture.

Stock Plasma 6.6.6 uses a separate panel policy. `shouldPanelReserveSpace()`, introduced in 6.4 by `11523d82d`, selects a thickest NormalPanel per edge/output (ties keep the earlier candidate). Other panels use zone `-1`. The saved Plasma-first runs had a 54 px top reservation, a 40 px right reservation, and top-left x=0 with both full and split fixtures. The work and maximize rectangles changed from `(0,54,1560,846)` without the dock to `(50,54,1510,846)` with it. The split reserve frame starts at y=277, while the visual frame starts at y=250. The incident blocked the dock-first phase in both runs. These are native-panel comparison runs with a dock fixture. The exact KDockW and reporter panel combination on Plasma 6.3 or 6.7 remains **NOT VERIFIED**. [Plasma 6.6.6 PanelView](https://invent.kde.org/plasma/plasma-workspace/-/blob/v6.6.6/shell/panelview.cpp).

## Eight independent findings

### 1. Can KDockW address the behavior by itself?

**CONFIRMED** for a bounded case. A separate Bottom reservation and Top visual with zone `-1` preserve the short test panel's position and the maximize inset. `LayerShellV1Integration::rearrangeLayer()` explains the different placement. **NOT VERIFIED** as a general KDockW fix. A single finite surface still displaced the neighbor and standard layer-shell provides no complete view of foreign layer panels or their occupied rectangles. Arbitrary collision avoidance and exact reporter behavior require compositor evidence or an explicitly bounded layout. DeepSeek's conclusion that there was no proven general fix stands. A claim of client-side impossibility for every layout would be too strong.

### 2. Does the proposed weight change fix the defect?

**CONFIRMED by source.** The proposed `anchor & (Top|Bottom)` test also matches the dock's `Left|Top|Bottom` (and `Right|Top|Bottom`). It can leave the original tie or favor a corner top panel over a short left dock in a selected case. Anchor flags encode constraints on both axes. The inferred or explicit exclusive edge identifies the perpendicular axis of reservation. Even an edge-based fixed priority would select which surface is displaced when the case is rotated. It would leave true overlap policy undefined. Reject the patch as a general solution. Use four edges, both creation orders, full and finite panels, and an actual overlap control in any upstream alternative. [Sorting and positive-zone passes](https://invent.kde.org/plasma/kwin/-/blob/v6.6.6/src/layershellv1integration.cpp#L165).

### 3. Why do native Plasma panels behave differently?

**CONFIRMED by source and saved 6.6.6 traces.** The Plasma shell can coordinate its own panels via the corona's `shouldPanelReserveSpace()`; PanelView supplies finite geometry, alignment, explicit edge and per-panel zone. The NormalPanel policy selects a thickest panel per output/edge in the inspected 6.4–6.7 sources. The other native panels are laid out with `-1`, so their placement does not consume or follow the reduced rectangle. A fresh Plasma build on 6.7 is unnecessary to establish that source behavior. **LIKELY** contributor to the reporter's version difference. Their actual reserves, mapping order and which panel wins the policy remain **NOT VERIFIED**. The legacy KDE plasma-shell role does not provide a supported third-party coordination API for the current layer-shell dock. A Wayland surface already assigned a layer role cannot simply be assigned a second role. [PanelView](https://invent.kde.org/plasma/plasma-workspace/-/blob/v6.6.6/shell/panelview.cpp), [Plasma policy commit](https://invent.kde.org/plasma/plasma-workspace/-/commit/11523d82d), [layer-shell protocol XML](https://invent.kde.org/plasma/kwin/-/blob/v6.6.6/src/wayland/protocols/wlr-layer-shell-unstable-v1.xml).

### 4. Can a separate reservation surface work?

**CONFIRMED** for the measured short fixtures, with a work-area inset and no panel displacement in both corrected standalone orders. **LIKELY** implementable as an opt-in mode with a narrow layout contract. Keep the existing visual DockView, its popup parentage, and the independent edge trigger. Only the Bottom surface requests a positive zone. Its native strut can have finite longitudinal extent, while the maximize area remains rectangular and shrinks across the output. The eventual setting should describe Plasma panel compatibility. A promise of partial maximize-area reservation is unsupported.

The differing coordinates are **CONFIRMED** and expected. KWin centers the zone-`-1` visual on the 900 px output and the positive Bottom surface on the remaining rectangle after Top placement. For a 400 px dock the result is y=250 on the output, y=270 after a 40 px top reservation, and y=277 after 54 px. A bottom inset changes the difference in the opposite direction. Coinciding coordinates are unnecessary for the measured maximize inset. Drift is material for restricted movement, foreign panel overlap, and same-edge stacking. No production guarantee of exact strut-to-visual alignment follows from the samples.

### 5. Which regressions matter?

| Risk | Status and mitigation |
| --- | --- |
| Long dock overlaps a panel | **CONFIRMED** 50×15 px overlap in `split-long`. Changing layers does not prevent it. A compatibility scope needs a proven collision guard or a bounded layout contract verified with the user. Reserving extra space or guessing per-panel geometry from a work rectangle is insufficient. |
| Feedback loop and stale or double zones | **LIKELY** if `DockView::updateSize()` reads reservation-induced geometry, or if both native owners publish a positive zone. Derive a stable intent from visual layout and physical output geometry, deduplicate commits, and release the old role before activating the next. Dynamic release and transitions remain **NOT VERIFIED** for the app. |
| Regressions from a finite visual surface | **LIKELY** because `DockView::recomputeAdaptiveSizing()` consumes actual surface length, and the native surface also carries tooltips, zoom and theme bounds. The single-surface alternative demonstrated no placement benefit. Preserve the full visual extent and derive a compact reservation from rest geometry. |
| Invisible window captures input or focus | The fixture requests transparent input. **NOT VERIFIED** end to end. Qt Wayland uses an actual empty protocol region with `WindowTransparentForInput`; an empty mask without that flag can reset to the default input region. Set keyboard interactivity None, suppress activation, and verify pointer/touch/DnD and no Task Manager or effect artifacts. [Qt Wayland input region](https://github.com/qt/qtbase/blob/v6.10.2/src/plugins/platforms/wayland/qwaylandwindow.cpp#L535). |
| Popup positioning and output binding | **LIKELY** regression if a popup is reparented or a preview uses the old Boolean as the visual surface's zone. Keep launcher and stack parents and PreviewController's own output setup. Update policy-dependent predictions. Current edge and monitor changes need a pinned reservation role per output and an explicit release path. Multi-monitor, fractional scaling and all popup interactions remain **NOT VERIFIED** in the new mode. |

### 6. What did the native prototypes verify?

**CONFIRMED** both native Plasma-first split runs have x=0 for the upper-left panel, y=250 for the visual, y=277 for the reservation and `(50,54,1510,846)` for the maximized window and work/placement/maximize areas. Both full-surface Plasma-first comparators have x=0 too, so this native order alone does not show improvement over Standard. Corrected standalone split comparisons show the ordering benefit, including dock-first. The long native-panel layout, native dock-first, protected application interactions, and production transition behavior are **NOT VERIFIED**. The exploratory close snapshot restored the left inset, reopen obtained 72 px, and the right-edge record disagreed with the existing maximized window. The zone and resize commands produced no visible change at the sampled times before close. Those results are diagnostic, with the corner-neighbor limitation noted above.

### 7. Which modes should v0.8.0 offer?

| Proposed wording | Feasibility and release decision |
| --- | --- |
| Standard reservation | **CONFIRMED** existing positive zone and default preference. Keep current placement, configuration and sizing for v0.8.0. |
| Plasma panel compatibility | **CONFIRMED** proof of concept for short fixtures. Production **NOT VERIFIED**. Defer the mode. Public beta could follow the separate plan only after VM evidence proves cleanup, input, transitions and overlap handling within an enforceable supported scope. |
| No reservation | **CONFIRMED** already available by turning off Reserve screen space while Always Visible is selected. `DockView::updateSize()` computes 0, and `WaylandDockPlatform::applyExclusiveZone()` sends 0 in Always Visible. Maximized windows can extend behind the dock, subject to other reservations. Zone 0 still honors other panels' exclusive zones during dock placement. It does not activate the Auto Hide or Dodge logic or their zone `-1`. |

A future three-choice control can preserve legacy true/false settings and keep the visibility enum unchanged. Names are provisional. [Implementation plan for DeepSeek](v080-always-visible-implementation-plan.md).

### 8. Is a separate upstream KDE report warranted?

**Yes, as a KWin placement report independent of KIO.** The geometry observation is **CONFIRMED** in 6.6.6. Scope the report to displacement of nonintersecting finite, positive-zone layer surfaces and ask KDE to define the expected placement. The protocol does not guarantee independent partial-edge placement, so describe this as an observed order-dependent limitation or bug candidate, with traces and geometry. Do not frame the proposed weight change as the fix.

For the minimal future reproducer in a separate VM, use a 1600×900 output, a 50×400 left-only anchored Top surface with zone 50 centered along the edge, and a 300×40 top-left anchored Top surface with explicit Top exclusive edge and zone 40. Fix the committed roles, anchor flags, desired sizes, margins and stacking layer. Swap the map order in fresh runs. Capture the panel and dock frames, strut and all area outputs, and one maximized normal window. The measured dock-first x=50 and panel-first x=0 full-extent control give starting observations. Capture the missing finite panel-first comparison, rotate, and add an actual intersection and same-edge control. Repeat with native panels and real KDockW only after the standalone case is understood. No report was submitted.

## Geometry and release boundaries

Use a one-way flow from effective resting geometry and physical output to desired reservation span/depth. Keep the visual sizing path from the existing full-edge DockView and avoid feeding `availableGeometry`, actual reservation coordinates or reservation configure sizes back into either surface. Define and test the allowed span drift or use a verifiably aligned layout. Core layer-shell does not offer absolute placement or an authoritative occupied-panel map. Surface destruction or a committed nonpositive zone releases a reservation. Make destruction the default outgoing path and prove a single owner on every edge/output transition. Detailed mechanics and tests are in the plan.

Splitting visual, trigger and reserve surfaces can separate responsibilities relevant to #3. Keeping the full visual surface retains the potential full-surface rendering artifact. There is no shared-root-cause finding and no change to #3 (Blocked) or Panel Inherit #4 (Review pending owner acceptance). Protected functionality stays in place. The follow-up was static, including inspection of saved screenshots. The existing native harness remains retired. [Project isolation policy](../../AGENTS.md#agent-workspace).
