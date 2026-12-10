# KDockW v0.8.0 stable — owner acceptance follow-up (DND-REG-01, DND-REG-02)

Date: 2026-12-10
Branch: `fix/v080-stable-blockers`
Verified product code before this follow-up: `a9e5c18`
Follow-up commits: `e0fb09f`, `d4e79d2`, `d04da3c` (local only, not pushed)
Candidate: `build/v080-diagnostic-release/stage/bin/kdockw`, `0.8.0-dev`,
Build ID `412fdc5d14bd7022f0dcca10321b115a521c9cbe`,
SHA-256 `652f7921ace71916ea55d8fb99a4d6b11c1774ff015c5a7b4b886f2bfb792774`.

**Follow-up manual acceptance: 7/7 PASS. DND-REG-01 and DND-REG-02 are
ACCEPTED / Done.** The accepted DnD paths are frozen; later work must not
change them without a new defect report.

**Widget Zone & Separators: 5/5 PASS.** The owner accepted the separator
rendering fix; all manual-acceptance remarks are closed. **Owner acceptance:
PASS.**

## Owner acceptance result

Manual acceptance of `a9e5c18` **failed**. The owner returned to the installed
beta.4 with the documented restore script. Reported defects:

- **DND-REG-01** — Trash and the Downloads Stack were in the task-manager zone.
  The media player's dynamic placement is accepted.
- **DND-REG-02** — reordering icons and widgets again produced wrong order and
  position. The owner did not see this in beta.4 (`f367f86`).
- **PERF-REG-01** — resource samples while idle were not evidence of a leak.
  The owner later measured beta.4 itself: idle CPU 0–0.07 %, active
  cursor-movement CPU 57.23 % average with an 87 % logical-core peak,
  RSS 437.8 MiB. Candidate RSS was 453.5 MiB.

## DND-REG-01 — root cause and fix

### Profile conversion is not the cause

The diagnostic profile was seeded from the user's production `kdockwrc` at
08:58. The seed, the archived production backup and the current production
file are byte-identical:

```
5eeca9ac920c279b323b121ae03bbc5904f436b040b6d0e70c1eaa779db11aba  seed / production
ba1c2f3151358dd7bc7933d1dae1a61bcecde5a7895dd0199b6b39c604be03c2  profile after the session
```

Production was not modified by the candidate. The profile changed during the
session (10:25) because the application wrote it.

### What changed in the session config

`DockEntries` was rewritten:

| Entry | Seed | After the session |
|---|---|---|
| Media Player | `slot:"end"`, before Downloads | `slot:"end"`, last |
| Downloads Stack | `slot:"end"`, before Trash | `slot:"center"`, inside the task zone |
| Trash | `slot:"end"`, last widget | `slot:"center"`, inside the task zone |
| `ai.opencode` / `winbox` pins | `opencode`, `winbox` | `winbox`, `opencode` |

`PinnedLaunchers` kept the old order, so the pinned swap came through the dock
entries path, not through a launcher-list rewrite.

### Why the widgets could move

1. Widget slot changes have only two writers:
   `DockEntriesModel::setBuiltInWidgetSlot()` (Settings widget-manager combo)
   and `DockEntriesModel::moveEntry()` (dock drag and the manager's ↑/↓
   buttons).
2. `moveEntry()` deliberately gives a moved widget the **target entry's slot**:
   `moved.slot = targetSlot` (`src/models/dockentriesmodel.cpp`). The unit test
   `Dock widget management adds edits moves hides and removes persisted
   entries` asserts that behaviour.
3. The dock's drag path allows a widget source and includes pinned task rows as
   targets (`computeDropIndex()` only excludes widgets when the source is a
   task). A widget dropped near the task boundary therefore lands on a task
   entry, adopts `slot:"center"`, and is persisted there.
4. The Settings widget manager states: "Widgets follow the dock order. Drag and
   drop remains reserved for applications and folders."

