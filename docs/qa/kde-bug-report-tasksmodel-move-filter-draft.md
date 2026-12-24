# DRAFT — KDE bug report (not published)

**Product:** plasma-workspace (libtaskmanager)
**Component:** Task Manager / libtaskmanager
**Title:** TaskGroupingProxyModel ignores source layout changes: reordering launchers can leave TasksModel's hideActivatedLaunchers filter stale

## Summary

When launcher rows are reordered without removing or inserting rows,
`LauncherTasksModel::setLauncherList()` performs the reorder with
`beginMoveRows()`/`endMoveRows()` (`launchertasksmodel.cpp`). The move reaches
`QConcatenateTablesProxyModel`, is forwarded as `rowsMoved`, and
`TaskFilterProxyModel` (a `QSortFilterProxyModel`) converts the source
`rowsMoved` signal into `layoutAboutToBeChanged`/`layoutChanged`.

In plasma-workspace 6.6.6, `TaskGroupingProxyModel::setSourceModel()` connects
only `rowsInserted`, `rowsRemoved`, `modelAboutToBeReset`, `modelReset` and
`dataChanged` (`taskgroupingproxymodel.cpp`). It does not handle source layout
changes. The grouping model's `rowMap` stays unchanged and no signal is emitted
for the mapping change.

`TasksModel` is the outer `QSortFilterProxyModel` and implements
`hideActivatedLaunchers` in `TasksModel::filterAcceptsRow()`. Its accepted-row
cache remains attached to the old source row slots. After a pure launcher
reorder this can leave a previously hidden launcher slot visible with another
application's launcher data, while a launcher that should remain visible takes
a hidden slot and disappears. If the displaced application has its own window
row, the visible model contains both its window row and a duplicate launcher
row. The stale state persists until an unrelated task update re-evaluates the
filter (for example a new task insertion triggers `invalidateFilter()` through
`TaskGroupingProxyModel::rowsInserted`).

Upstream master already contains the fix:
[`ac7651caf5f1`](https://invent.kde.org/plasma/plasma-workspace/-/commit/ac7651caf5f1539b4ef80c10e13873fce96c4ed5)
("libtaskmanager: Handle sourceLayout changing"), which adds
`sourceLayoutAboutToBeChanged()` (`beginResetModel()`) and
`sourceLayoutChanged()` (`rebuildMap(); endResetModel()`) to
`TaskGroupingProxyModel`. The commit is not present in the installed 6.6.6
sources.

## Environment observed

- TUXEDO OS / Plasma 6.6.6, KWin Wayland
- `libtaskmanager6` / `plasma-workspace` `4:6.6.6-0ubuntu0.1~tux1`
- Reproduces with `TasksModel` configured as KDockW uses it:
  `SortManual`, `separateLaunchers=false`, `launchInPlace=true`,
  `hideActivatedLaunchers=true`, `GroupApplications`, `groupInline=false`.

## Minimal reproduction

Using the real installed proxy chain
(`ConcatenateTasksProxyModel -> TaskFilterProxyModel -> TaskGroupingProxyModel -> outer QSortFilterProxyModel` with the `TasksModel::filterAcceptsRow` hide-activated-launchers rule):

1. Start with launcher order `[Kate, Proxy Reset, AnyDesk, LocalSend, OpenCode]`
   and windows for Kate (two instances grouped) and OpenCode, plus an unpinned
   window. Visible rows are `[Kate group, OpenCode window, Unpinned window,
   Proxy Reset, AnyDesk, LocalSend]`.
2. Reorder the launcher model to `[Proxy Reset, AnyDesk, LocalSend, Kate,
   OpenCode]` using the same pure `beginMoveRows()` loop as
   `LauncherTasksModel::setLauncherList()`.
3. Before any filter invalidation, the outer model shows
   `[Kate group, OpenCode window, Unpinned window, AnyDesk, LocalSend, Kate
   launcher]`: Proxy Reset disappeared and Kate appears twice (group/window row
   and launcher row).
4. Calling the outer proxy's `invalidateFilter()` restores the invariant:
   `[Kate group, OpenCode window, Unpinned window, Proxy Reset, AnyDesk,
   LocalSend]`.

The standalone probe used for this reproduction is attached to the KDockW
investigation (uses the installed `TaskFilterProxyModel` and
`TaskGroupingProxyModel`; no session changes).

## Why `TasksModel::move() + syncLaunchers()` is not affected in the same way

`TasksModel::syncLaunchers()` calls `setLauncherList()` and then calls
`invalidateFilter()` followed by `forceResort()` (`tasksmodel.cpp`). That
re-evaluates the outer filter after the launcher reorder and hides the repaired
surface. A caller that only calls `TasksModel::setLauncherList()` directly for
a same-set reorder bypasses that re-evaluation; KDockW's pinned dock-entry drag
did exactly that before its workaround.

## Expected behavior

`TaskGroupingProxyModel` must handle source `layoutAboutToBeChanged` /
`layoutChanged` by rebuilding its mapping (as upstream `ac7651caf5f1` does),
so the outer `TasksModel` receives a consistent reset/layout notification and
never exposes duplicate launcher/window rows or drops a pinned launcher after
a pure launcher reorder.

## KDockW-side workaround currently used

KDockW routes pinned Task-entry reorders through
`TasksModel::move()` + `syncLaunchers()` and no longer calls
`TasksModel::setLauncherList()` directly on the live drag path. It preserves
the installed Plasma 6.6.6 behavior without patching system libraries, pending
an upstream/backported `TaskGroupingProxyModel` fix. The KDE report should be
filed against `TaskGroupingProxyModel` (not `move()`/`syncLaunchers()` filter
staleness and not `TaskFilterProxyModel` owning `hideActivatedLaunchers`).

## Related

- Upstream fix: `ac7651caf5f1539b4ef80c10e13873fce96c4ed5`
- KDE bug 444816, KDE bug 448912 (earlier `TasksModel::move()` regression
  notes, not the same issue).
- DND-ICON-REG-01 KDockW investigation (2026-12-24).
