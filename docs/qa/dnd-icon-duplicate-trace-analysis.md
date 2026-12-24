# DND-ICON-REG-01 — duplicate-row trace analysis (2026-12-24)

> **Correction (independent audit + implementation, 2026-12-24):** The root
> cause and proposed remedy below are superseded. The owner's drag was a
> pinned-to-pinned dock-entry drag with `SeparateLaunchers=true`, which
> reached `DockModel::moveDockEntry()` and called
> `TasksModel::setLauncherList()` directly rather than `TasksModel::move()` +
> `syncLaunchers()`. The pure launcher reorder inside
> `LauncherTasksModel::setLauncherList()` becomes `layoutChanged` through
> `TaskFilterProxyModel`; installed `TaskGroupingProxyModel` 6.6.6 ignores
> source layout changes, leaving the outer `TasksModel` hide-filter attached
> to old row slots. `syncLaunchers()` in 6.6.6 already calls
> `invalidateFilter()` after `setLauncherList()`, so
> `refreshActivatedLauncherFilter()` was an unnecessary and ineffective
> workaround and has been removed. `moveDockEntry()` now routes live pinned
> Task-entry reorders through `TasksModel::move()` + `syncLaunchers()`.
> See `docs/qa/kde-bug-report-tasksmodel-move-filter-draft.md` (upstream
> `ac7651caf5f1` fixes `TaskGroupingProxyModel` layout handling). The text
> below is retained as the historical trace analysis.

Session: `diagnostics/v081-dev/logs/kdockw.log`, lines 11399–26970,
profile `v081-trace`, candidate `ce631d9` (Build ID
`aca351f3e79210770e5438ed4f7c043065918cf1`), `--task-diagnostics`.
8 successful drags, all `sourceId=task:a5d5…` (Kate, pinned, running).

## Symptom in the trace (first drag, 76658.58)

Baseline rebuild (76651.393): Kate entry at dock 24, `taskIndex=23`,
`isLauncher=false, isWindow=true` — one TasksModel row.

After `drag drop Kate -> Proxy Reset` (`moveTask(23, 20)`), rebuild
(76658.584–76658.627): 33 -> 34 rows.

| Dock | Entry | taskIndex | IsLauncher | IsWindow |
|---|---|---|---|---|
| 21 | `task:a5d5…` (Kate) | 20 | **true** | false |
| 32 | `running:e0a7…` ("Добро пожаловать — Kate") | 23 | false | **true** |
| 24 | `task:13dd…` (LocalSend) | **-1** | — | — |

The same Kate window is present twice in TasksModel output (a launcher
row at 20 and a window row at 23, same decoration), and the LocalSend
launcher row is absent from TasksModel output. The presentation model
faithfully maps the first row to the pinned Kate entry and the second
to an unpinned running row. This is not a QML or presentation-model
invention: `[KDOCKW_DOCK_ROW]` reads `IsLauncher`/`IsWindow`/`taskIndex`
directly from TasksModel.

4 of 5 sampled drag rebuilds show both symptoms at once (duplicate
Kate + a `-1` pinned entry, LocalSend or AnyDesk). One drag settled
cleanly (single window row, no `-1`). The duplicate disappears on the
next TasksModel re-evaluation (next drag, or a later rebuild, e.g.
76668.957), matching the owner's observation.

The only TasksModel signal observed for every drag is
`tasks dataChanged rows= 0 - 28 roles= QList(268)` (`HasLauncher`) —
no `rowsMoved`, `rowsInserted`, `rowsRemoved`, or `layoutChanged`.

## Root cause

KDockW configures TasksModel with `GroupApplications`, `SortManual`,
`hideActivatedLaunchers=true`, `separateLaunchers=false`,
`launchInPlace=true` (`src/models/dockmodel.cpp:180-185`).