That is the defect: a drag near the task boundary silently rewrites the
persisted zone of Trash and the Downloads Stack. Window add/remove alone never
changes a widget slot; it only made the misplaced widgets look like they moved
while the task zone grew around them.

### Fix

`src/qml/main.qml::reorderDockEntries()` now refuses a widget drag whose target
is in a different placement zone. A widget can still be reordered inside its
own zone by dragging, and the zone itself still changes only in Settings.

`src/models/dockpresentationmodel.cpp` gains
`placementSlotForDockIndex()` so QML can compare the authored slots of the
source and target rows.

Regression test: `tst_dock_main.qml::test_widgetDragCannotLeaveItsPlacementZone`
— the cross-zone widget drag is refused, the widget does not move and keeps
`end`; a same-zone widget reorder still succeeds.

## DND-REG-02 — analysis and mitigation

- The persisted result of the session contains exactly one adjacent pinned swap
  plus the two widget zone changes. A pinned swap is what `moveDockEntry()`
  produces for a normal drag or a manager move; `PinnedLaunchers` staying stale
  shows that TaskManager did not take the rewritten launcher list.
- Source and target are resolved by stable entry ID at press and drop
  (`_dragSourceEntryId`, `_dragTargetEntryId`, `dockIndexForEntryId()`), and the
  drop index is computed from resting slot geometry, not from the zoom
  transform. The existing QML drag suite (314 cases) passes.
- No index or identity defect was reproduced in code or tests. The widget
  cross-zone move from DND-REG-01 is the only proven persistent order change
  besides the intended pinned swap.
- Proven candidate-specific drag defect (`d4e79d2`): the floating drag ghost
  built its own `image://icon/<name>?v=<version>` URL and requested
  `sourceSize` = the resting icon size, while the dock item requests
  `iconSize * maxZoomFactor * devicePixelRatio`. That is a different provider
  cache key, so the asynchronous provider returned its transparent placeholder
  for the ghost. The queued render then emitted `iconReady()`, which bumped the
  global `iconCacheVersion` and reloaded every dock icon under the pointer
  during the drag. The ghost now reuses the source item's own
  `resolvedIconSource`/`resolvedIconSourceSize`, so it shows the already-loaded
  raster. Regression test:
  `tst_dock_main.qml::test_dragGhostReusesTheLoadedIconRaster`.
- `DockView::setIconRefreshHold()` holds any remaining icon refreshes while a
  drag is pending or active and applies one refresh after the drag ends.
- The exact drag sequence was not captured in the failed acceptance because
  `KDOCKW_TASK_DIAGNOSTICS` was not enabled. The next run can enable
  `[KDOCKW_DND_TRACE]` (source/target/rows per hold, target change and drop)
  with `--task-diagnostics`.

The remaining "wrong order" claim is therefore **not proven** beyond the widget
zone change; the trace and the guard cover the next reproduction.

## PERF-REG-01 — measurements received

The owner's `ps` samples are lifetime averages. The new beta.4 numbers show the
dock is idle at 0–0.07 % and spends CPU only while the pointer moves over it.
RSS 437.8 MiB (beta.4) vs 453.5 MiB (candidate) is +15.7 MiB, consistent with
the provider's bounded 16 MiB raster cache and placeholders, not with an
unbounded cache. Per the owner's instruction, no performance optimization or
magnification work was started.

## Tests on `e0fb09f`

- Production CTest: **350/350 PASS**.
- Diagnostic CTest: **357/357 PASS**.
- `qml_tst_dock_main`: **315 passed, 0 failed** (includes the widget-zone and
  drag-ghost regression tests).
- `Dock presentation model places built-in widgets in slots without task
  identity`: PASS with the new slot accessor assertions.

## Manual acceptance commands

The current `ci-blockers-review` profile still contains the failed session's
mutated `DockEntries`. Refresh it from the unchanged production config while
starting the candidate; the launcher archives the previous profile config under
`diagnostics/v080-dev/backups/profile-config/`.

