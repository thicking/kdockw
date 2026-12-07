> **Historical investigation.** Superseded by `v080-always-visible-independent-2026-12-01.md` and the owner decision to defer the Plasma panel compatibility mode beyond v0.8.0. No production Always Visible change was made.

# Always Visible Edge Reservation — Issue #5

Date: 2026-11-30

Issue: [thicking/kdockw#5](https://github.com/thicking/kdockw/issues/5)

Reporter: `Sadi58`. Issue state at investigation: open, no comments.

Branch: `fix/v080-always-visible` (from `a2169c7`; not integrated into the v0.8
development branch)

## Reported behavior

The reporter uses a floating left KDockW dock and several floating Plasma
panels. On Debian 13 with Plasma 6.3, selecting **Always visible** moves the
non-overlapping top-left Plasma panel to the right, as if KDockW reserved the
whole left edge. The reporter uses Auto Hide/Dodge Windows as a workaround.
The report compares this with native Plasma 6.3 panels and says the native
panel conflict no longer occurs on Plasma 6.7. The issue body does not contain a
KDockW trace or a KDockW reproduction on Plasma 6.7.

## Confirmed architecture

KDockW's layer-shell request path:

- `DockVisibilityController` switches to `AlwaysVisible`.
- `WaylandDockPlatform::applyExclusiveZone()` requests a positive zone equal
  to `panelBarHeight + windowGap`; Auto Hide and Dodge request `-1`.
- `DockView::updateSize()` requests `(h, 0)` on a vertical dock, where `0` means
  “stretch along the anchored axis”.
- `WaylandDockPlatform::applyAnchors()` anchors a vertical dock to
  `Left|Top|Bottom` (protocol value 7), so KWin stretches the surface along the
  full screen height.

Captured from the diagnostic build in nested KWin 6.6.6
(`.agent-work/issues/issue-5/nested-panel-first/dock.log`):

```text
-> zwlr_layer_surface_v1#50.set_anchor(7)              # Left|Top|Bottom
-> zwlr_layer_surface_v1#50.set_exclusive_zone(55)
-> zwlr_layer_surface_v1#50.set_exclusive_edge(0)      # KWin infers Left
-> zwlr_layer_surface_v1#50.set_margin(0, 0, 0, 0)
-> zwlr_layer_surface_v1#50.set_size(364, 0)           # 0 = full height
```

After the top panel appeared, KWin shrank the dock surface to `364×860`
(1600×900 output minus the 40 px top panel) and updated the zone to 54. The
surface remained fully stretched: `anchors=7`, `set_size(363, 0)`.

## KWin behavior

KWin 6.6.6 `src/layershellv1window.cpp` (`strutRect`) derives the strut from the
whole layer surface:

- a left strut spans `m_moveResizeGeometry.top()` to
  `m_moveResizeGeometry.bottom()`;
- the 55 px zone is the thickness from the screen edge.

KWin 6.6.6 `src/layershellv1integration.cpp` (`rearrangeLayer`) uses one
`workArea` for the whole output and subtracts each exclusive zone from it:

- `bounds = *workArea` for exclusive surfaces;
- `workArea->adjust(leftMargin + exclusiveZone, 0, 0, 0)` for a left zone.

The same algorithm exists in KWin 6.7.0 (converted to `RectF`). The 6.5
commit `1d3a21ba58a9e54c05be5eab1f28870ebe456c75` only prioritizes **full-width**
horizontal surfaces (`AnchorLeft|AnchorRight`); a custom-length top-left panel
is not covered. The 6.7 commit `c95dc9ebbd` only changes strut coordinates to
floating point.

Plasma 6.4 commit `11523d82d672c8af8a7aeb5388d1000227503f64`
(“Only make thickest visible panel reserve space for each edge”) makes
non-selected native panels request `exclusiveZone=-1`; such panels are placed
against output geometry rather than the reduced work area. Plasma 6.7's
`ShellCorona::shouldPanelReserveSpace()` keeps that policy. This is a
Plasma-panel policy, not a layer-shell guarantee available to a third-party
dock.

## Local reproduction result

**NOT REPRODUCED in nested KWin 6.6.6.**

The diagnostic build was run in an isolated nested KWin at 1600×900 with a
left Always Visible dock and a top-left layer-shell fixture panel (40 px,
scope `dock`). Two orders were tested: panel first, dock first. In both cases
the top-left panel stayed at `x=0`; KDockW's surface shrank below the panel
(`364×860`) and did not move it. Screenshots:

- `.agent-work/issues/issue-5/nested-panel-first/shots/screen.png`
- `.agent-work/issues/issue-5/nested-dock-first/shots/screen.png`

A separate C++ layer-shell fixture was used to probe exclusive-zone ordering
and partial surfaces. It confirmed that KWin reduces the placement area for
later exclusive surfaces, but the fixture does not model the reporter's exact
Plasma panel stack (and several runs were affected by surface stacking). It is
not treated as proof of a KDockW fix.

## Assessment

- **CONFIRMED:** KDockW requests a full-edge strut while Always Visible.
- **CONFIRMED:** KWin derives the strut from the whole layer surface and uses
  the reduced work area when arranging later exclusive surfaces.
- **LIKELY:** the reporter's top-left panel reserves its own space and is
  arranged after KDockW, so the full-edge strut intersects its placement area.
- **NOT VERIFIED:** the exact arrangement on Plasma 6.3 or 6.7 with KDockW. The
  local 6.6.6 session did not reproduce the reported move, and the reporter did
  not attach KWin support information or a KDockW trace.
- **NOT VERIFIED:** a KDockW-only way to reserve only the dock's visible length
  without changing the layer-surface architecture. The standard layer-shell
  request has no separate “strut start/end” field; KWin's work-area reduction
  remains edge-global for subsequent surfaces.

## Options assessed

### A. Standard layer-shell geometry

A partial surface (anchor only the dock edge, desired length equal to the dock
length) would make the strut rectangle partial. This is how Plasma panels
anchor, but it requires replacing KDockW's full-edge QML surface and adapting
Auto Hide, edge trigger, adaptive sizing, tooltips and input geometry. It does
not change KWin's global work-area reduction for later surfaces. The local
fixture did not establish that it fixes the reported top-panel move. Not
implemented without proof.

### B. Version-dependent KWin behavior

No capability or versioned layer-shell request was found that gives a
third-party client a partial panel reservation independent of the work-area
policy. KWin 6.7 source retains the same `rearrangeLayer` behavior. Rejected as
a fix; version-specific workarounds would be fragile.

### C. KDE-specific panel protocol

Plasma panels use layer-shell plus Plasma's own `shouldPanelReserveSpace()`
policy. The KDE panel role does not expose a partial strut API to a third-party
dock. Changing KDockW's surface role would be a major architecture change with
no proven benefit. Rejected.

### D. Upstream KWin placement change

This is the selected direction. KWin's `weightForWindow()` currently gives
priority only to full-width horizontal surfaces
(`AnchorLeft|AnchorRight`). Extending that priority to **every** Top/Bottom
anchored surface would process a custom-length top-left panel before a
left/right dock, which is exactly the control that kept the panel at `x=0` in
the nested experiment. A one-line policy change is sufficient; no protocol
change is needed.

A minimal KWin change in `src/layershellv1integration.cpp` is:

```cpp
static int weightForWindow(const LayerShellV1Window *window)
{
    const Qt::Edges anchor = window->shellSurface()->anchor();
    return (anchor & (Qt::TopEdge | Qt::BottomEdge)) ? 1 : 0;
}
```

This keeps full-width horizontal panels first and also places custom-length
top-left/top-right panels before a left/right dock. KWin 6.3 predates the
`weightForWindow()` helper; it needs an equivalent sort addition. KWin 6.6.6
and 6.7 contain the helper and need only the condition change.

KDockW must not disable its exclusive zone or ship a fragile surface-recreation
timer just to hide the symptom. The local workstation cannot run Plasma 6.3 or
6.7 and the owner is unavailable for a real-session acceptance, so Issue #5
remains blocked until the exact reporter session or an upstream decision is
available.

## Questions for the reporter

1. Exact `plasmashell --version`, `kwin_wayland --version`, Plasma, KDE
   Frameworks and Qt versions; Debian release; `qdbus org.kde.KWin /KWin
   supportInformation`.
2. Is the top-left panel set to reserve space (Always visible) or to Windows
   can cover/Auto Hide? Is it floating, custom length or full width?
3. Does the top-left panel return to its place when KDockW's **Reserve screen
   space** setting is disabled? (Diagnostic only; maximized windows will then
   cover the dock.)
4. Does the panel move after restarting only KDockW, only plasmashell, or the
   whole session?
5. Does it reproduce with only one top-left panel and with the dock changed
   from floating to edge-attached?
6. Is the top-left panel pushed, or is its left part covered by the dock
   surface? A screenshot with a marker at the panel's left edge would
   distinguish the two.
7. If the problem is observed on Plasma 6.7, provide the same information for
   that session; the issue body currently describes the native-panel fix on
   6.7, not a KDockW 6.7 trace.

Do not publish a GitHub comment without owner approval.

## Verification

- No production code change was made for Always Visible.
- KDockW diagnostic build used:
  GNU Build ID `d8cb8cf065ee6a01813535c43482efd22fa3856f`,
  SHA-256
  `a77e40ffd4b4937d8a2dd155733ad66a541639998cf1763cb27a74956504aeda`.
- Full Production CTest re-run on the integrated app code: **311/311**
  (`.agent-work/logs/trash-hardening/ctest-prod-always-visible-audit.log`).
- Full Diagnostic CTest re-run: **318/318**
  (`.agent-work/logs/trash-hardening/ctest-diag-always-visible-audit.log`).
- Local nested KWin: **6.6.6** only. Plasma 6.3 and 6.7 runtime behavior:
  **NOT VERIFIED**.
- The owner is temporarily unavailable for physical acceptance; no manual
  result is claimed.

## Status

Issue #5: **Blocked** on the exact KWin/Plasma panel coordination behavior and
reporter evidence. No CHANGELOG entry. No push, merge to `main`, tag, release
or Issue comment was performed.
