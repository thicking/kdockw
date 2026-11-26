# KDockW v0.8.0 — Dock Overflow Protection

Date: 2026-11-26
Status: accepted by the owner on 2026-11-26. Documented limitations remain in
force; scenarios not separately exercised are not claimed as verified.

## Approved behavior

The owner selected an **Overflow Stack** with an ellipsis (`…`) icon. When the
dock still does not fit at the 24 logical px minimum, the remaining items move
to a Folder Stack-style popup. Dock scrolling, a second row and alternative
overflow UX are explicitly out of scope.

The Overflow Stack is a virtual presentation element. It does not create a
folder, add a dock entry, change pinned order, or write configuration.

## Why this was needed

Adaptive Dock Sizing already reduced icon size and spacing until the configured
minimum. At the minimum, fixed widgets or a very long row can still exceed the
primary-axis content length. Before this change the panel could exceed the real
layer surface and lose trailing items.

## Architecture

- `DockPresentationModel` remains the only owner of the full ordered row list
  and every real task/entry identity.
- `DockVisibleRowsModel` exposes the visible prefix followed by one synthetic
  row with `entryType="overflowStack"`. Because it is a prefix view, visible
  proxy indices still address the same source rows; no index remapping is
  introduced for normal delegates.
- `DockOverflowRowsModel` exposes the hidden suffix for the popup. Spacers and
  separators are omitted because they are layout decoration; tasks, Folder
  Stacks, the Application Launcher and the media widget remain addressable by
  their real identities.
- `DockView` continues to own one adaptive sizing pass. It measures the full
  row, then uses `computeDockOverflow()` only when the full row does not fit at
  the effective minimum. The helper reserves the ellipsis row, its spacing,
  padding and the magnification allowance before choosing the largest fitting
  prefix.
- The dock keeps the 24 px effective size while overflow is active. This avoids
  the resize/visibility feedback loop that would occur if hiding items freed
  enough space to grow icons, which would in turn make the hidden items fit and
  remove the ellipsis again. When the full row fits at 24 px, overflow is
  removed and the ordinary adaptive sizing restores a larger size when possible.
- The ellipsis is rendered by the existing `DockItem` delegate as a virtual
  row, so it participates in the same Flow layout, hit testing, magnification,
  keyboard navigation and edge geometry as real items.
- Hidden items preserve their real `taskIndex`/`entryId`. Popup actions call the
  existing `DockActions`, context-menu and Folder Stack paths.

## Appearance and interaction

- The ellipsis uses the effective icon size, has the same slot/indicator band as
  a dock item, and supports the existing magnification transforms.
- The popup reuses the Folder Stack visual language: same surface colors,
  rounded/shadowed card, grid tile proportions, hover/keyboard highlight,
  scrollbar and close-on-escape/outside behavior.
- Hidden Folder Stacks open through the existing `FolderStackItem` popup, using
  the ellipsis as the anchor. The Application Launcher opens the existing
  launcher popup; the media tile uses the existing media controller play/pause
  action.
- Task tiles preserve running indicators and per-app badges. The ellipsis shows
  an aggregated badge for hidden applications only, deduplicated by app/entry
  identity; visible counters are not duplicated.
- Context menus for tasks and Folder Stacks use the existing handlers.

## Geometry

- The primary-axis fit uses the actual compositor-sized layer surface
  (`height()` for Left/Right, `width()` for Top/Bottom), re-fitting after a
  compositor resize. The full output geometry is only a pre-startup fallback.
- All four edges and all alignment modes use the existing Flow and panel
  geometry. The vertical center alignment fix from Adaptive Dock Sizing remains
  in place.
- The ellipsis is included in the dock content before the fit is finalized, so
  it cannot be placed outside the surface. The popup clamps its requested size
  and position to the reported screen area and scrolls internally when needed.

## Automated verification

- Production Release full CTest: **261/262 passed**. The single failure was
  `kdockw_update_checker_launcher_tests`, an unrelated environment-inspection
  race in an existing test. The failed test passed when rerun in isolation.
  The instability is recorded in the Update Checker Scheduling task card for
  investigation and stabilization in that task.
