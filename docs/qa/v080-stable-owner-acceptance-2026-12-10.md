# KDockW v0.8.0 stable — owner acceptance follow-up (DND-REG-01, DND-REG-02)

Date: 2026-12-10
Branch: `fix/v080-stable-blockers`
Verified product code before this follow-up: `a9e5c18`
Follow-up commit: `e0fb09f` (local only, not pushed)
Candidate: `build/v080-diagnostic-release/stage/bin/kdockw`, `0.8.0-dev`,
Build ID `4b61cec8d2cb1b60823e050692d536b4f8bcb4eb`,
SHA-256 `9425e3b7e8348514f2eae4d18e11f309bba4ae5c6ecfdb6edaf27a1b823007d2`.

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
- A second, real candidate for the *visual* "order and position" complaint:
  every queued `iconReady()` bumped `DockView.iconCacheVersion`, which is part
  of every dock icon's source URL. All icons reloaded under the pointer during
  a drag. `DockView::setIconRefreshHold()` now holds those refreshes while a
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
- `qml_tst_dock_main`: **314 passed, 0 failed** (includes the new widget-zone
  regression test).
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

## Status

- No push, merge, tag, version bump or release.
- QIconLoader race fix and all beta.4 behaviour retained.
- DND-REG-01: root cause proven, fixed, regression-tested.
- DND-REG-02: widget zone change proven and fixed; icon refresh churn during
  drags removed; any remaining ordering case needs the trace from the next run.
- Owner visual acceptance: still required.