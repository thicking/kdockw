# KDockW v0.8.0 — Adaptive Dock Sizing

Date: 2026-11-26
Status: implementation review; owner manual acceptance pending.

## Problem

The dock's content is a content-wrapping `Flow` inside a layer-shell surface
whose primary axis is fixed to the output length. When the row is longer than
the surface, `dockPanel` is centered and extends past both screen edges. This is
most visible after moving a long horizontal dock to the left or right edge,
where the same number of items must fit the output height. Users had to reduce
the configured icon size manually.

## Root cause

- `DockView::updateSize()` sized the surface from the screen geometry and the
  configured icon size; it never measured the live presentation rows against
  the available primary length.
- `main.qml` derived item extents, spacing, hit-testing radii and magnification
  extension directly from `DockSettings.iconSize` / `iconSpacing`.
- `DockPresentationModel` knew every row extent (task icon, Folder Stack,
  Launcher, media widget, separators, spacers) but did not expose whether a row
  follows the icon size or keeps a fixed extent.
- No code path distinguished the user's configured size from an effective
  runtime size.

## Chosen design

One sizing pass is owned by the existing `DockView` geometry layer. It does not
create a second layout engine and never writes user configuration.

`src/utils/docksizing.h` computes the largest effective icon size in
`[24, configuredIconSize]` satisfying:

```
sum(scaled row extents + fixed row extents)
+ spacing * (rows - 1)
+ boundary gap (when pinned/running zones are separated)
+ iconSize * (maxZoomFactor - 1)
<= screen primary length - primary content padding
```

- Tasks, Folder Stacks, the Launcher icon, compact media and automatic
  separators scale with the effective icon size.
- Fixed spacers, explicitly sized separators, media Controls (96 px floor) and
  Expanded media keep their configured extents.
- Spacing scales proportionally with the icon size. Content padding, indicator
  reserve and corner style remain fixed.
- A 48-step monotonic bisection finds the effective size without per-frame
  recalculation.
- The magnification term reserves one effective icon's maximum visual growth so
  a fully magnified edge icon cannot cross the output edge. Existing zoom
  clamping remains active.
- When the configured layout fits, the effective size and spacing are exactly
  the configured values. Removing rows or freeing screen length restores them.

`DockPresentationModel::zoomLayoutSpecs()` now also reports
`scalesWithIcon`, derived from the same row rules used by `DockItem` and the
media display mode. `DockView::setPresentationModel()` connects structural model
changes and size-affecting roles to a zero-delay coalesced `updateSize()`.
Screen geometry, edge, icon size, spacing, content padding and max zoom changes
use the same path. QML consumes `DockView.effectiveIconSize` and
`DockView.effectiveIconSpacing` for layout, zoom, hit testing, drag feedback and
preview anchors. `DockView` publishes `adaptiveOverflowLength` and
`adaptiveSizingActive` for diagnostics and the future overflow task.

The minimum effective icon size is **24 logical pixels**, the existing lowest
manually selectable icon size in `kdockw.kcfg`. Keeping the automatic floor at
the same value avoids introducing a second, lower usability limit. At that size
icons, badges, running indicators and preview anchors remain distinguishable.
Below it the three-dot indicator and badge geometry dominate the icon.

## Overflow analysis for Dock Overflow Protection

No residual-overflow mechanism is implemented in this task. Candidate designs:

1. **Primary-axis scrolling:** pan the row inside a clipped overflow
   container, with edge arrows/wheel/keyboard support. Best preserves item
   order and magnification, but requires scroll-aware hit testing, DnD target
   mapping, preview/popup anchors, input regions and edge affordances.
2. **Overflow container/menu:** keep a fixed number of items and move the rest
   into a grouped popup. Easier to keep the dock surface stable, but hides
   task identity, complicates ordering/grouping and needs a clear overflow
   count.
3. **Second row/wrap:** visually simple but changes the dock's cross-axis
   reservation, edge semantics and screen-space cost; not recommended without a
   broader dock redesign.
4. **Edge chevrons/page controls:** a bounded page-like overflow is simpler
   than free scrolling but still needs the same anchor, DnD and accessibility
   work.

Recommendation: prototype primary-axis scrolling and the overflow container
side by side, measure hit testing/DnD/preview anchor cost, and choose with the
owner after adaptive sizing acceptance. Do not implement either now.

## Automated verification

- Production Release build + full CTest: **255/255 passed**.
- Diagnostic Release build + full CTest: **259/259 passed**.
- New unit coverage: fits without change, proportional shrink, restore after
  removal, orientation/geometry changes, fixed widget extents, magnification
  reserve, minimum-size residual overflow, deterministic repeated calculations,
  empty/invalid geometry and configuration preservation.
