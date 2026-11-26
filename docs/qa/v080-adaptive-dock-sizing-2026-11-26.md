# KDockW v0.8.0 — Adaptive Dock Sizing

Date: 2026-11-26
Status: accepted by the owner on 2026-11-26. The diagnostic candidate remains
running for v0.8.0 development.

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

## Vertical acceptance follow-up — 2026-11-26

The first owner acceptance pass found horizontal sizing correct, but a vertical
defect: the top inset looked normal while the bottom of the dock sat too close
to the screen edge, and the last icon was partly clipped in some cases.

Three causes were found:

1. **Wrong primary-axis length.** Adaptive sizing used the full output height
   (`1080 px`) for a vertical dock. The double-anchored layer surface is placed
   below the top panel, so KWin sized it to `1048 px`. The fit therefore allowed
   a `1057 px` panel inside a `1048 px` surface, clipping the bottom icon. The
   same mismatch did not appear horizontally because the dock spans the full
   output width.
2. **Asymmetric center alignment.** `dockPanel.alignedContentStart()` centered
   content inside the asymmetrically padded area. The configured defaults are
   `ContentPaddingTop=8` and `ContentPaddingBottom=0`, so a vertical centered
   dock placed its content 8 px lower than the panel center. The panel itself
   was centered, but the icons were not. The same code applied to horizontal
   docks, where the default left/right values are both 8 px and the defect was
   not visible.
3. **Content animation outliving the panel animation.** Adaptive sizing disables
   the panel width/height Behaviors so the surface follows the effective size
   immediately. `dockRow.animatedContentWidth/Height` remained animated,
   however, so a live `Flow` could grow beyond the panel during an add/remove
   or size change and clip its trailing icon until the animation finished.

Checks performed:

- **Available height:** the output is 1080 px, but the vertical layer surface is
  1048 px below the top panel. The old fit used 1080 px with top/bottom padding
  8/0, allowing 1072 px of content. The corrected fit uses the real 1048 px
  surface and 1040 px of content.
- **Minimum size:** the vertical acceptance logs reported effective sizes of
  26.7–32.7 px. The 24 px floor was not reached, and residual overflow was
  ~`1e-9` px, so this was not the known minimum-size overflow.
- **Magnification reserve:** one maximum icon growth is reserved, and the zoom
  layout's edge clamp keeps the grown row inside the available bounds. No
  reserve change was required.
- **Layer-shell geometry:** the compositor sizes the stretched vertical axis to
  the available 1048 px, not the full 1080 px output. Adaptive sizing now reads
  the actual QWindow surface length and re-fits when the compositor resizes it;
  the full output geometry is only a pre-show fallback.

The fix:

- Adaptive sizing now uses the actual stretched layer-surface length (`height()`
  for a vertical dock, `width()` for a horizontal dock), with the output
  geometry only as a pre-show fallback. A `resizeEvent()` re-fits when the
  compositor constrains the surface to an exclusive zone.
- A vertical centered dock now centers content in the full panel, using only
  the configured total padding (`top + bottom`) and never adding a spacer. Start
  and End alignment keep their directional padding, and horizontal alignment is
  unchanged.
- `dockRow.animatedContentWidth` and `animatedContentHeight` now snap together
  with the panel while `DockView.adaptiveSizingActive` is true, preventing the
  Flow from outgrowing the panel during adaptive transitions.
- Regression coverage checks both vertical edges for equal panel/content
  insets, no clipped first/last item, an adaptive 28 px layout near the stage
  limit, and immediate content-extent tracking during adaptive changes. Unit
  tests verify the 1048 px constrained surface, both primary-axis insets, an
  effective size above 24 px, and a fit with the magnification reserve.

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

Initial implementation:

- Production Release build + full CTest: **255/255 passed**.
- Diagnostic Release build + full CTest: **259/259 passed**.

Vertical geometry follow-up (`9c88f80`, `a977209`):

- Production Release build + full CTest: **256/256 passed**.
- Diagnostic Release build + full CTest: **260/260 passed**.
- New unit coverage: vertical asymmetric top/bottom insets, effective size above
  the 24 px floor, fit with magnification reserve, plus the original fit,
  proportional shrink, restore, orientation, fixed-widget, minimum-overflow,
  determinism and configuration-preservation cases.
- New QML coverage drives all four edges, checks effective item size/spacing and
  panel shrink, then verifies restoration of the configured layout. Vertical
  regression cases check left/right panel and content symmetry, no clipped
  first/last item at configured and adaptive 28 px sizes, and immediate content
  extent tracking while adaptive sizing is active.
- Existing QML/KWin integration coverage for hit testing, DnD, previews,
  Launcher, media widget, badges, indicators and all edges passed unchanged.
- `git diff --check` and docs SEO checks passed.
- `clang-format` is not installed in this environment; the repository pre-commit formatting hook could not be run. Formatting was kept consistent manually.
- Full Distro E2E was not run for this development candidate.

## Diagnostic candidate

- Implementation commit: `ab3d650` (`feat(dock): fit long docks with adaptive icon sizing`).
- Vertical follow-up commits: `9c88f80` (`fix(dock): center vertical content and prevent adaptive clipping`) and `a977209` (`fix(dock): fit adaptive sizing to the real layer surface`).
- Diagnostic launcher commit: `3b1a0ad` (`test(tools): add v0.8.0 adaptive sizing diagnostic launcher`).
- Build: `build/v080-diagnostic-release`, Release, `KDOCKW_DIAGNOSTIC_BUILD=ON`.
- Stage: `build/v080-diagnostic-release/stage/bin/kdockw`.
- Version: `0.8.0-dev`.
- GNU Build ID: `e0018e3b2648d4e032b252aed87dddff15c96e63`.
- Source/stage Build ID match verified after the follow-up install.
- Russian source/stage catalog hashes match;
  `build/v080-diagnostic-release/src/locale/ru/LC_MESSAGES/kdockw.mo` and the
  staged catalog are byte-identical.
- KService preflight resolves the diagnostic Desktop ID and grants TaskManager,
  activation feedback and KWin ScreenCast metadata.
- Installed stable `/usr/bin/kdockw` v0.7.2 was **not stopped** and was not
  changed.

The accepted candidate is currently running. To relaunch the same profile:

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

## Owner acceptance — 2026-11-26

The owner completed the manual acceptance pass and accepted Adaptive Dock
Sizing. Horizontal and vertical adaptation, all four edges, the corrected
vertical geometry, size restoration and the existing interactions were
confirmed in real Plasma/Wayland. The task was moved to `done`.

The candidate at Build ID
`e0018e3b2648d4e032b252aed87dddff15c96e63` is intentionally left running for the
next v0.8.0 task; stable v0.7.2 was not changed.

## Manual acceptance checklist

The checklist below is retained as the reference for future candidates and for
the v0.8.0 release acceptance pass.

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

- Manual acceptance is complete; no known defect remains from this task.
- The overflow solution and its UX are **NOT IMPLEMENTED**; only residual
  overflow is calculated and exposed. The approved Overflow Stack is the next
  v0.8.0 task.
- Fixed-width widgets do not shrink, so a dock made mostly of large fixed
  widgets can still overflow at the 24 px icon floor.
- Adaptive size changes disable the panel cross-axis size animation while the
  effective size is reduced, preventing transient clipping; the dock's
  spring/zoom animations and item flow animations are unchanged.
- Full Distro E2E and browser packaging checks were not run for this development
  candidate.
- No push, merge, tag, or release was performed.
