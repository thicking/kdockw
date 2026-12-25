# DND-ICON-REG-01 — trace analysis of the owner's diagnostic run (2026-12-24)

> **Correction (independent audit + implementation, 2026-12-24):** The drag
> in this trace used `DockModel::moveDockEntry()` with `SeparateLaunchers=true`
> (pinned-to-pinned path), not `moveTask()`. The persistent duplicate came
> from `TasksModel::setLauncherList()` leaving `TaskGroupingProxyModel`
> 6.6.6's silent row map and the outer hide-filter stale, not from
> `move() + syncLaunchers()`. The full root cause is recorded in
> `docs/qa/kde-bug-report-tasksmodel-move-filter-draft.md`; the text below is
> retained as the historical trace analysis of the presentation notifications.

Session: `diagnostics/v081-dev/logs/kdockw.log`, profile `v081-trace`,
candidate Build ID `ecdc7b226b39af571ba538c451a1fd1dc5d27b1a` (commit
`5f60122`). 614 `[KDOCKW_ICON_REORDER]` lines. Ordering below uses the
wall-clock `[ ... ]` log prefix only: the C++ and QML monotonic clocks
(`iconReorderNowMs()` vs `DockView::monotonicNowMs()`) are separate
`QElapsedTimer`s with different start times (~177 ms offset), so `t=`
values are not comparable across C++/QML boundaries.

## Verdict on the previous hypothesis: REJECTED

Previous hypothesis: during reorder `iconName()` transiently returns
empty, the `iconCacheVersion` bump is held during drag, and no pending
`iconReady` re-evaluates the source until a later global bump.

All three elements are contradicted by the trace:

| Claim | Evidence |
|---|---|
| `iconName()` returns empty transiently | `iconName EMPTY`: **0** occurrences in the whole session. `iconRevision NULL`: **0**. The only empty QML sources came from `taskIndex=-1` rows, where `DockModel::iconName(-1)` returns `{}` via the invalid-index guard (no trace by design). |
| Bump held during drag, released later | `iconRefreshHold -> true` at 73686.931, `-> false` at 73688.309 with `pending= false` in both. `setIconRefreshHold(false)` correctly did nothing because nothing was pending. |
| Recovery via `iconReady` -> `iconCacheVersion` bump | `iconReady`: **1** (startup only, 73670.979). `iconCacheVersion ->`: **1** (startup only). `requestImage miss` / `publishRenderedImage`: **1 each** (startup only). `iconCacheVersion` stayed at 1 for the entire session; `TaskIconProvider` never re-rendered. |

## Timeline (wall clock)

| Time | Event |
|---|---|
| 73686.931 | `iconRefreshHold -> true` (drag begins) |
| 73686.944 | `tasks dataChanged rows= 3-3 roles= QList(272)` (`IsActive`) |
| 73688.307 | `tasks dataChanged rows= 0-28 roles= QList(268)` (`HasLauncher`) — the only TasksModel signal of the move. **No `rowsMoved`, no `layoutChanged` anywhere in the session.** |
| 73688.308 | `drag drop sourceId=task:a5d5… (Kate) targetId=task:13dd… (LocalSend) moved=true` |
| 73688.309 | `iconRefreshHold -> false pending= false`, `iconCacheVersion= 1` |
| 73688.311 | `presentation rebuild start desiredRows= 34 currentRows= 33` |
| 73688.315–73688.343 | Delegates re-evaluate **mid-rebuild** (structural signals): `daa087` (Proxy Reset) first `taskIndex=-1 source= status=0` (placeholder state), then `taskIndex=21 source=image://icon/com.anydesk.Anydesk` (wrong row). Other delegates show the same transient wrong-then-correct pattern and end correct. |
| 73688.346 | `presentation rebuild end rows= 34`. Final `[KDOCKW_DOCK_ROW]`: `daa087 taskIndex=-1` (no TasksModel row matched), duplicate `running:… Kate` row at taskIndex 23. |
| 73688.35–73693.0 | Only `tasks dataChanged` roles 272 (`IsActive`) and 296 (`StackingOrder`). No rebuild, no `dockItem` source/status event. The `daa087` delegate keeps the AnyDesk icon for **4.714 s**. |
| 73693.008 | Rebuild (structural, 34 -> 33 rows). `daa087` still `taskIndex=-1`. |
| 73693.029 | `tasks dataChanged` with empty roles (`QList()`, all roles) -> `scheduleRebuild()`; during the rebuild `daa087 taskIndex=20 source=image://icon/proxy status= 0 -> 1`. **Recovery.** |
| 73693.053–73693.054 | Transient `c7c56` (Obsidian) `taskIndex=28 source= status=0`, then correct `obsidian` — a mid-rebuild artifact, not persistent. |

## What restores the icons, and why it is absent after a reorder