- New QML coverage drives all four edges, checks effective item size/spacing and
  panel shrink, then verifies restoration of the configured layout.
- Existing QML/KWin integration coverage for hit testing, DnD, previews,
  Launcher, media widget, badges, indicators and all edges passed unchanged.
- `git diff --check` and docs SEO checks passed.
- `clang-format` is not installed in this environment; the repository pre-commit formatting hook could not be run. Formatting was kept consistent manually.
- Full Distro E2E was not run for this development candidate.

## Diagnostic candidate

- Implementation commit: `ab3d650` (`feat(dock): fit long docks with adaptive icon sizing`).
- Diagnostic launcher commit: `3b1a0ad` (`test(tools): add v0.8.0 adaptive sizing diagnostic launcher`).
- Build: `build/v080-diagnostic-release`, Release, `KDOCKW_DIAGNOSTIC_BUILD=ON`.
- Stage: `build/v080-diagnostic-release/stage/bin/kdockw`.
- Version: `0.8.0-dev`.
- GNU Build ID: `f9001e3e8028a8c1acd0cf2f383459928d91b00c`.
- Source/stage Build ID match verified by launcher preflight.
- Russian source/stage catalog hashes match;
  `build/v080-diagnostic-release/src/locale/ru/LC_MESSAGES/kdockw.mo` and the
  staged catalog are byte-identical.
- KService preflight resolves the diagnostic Desktop ID and grants TaskManager,
  activation feedback and KWin ScreenCast metadata.
- Installed stable `/usr/bin/kdockw` v0.7.2 was **not stopped** and was not
  changed.

Launch (after the owner decides to begin manual acceptance):

```bash
systemctl --user stop 'app-com.thicking.kdockw@*.service'
tools/kdockw-v080-dev-start --profile adaptive-sizing-review
```

Restore stable v0.7.2:

```bash
tools/kdockw-v080-dev-stop-and-restore
```

The start script refuses if stable is still running, if another KDockW process
is active, or if the stage identity/catalog checks fail. The restore script
stops only the recorded candidate and starts the installed stable version.

## Manual acceptance checklist

Use a dense dock with enough task icons, a Folder Stack, Launcher, media widget,
separator/spacer and at least one unpinned running application.

- [ ] **Top:** long dock fits; configured size is used when there is room.
- [ ] **Bottom:** long dock shrinks automatically; no item starts or ends outside
      the output.
- [ ] **Left:** the same long dock fits the shorter vertical axis; no top/bottom
      overflow.
- [ ] **Right:** vertical fit and edge-facing magnification remain correct.
- [ ] **Configured → effective:** reduce available length until icons/spacing
      shrink; confirm the saved icon size in Settings does not change.
- [ ] **Restore:** remove items or return to a longer edge/output; size and
      spacing return to the saved values.
- [ ] **Dynamic rows:** launch/close unpinned apps and add/remove pinned apps;
      layout recalculates once without flicker or cyclic resizing.
- [ ] **Monitor/geometry:** change output resolution, orientation, fractional
      scale or selected monitor; dock stays on the chosen output/edge.
- [ ] **Magnification:** Spring and Classic, Parabolic and In-Place; hover edge
      icons and confirm no off-screen growth or jitter.
- [ ] **Interactions:** click, grouped activation, internal reorder, external DnD,
      Folder Stack, Launcher, media popup, previews, badges, indicators,
      auto-hide/Dodge and v0.7.2 drop behavior.
- [ ] **Minimum size:** create enough entries to reach 24 px; confirm further
      content remains inside the adaptation range and record the residual
      overflow for Dock Overflow Protection.
- [ ] **Restore stable:** stop the candidate and verify `/usr/bin/kdockw`
      v0.7.2 is the only running dock.

## Known limitations

- Owner manual acceptance on real Plasma/Wayland is **NOT VERIFIED**.
- The overflow solution and its UX are **NOT IMPLEMENTED**; only residual
  overflow is calculated and exposed.
- Fixed-width widgets do not shrink, so a dock made mostly of large fixed
  widgets can still overflow at the 24 px icon floor.
- Adaptive size changes disable the panel cross-axis size animation while the
  effective size is reduced, preventing transient clipping; the dock's
  spring/zoom animations and item flow animations are unchanged.
- Full Distro E2E and browser packaging checks were not run for this development
  candidate.
- No push, merge, tag, or release was performed.