```bash
tools/kdockw-v080-dev-start --profile ci-blockers-review --refresh-config \
    --task-diagnostics --performance-diagnostics
```

Checks:

1. Trash and Downloads Stack sit after the task zone; Media Player keeps its
   dynamic placement.
2. Open and close several applications; the widgets keep their zone.
3. Reorder two pinned apps; the dropped app lands where released.
4. Drag Trash and the Downloads Stack inside the end zone; they must not enter
   the task zone. Change their zone in Settings -> Widgets and verify it is
   applied and persists across restart.
5. Watch for `[KDOCKW_DND_TRACE]` and `[KDOCKW_PERF_*]` lines in
   `diagnostics/v080-dev/logs/kdockw.log` if anything still looks wrong.

Restore:

```bash
tools/kdockw-v080-dev-stop-and-restore
```

## Widget placement and divider follow-up (`d04da3c`)

Four owner requests were checked before implementation.

1. **New widgets default to the app zone.** Implemented. The manager's Add
   buttons and the live Media Player enable path now append with slot
   `center`; the presentation places center entries after the pinned apps and
   before running windows. One-time migration of pre-widget-model
   configurations keeps its historical `end` placement so existing users are
   not reordered.
2. **App/widget separators and the task-manager divider look identical.**
   Already implemented. Both use `DockSeparator`; the existing
   `test_builtinSeparatorMatchesTaskManagerInDockCoordinates` covers four
   edges, icon sizes 32/48/64, Spring on/off and both running-indicator
   positions, comparing colour, opacity, thickness, length and cross-axis
   centre. No change was needed.
3. **The task-manager divider can be hidden without touching zone logic.**
   Implemented. New persisted setting `TaskZoneSeparatorVisible` (default
   true) with a switch in Settings -> Behavior -> Tasks; only the drawn line is
   gated. `taskZoneBoundary`, the pinned/running membership used by drag and
   drop, and `taskZoneGap` are unchanged.
4. **Existing user order is preserved.** Implemented by construction: widgets
   are only appended, no schema migration or reorder runs. The same test that
   checks the new slot also asserts that all pre-existing entry IDs keep their
   positions.

New regression tests:

- `test_widgetManagerAddsWidgetsToTheAppZone` — Trash, Downloads Stack and
  Media Player join the center slot and existing entries do not move.
- `test_taskZoneSeparatorCanBeHiddenWithoutChangingZones` — the line
  disappears and returns, `taskZoneBoundary` stays at 2, and a pinned/running
  cross-zone reorder stays refused.
- The settings autosave matrix now covers `TaskZoneSeparatorVisible`.

## Separator rendering follow-up (`1df4912`)

Owner acceptance of Widget Zone & Separators: **4/5 PASS**. The only rejected
item was visual equality of the two separators: different sharpness and
apparent thickness.

### Root cause

Both lines are 1 logical px thick and take the same length, but they are
rasterized at different sub-pixel phases. The dock panel and the centred icon
row can sit on a half pixel (odd content width); the built-in separator then
starts at `item.x + width/2 - 0.5`, while the task-zone divider starts at the
midpoint between the transformed neighbour edges. A 1 px line whose window
coordinate is a half pixel is drawn as **two dimmer pixels**, so it reads as
thicker/blurrier than a line that happens to land on an integer pixel. That is
a rasterization difference, not a component-size difference.

### Why the existing test passed

`test_builtinSeparatorMatchesTaskManagerInDockCoordinates` compared the
`DockSeparator` item sizes (`Math.max(width, height)`) and the cross-axis centre
in **dock-local** coordinates with a 0.01 tolerance. A line at x=378.5 and one
at x=379.0 have identical width, height and centre within that tolerance, so
the half-pixel phase — the actual visible defect — was invisible to the test.
It never mapped the lines to window coordinates, never checked the
device-pixel grid, and never checked the rendered weight.

### Fix

- `DockSeparator` snaps its **window-scene** position and length to the
  device-pixel grid. The binding tracks the parent and ancestor positions and
  the DockItem translate/scale so the snap is re-evaluated when the row settles
  or neighbours magnify.
