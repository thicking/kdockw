# DRAFT — KDE bug report (not published)

**Product:** plasma-workspace (libtaskmanager)
**Component:** Task Manager / libtaskmanager
**Title:** TasksModel::move() + syncLaunchers() leaves hideActivatedLaunchers filter stale: launcher row reappears next to its window row

## Summary

With `SortManual`, `separateLaunchers=false`, `launchInPlace=true`,
`hideActivatedLaunchers=true`, `GroupApplications`, moving a running
pinned window row with `TasksModel::move()` and committing it with
`syncLaunchers()` leaves the model in an inconsistent state: the
application is shown twice — once as a launcher row
(`IsLauncher=true, IsWindow=false`) and once as its window row
(`IsWindow=true`) — while another launcher-only row disappears from
the visible model. The state heals on the next unrelated
TasksModel update (new/updated task).

## Environment

- libtaskmanager / plasma-workspace **6.6.6** (Ubuntu 24.04,
  libtaskmanager6 4:6.6.6-0ubuntu0.1~tux1)
- Plasma 6.6.6, KWin Wayland
- Also reproducible in principle against upstream master
  (`tasksmodel.cpp` move()/syncLaunchers(), taskfilterproxymodel.cpp
  acceptance conditions unchanged in structure).

## Minimal reproduction

1. Pin three launchers A, B, C (`setLauncherList`, `setSortMode(SortManual)`,
   `setSeparateLaunchers(false)`, `setLaunchInPlace(true)`,
   `setHideActivatedLaunchers(true)`, `setGroupMode(GroupApplications)`).
2. Start windows for A and C. Model shows: `W(A) L(B) W(C)`.
3. Call `move(windowRow(A), launcherRow(B))` then `syncLaunchers()`.
4. Observe: model shows `L(A) L(B) W(A) W(C)` — A twice, and with a
   larger launcher list a neighboring launcher row can vanish.

The same sequence in a real Plasma session shows the duplicate
persisting until the next window/task update.

## Evidence

- The only signal emitted by the move is
  `dataChanged(0 .. rowCount-1, QList{HasLauncher})` (from the
  `launcherListChanged` connection in `TasksModel::initLauncherTasksModel()`).
  No `rowsInserted`/`rowsRemoved`/`rowsMoved`/`layoutChanged` reaches
  the consumer.
- `TaskFilterProxyModel` re-evaluates `hideActivatedLaunchers`
  acceptance only on `rowsInserted`/`rowsRemoved` and
  `dataChanged` with empty roles / `AppId` / `LauncherUrlWithoutIcon` /
  `ScreenGeometry`. `TasksModel::move()` moves both the window row and
  its launcher row in `sortedPreFilterRows` and
  `TasksModel::syncLaunchers()` rewrites the launcher order via
  `LauncherTasksModel::setLauncherList()` (beginMoveRows) — none of
  which invalidate the filter.
- `TasksModel::Private::forceResort()` only toggles
  `dynamicSortFilter`; it does not re-run `filterAcceptsRow()`.

## Expected behavior

After `move()` + `syncLaunchers()`, the model must remain consistent:
each application appears exactly once (window row when running, launcher
row otherwise), and no launcher row is dropped.

## Workaround used by KDockW

After every `move()` + `syncLaunchers()` pair, call
`setHideActivatedLaunchers(false)` followed by
`setHideActivatedLaunchers(true)` to invalidate the filter through the
public API. The upstream fix should invalidate the filter inside
`move()`/`syncLaunchers()` themselves.

## Related

- KDE bug 444816, KDE bug 448912 (move() regression notes in
  `TasksModel::move()`).
- DND-ICON-REG-01 in KDockW (dock for KDE Plasma 6 on Wayland).