The only thing that restores the affected delegate is a subsequent
`DockPresentationModel::rebuild()` that recomputes `desiredRows()` after
TasksModel again represents the proxy-reset launcher row (taskIndex 20)
and re-evaluates the delegate. A rebuild is triggered synchronously by
structural TaskManager signals (`rowsInserted`/`rowsRemoved`/
`rowsMoved`/`layoutChanged`/`modelReset`) or by a queued
`scheduleRebuild()` from `forwardTaskDataChanged()` when the incoming
roles are empty or include `LauncherUrlWithoutIcon`/`AppId`/
`IsLauncher`/`IsWindow`/`IsGroupParent`. The drag itself produces only
`dataChanged` with role `HasLauncher` (268), which forwards a narrow
notification and schedules no rebuild; the drag's rebuild already ran
while TasksModel was in its transient state (proxy row absent, duplicate
Kate window row present) and therefore baked `taskIndex=-1` into the
presentation model. Subsequent `IsActive`/`StackingOrder` data changes
cannot help: `forwardTaskDataChanged()` maps task rows through
`rowForTaskIndex()`, which never matches a `-1` row, and the forwarded
roles do not include the `model.display`/`model.decoration` roles the
QML `source` binding depends on.

## Root cause (two parts)

1. **Transient TasksModel state after `TasksModel::move()`** (upstream
   behaviour, observed, not fixed here): moving the running pinned Kate
   window (20 -> 23) left TasksModel without any row matching
   `applications:proxy-reset.desktop` and with a duplicate Kate window
   row; the proxy row reappeared only on the next structural
   re-evaluation. `desiredRows()` therefore put Proxy Reset into the
   launcher-only leftover branch with `taskIndex=-1`.

2. **KDockW persistence bug (the fixable part)**: `rebuild()` pre-refreshes
   surviving rows silently before emitting structural signals, so QML
   delegates re-evaluate mid-rebuild from intermediate `taskIndex`
   values and can end on a wrong one (here: AnyDesk). The final
   notification loop (`if (m_rows[row] != desired) Q_EMIT dataChanged`)
   then emits **nothing** for surviving rows — pre-refresh already made
   them equal — so the delegate never gets a corrective notification
   and keeps the last intermediate source until an unrelated rebuild.

## Note on the letter placeholder

The trace does **not** show a persistent letter placeholder. Placeholder
visibility requires `Image.status != Ready`; the only such states in
the session are the transient empty-source evaluations at 73688.315
(`daa087`, would show `P` from `proxy-reset`) and 73693.053 (`c7c56`,
would show `O`, for ~1 ms). The persistent defect proven in this session
is the wrong (AnyDesk duplicate) icon on the Proxy Reset entry. A
persistent `O` seen by the owner was not captured in this run.

## Proposed minimal fix (not applied)

In `DockPresentationModel::rebuild()`, notify every row after the
structural phase unconditionally — e.g. drop the
`if (m_rows[row] != desired)` guard and `Q_EMIT dataChanged(index(row, 0),
index(row, 0))` for all rows (or for all rows touched by pre-refresh /
move / insert / remove). One `dataChanged` per rebuild row forces QML
delegates to re-evaluate `source` from the final, identity-consistent
model state. Rebuilds are event-driven (drag, insert/remove), not
per-frame, so the cost is negligible. Do not change `moveTask()` /
`syncLaunchers()` semantics in the same change.

Regression test idea: extend the `MovableTasksModel` fixture to cover a
rebuild where a surviving row's `taskIndex` changes (e.g. to `-1` and
back) and assert that `dataChanged` is emitted for that row during the
rebuild even when the pre-refresh already applied the desired field.

## 2026-12-25 — owner acceptance trace on candidate `baea416`

Session `diagnostics/v081-dev/logs/kdockw.log`, lines 34813–40588, profile
`v081-trace`, GNU Build ID `613f505985d667522df4794cad466605f347a118`.
The two logged drags (`Kate -> OpenCode`, then `Kate -> AnyDesk`) each run
`moveDockEntry request` with `taskOrderChanged=true`, one
`tasks rowsMoved`, two `tasks layoutChanged`, and one
`dataChanged rows=0-28 roles=QList(268)`; `tasks modelReset` is absent and
`moveDockEntry applied` reports `path=moveSyncLaunchers`, `entries=33`,
`taskRows=29`.

Every stable rebuild after a move has 33/33 presentation rows and 28 pinned
Task rows with valid, unique `taskIndex`, matching launcher URLs, and
non-empty icons; the unpinned Spectacle row remains. TaskManager snapshots
remain `rows=29 windows=9 launchers=20` with no duplicate root application
rows. Transient intermediate rebuilds inside the synchronous move show one
pinned row with `taskIndex=-1` (Proxy Reset at `138215.315`, LocalSend at
`138219.704`); the following clean rebuilds (`138215.320`–`138215.325`,
`138219.708`–`138219.714`) restore the invariant, and the owner confirmed no
visible flicker, wrong icon, duplicate, placeholder or delay. `iconName
EMPTY` and `iconRevision NULL` are both 0 in the session. Full analyzer
evidence: `.agent-work/sessions/dnd-icon-reg-01-acceptance-2026-12-25/`.