Upstream TasksModel keeps launcher rows (`LauncherTasksModel`) and
window rows (`WindowTasksModel`) as separate rows in one concatenated
source. Normally the filter proxy hides an activated launcher row when
a matching window row exists (`TaskFilterProxyModel::acceptsRow()`).
Grouping only merges window-with-window tasks, never launcher+window.

`TasksModel::move()` (upstream `libtaskmanager/tasksmodel.cpp`) for a
launcher-backed window row moves **both** the window row and its launcher
row in `sortedPreFilterRows`, then `DockModel::moveTask()` calls
`syncLaunchers()`, which rewrites the launcher order via
`LauncherTasksModel::setLauncherList()` (beginMoveRows on launcher
rows) and re-packs `sortedPreFilterRows`. The visible model is only
notified through `launcherListChanged` -> `dataChanged(..., HasLauncher)`.

The filter proxy re-evaluates `hideActivatedLaunchers` only on
`rowsInserted`, `rowsRemoved`, or `dataChanged` with empty roles /
`AppId` / `LauncherUrlWithoutIcon` / `ScreenGeometry`
(`TaskFilterProxyModel::setSourceModel()` connections). None of those
occur for a move. `forceResort()` only toggles `dynamicSortFilter`
(re-sort, no re-filter). The result is a stale filter mapping: the
previously hidden Kate launcher row becomes visible next to the window
row, while a displaced launcher row (LocalSend/AnyDesk) is no longer
matched by `desiredRows()` and falls into the leftover `-1` branch.

**This is a continuation of the previously observed transient state,
not an independent defect.** The earlier `-1` symptom and this duplicate
are two sides of the same stale TasksModel state after
`move()` + `syncLaunchers()`, produced by the same single
`HasLauncher` dataChanged and the same rebuild. The `ce631d9` fix
(notification + KService icon fallback) correctly treats the
presentation-level consequences; it cannot repair TasksModel-level
inconsistency.

## Proposed architectural solution (not implemented)

Force a filter re-evaluation after every `TasksModel::move()` +
`syncLaunchers()` pair in `DockModel` — in `moveTask()` and in
`reconcileTaskPartition()` (both call sites use the same pattern) —
via the public `setHideActivatedLaunchers(false)` /
`setHideActivatedLaunchers(true)` toggle, which calls
`invalidateFilter()` on each change. The acceptance check is
order-independent (it scans all concat rows for an `appsMatch`
window), so re-filtering restores the invariant "launcher row hidden
iff a matching window row exists" regardless of sort order. This is a
one-shot, move-triggered re-evaluation: no timers, no `modelReset`, no
periodic refresh, no icon-cache invalidation, no QML hiding.

Rejected alternatives:

- **Entries-model reorder + `setLauncherList()` only**: in
  `separateLaunchers=false` mode the visible order is governed by
  `sortedPreFilterRows`, which `setLauncherList()` does not move for
  window rows (`updateManualSortMap()` only places newly inserted
  rows). The visible window row would stay at its old position.
- **WinIdList de-duplication in `DockPresentationModel`**: hides the
  symptom in the presentation layer and risks suppressing legitimate
  second instances / grouped windows; the underlying TasksModel
  inconsistency (missing launcher rows) would remain.
- **QML suppression**: explicitly forbidden; delegates must reflect the model.

Upstream: `TasksModel::move()` / `syncLaunchers()` should invalidate the
filter proxy themselves. A KDE bug report is warranted regardless of
the KDockW-side workaround.

## Verification plan for the next step

1. Implement the re-filter helper at both `move()` call sites.
2. Unit test: `DockModel::moveTask` with a real `TasksModel` is not
   feasible offscreen (needs KWin window backend); cover the helper
   placement by code inspection and keep the existing presentation
   regression tests green.
3. Manual acceptance by the owner with `--task-diagnostics`: repeated
   drags of a pinned running app must not produce a duplicate row or a
   `-1` pinned entry; verify grouped windows, multiple instances of
   one app, different desktop files of one app, and unpinned task
   drags.
4. Do not declare DND-ICON-REG-01 fixed until manual acceptance passes.