- Diagnostic Release full CTest: **266/266 passed**.
- New unit coverage:
  - no overflow while the full row fits;
  - minimum-size residual overflow;
  - ellipsis slot and magnification reserve;
  - hidden prefix order and identities;
  - mixed tasks, Folder Stack, Launcher, media, spacer and separator rows;
  - virtual ellipsis data/role mapping and visible-prefix boundary changes;
  - view restoration and no configuration mutation.
- New QML coverage:
  - Overflow popup opens with hidden rows and remains inside the screen;
  - popup updates while open;
  - activation closes the popup before dispatching the hidden item;
  - aggregate badge counts hidden apps and deduplicates repeated app rows.
- Live candidate check confirmed the ellipsis renders after the last fitting
  item with the expected spacing and no clipping.
- Existing QML/KWin coverage for hit testing, DnD, previews, Launcher, media,
  badges, indicators and all edges passed.
- `git diff --check` and docs SEO checks passed.

## Diagnostic candidate

- Implementation commit: `88b0641` (`feat(dock): add overflow stack beyond minimum size`).
- Build: `build/v080-diagnostic-release`, Release, `KDOCKW_DIAGNOSTIC_BUILD=ON`.
- Stage: `build/v080-diagnostic-release/stage/bin/kdockw`.
- Version: `0.8.0-dev`.
- GNU Build ID: `57c913729ae2e1173825f898543a4afdc0e57815`.
- Source/stage/running Build ID match.
- Candidate profile: `overflow-stack-review` (isolated). It deliberately contains
  20 additional launchers so the dock reaches the overflow range at 24 px.
  The normal `adaptive-sizing-review` profile was restored separately.
- The candidate was used for owner acceptance on the Left edge; the ellipsis was
  visible after the last fitting item. The candidate is now stopped and
  installed stable KDockW v0.7.2 is running.

Relaunch the overflow acceptance profile:

```bash
tools/kdockw-v080-dev-stop-and-restore
systemctl --user stop 'app-com.thicking.kdockw@*.service'
tools/kdockw-v080-dev-start --profile overflow-stack-review
```

Restore stable after acceptance:

```bash
tools/kdockw-v080-dev-stop-and-restore
```

## Owner acceptance — 2026-11-26

The owner completed the manual acceptance pass and accepted the Overflow Stack.
The task was moved to `done`. The checklist below is retained as the record of
the accepted behavior and the documented limitations remain part of the
implementation.

## Manual acceptance checklist

- [ ] Overflow appears only when the full row still does not fit at 24 px.
- [ ] The ellipsis is at the end of the dock and stays inside the surface.
- [ ] Clicking the ellipsis opens the popup; clicking again/outside/Escape closes it.
- [ ] Popup stays inside the screen and scrolls for many hidden items.
- [ ] Hidden pinned apps launch; running apps activate; grouped windows behave.
- [ ] Running indicators, numeric badges and the aggregated ellipsis badge are correct.
- [ ] Task and Folder Stack context menus work; Folder Stack opens from the popup.
- [ ] Removing items or gaining length returns items and removes the ellipsis.
- [ ] Top, Bottom, Left and Right; magnification, auto-hide and DnD remain stable.
- [ ] No clipping, flicker, jitter or cyclic ellipsis visibility.
- [ ] Saved icon size, pinned order and configuration are unchanged.

## Known limitations

- Manual acceptance is complete; separately unreported scenarios are not
  claimed as verified.
- Dragging rows out of the popup is not implemented; hidden entries remain in
  the original model and are not corrupted. Dock reorder continues to operate
  on visible rows only.
- The media tile exposes play/pause rather than the full media popup.
- Spacers and separators are omitted from the popup because they are decoration.
- A dock dominated by extremely large fixed widgets can still exceed the surface
  at 24 px; that residual case remains the subject of this task's overflow UX.
- `clang-format` is not installed in this environment; formatting was kept
  consistent manually.
- Full Distro E2E and release publication were not run.