- Both separators take their length from one dock property
  (`taskZoneSeparatorLength`), removing the `iconSize`/`effectiveIconSize`
  divergence risk.
- Separators are chrome, not icons: they keep full opacity when the icon
  opacity setting is below 1.
- No layout, DnD, widget-placement or separator-visibility change. The panel
  and row geometry are untouched.

### Tests

- `test_builtinSeparatorMatchesTaskManagerInDockCoordinates` now maps both
  lines to window coordinates and asserts, for every edge/size at rest, that
  both start on a device pixel and have identical device-pixel width and
  height; the magnified cases keep the length and cross-axis equality checks.
- Production CTest **350/350**, Diagnostic CTest **357/357**,
  `qml_tst_dock_main` **317/317**.

## Final stabilization gate — exact SHA `fe98bd8`

Verified product SHA: `fe98bd8d89732e51e41bce00362a39c73423b0f1` (branch
`fix/v080-stable-blockers`, pushed). No product code changed after it.

| Gate | Result | Evidence |
|---|---|---|
| Local Production CTest | **PASS** 350/350 | `fe98bd8` |
| Local Diagnostic CTest | **PASS** 357/357 | `fe98bd8` |
| Targeted PREV-011 (Debian 13) | **PASS** 3 passed | [48538526528](https://github.com/thicking/kdockw/actions/runs/48538526528) |
| Build & tests | **PASS** CTest 350/350, release tooling 164 / 1 opt-in skip | [48538518627](https://github.com/thicking/kdockw/actions/runs/48538518627) |
| Exact-SHA Distro E2E | **PASS** all three targets | [48539710601](https://github.com/thicking/kdockw/actions/runs/48539710601) |

Matrix counts:

- Debian 13: **222 passed, 21 skipped, 0 failed**.
- Ubuntu 26.04: **230 passed, 13 skipped, 0 failed**; two-output suite
  **12 passed**; three-output subset **1 passed**.
- Fedora 45: **230 passed, 13 skipped, 0 failed**; two-output suite
  **12 passed**; three-output subset **1 passed**.

These are the same release-target counts as the published beta.4, so the fixes
added no failures and no new skips. No run produced a core-dump artifact.

### QIconLoader invariants on the final SHA

`git diff e0fb09f..HEAD -- src/models/taskiconprovider.* src/shell/dockview.*`
is empty. The final QML delta since `1df4912` is limited to `DockItem.qml`,
`DockSeparator.qml` and `main.qml` separator rendering. No `QIcon` call was
moved back off the GUI thread, the bounded raster cache and 256-entry render
queue are unchanged, and the TaskIconProvider regression tests are part of the
350/350 and remote CTest runs.

### Preserved history

Previous failures remain recorded, not erased: the `fd53b4d` matrix failed on
all three targets at `test_set004_acrylic_background_applies_live`; Build &
tests attempts on `fd53b4d` and `fac33f5` failed on the pre-existing
language-selector layout assertion and passed on rerun/after the fix. Skipped
tests are the documented opt-in/diagnostic and MPRIS-session skips.

## Status

- No push, merge, tag, version bump or release. Local commits `e0fb09f`,
  `d4e79d2`, `d04da3c` and the QA records are not pushed.
- QIconLoader race fix and all beta.4 behaviour retained.
- DND-REG-01: root cause proven, fixed, regression-tested.
- DND-REG-02: widget zone change proven and fixed; the drag ghost's transparent
  placeholder and the resulting global icon reload are proven and fixed; any
  remaining ordering case needs the trace from the next run.
- Owner visual acceptance of DND-REG-01/02: **7/7 PASS, accepted**.
- Owner acceptance: **PASS**, Widget Zone & Separators 5/5.
- All manual-acceptance remarks closed; stable v0.8.0 is technically green and
  awaits the owner's release decision. No merge, tag, version bump or release.