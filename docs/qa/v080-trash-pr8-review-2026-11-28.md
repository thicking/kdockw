# KDockW v0.8.0 — PR #8 Trash widget review

Date: 2026-11-28
PR: <https://github.com/thicking/kdockw/pull/8>
Issue: <https://github.com/thicking/kdockw/issues/6>
Author: `svan71`
PR head: `f3432a54371aa95cfde45b569168381a3a4a9a84`
Target: `main`
Review base: `36e30d0` (`feat/v0.8.0-adaptive-dock-sizing`)
Review branch: `review/v080-trash-pr8`
Worktree: `/home/stout/Documents/vibecoding/kdockw/.agent-work/worktrees/trash-pr8-review`
Status: **review / Request Changes**; not merged, no GitHub comment published.

## Original commits

- `f3432a54371aa95cfde45b569168381a3a4a9a84` — `feat: add a built-in Trash widget`,
  authored by `svan71`. Cherry-picked as `0a57ed5` with the original author
  preserved.

Integration follow-up on the review branch:

- `79ba70c` — `test(trash): align magnification expectation with v0.8.0`
  (the contributor's test expected the old `allZoomLayoutSpecs` shape; see
  finding R2).

## Integration conflicts and resolutions

The PR was based on an older `main`. It was cherry-picked onto the current
v0.8.0 code rather than merged, so the original author and commit remain
intact.

Resolved additively:

- `CHANGELOG.md`: current Downloads entries plus the Trash entry.
- `docs/kde/README.md`: Downloads and Trash rows.
- `DockEntriesModel` and `DockEntry`: keep `DownloadsStack` and add `Trash`.
- `DockPresentationModel::allZoomLayoutSpecs`: keep the current
  `scalesWithIcon` role and add `trash` to `canMagnify`.
- `DockItem.qml`: keep Downloads and add Trash identity, icon, accessibility,
  click and focus handling.
- `main.qml`: keep Downloads routing and add Trash click/right-click/drop and
  widget-manager controls.
- `tests/qml/mocks/.../DockModel.qml` and Russian PO: keep both features.
- `tests/unit/test_dock_presentation_model.cpp`: include the Trash row in the
  existing magnification fixture and include it in `scalesWithIcon`.

The worktree's `website/*` LFS files appear as local modifications because the
Git LFS filter is unavailable in this worktree. They were not staged or
committed.

## Architecture comparison

Trash follows the existing built-in-widget descriptor path:

- `DockEntry::trash()` creates a `BuiltInWidget` with stable ID
  `widget:trash:<uuid>`, `widgetKind="trash"`, no URL, icon or explicit size.
- `DockEntriesModel` serializes it through the v5 codec and exposes
  `hasTrash()` plus `appendTrash()`. `appendTrash()` defaults to the `end`
  slot and refuses a second live append.
- `DockPresentationModel` merges it as a normal built-in row. `TrashState`
  is a single `DockModel` child, not one state object per row.
- `DockItem` draws `user-trash`/`user-trash-full`, opens `trash:/`, and routes
  the context menu to `DockContextMenu::showForTrash()`.
- The widget manager adds it through `Add Trash`, disables the add button
  after one instance, can move/hide/remove it, and keeps it out of the
  one-time seeds used by Media Player and Downloads Stack.
- No settings schema key is added. Empty/full artwork and the KDE theme icon
  are fixed; there is no per-widget custom icon setting.

This is structurally closer to Downloads Stack than to the older
Separator/Spacer path: it has a runtime state source and a dedicated context
menu. It is not seeded into existing configurations.

## Findings

### R1 — High — Trash disappears in Overflow Stack

Files and lines:

- `src/models/dockrowmodels.cpp:318-332`
- `src/qml/OverflowStackPopup.qml:183-194, 368-402`

`DockOverflowRowsModel::representsRow()` returns true for tasks, Folder
Stacks, Application Launcher and Media Player only. It never admits
`widgetKind == "trash"`. The Overflow popup also has no Trash activation,
display name or icon branch.

Reproduction: configure enough pinned entries to activate the Overflow Stack
with the Trash row in the hidden suffix. The Trash row disappears from the
dock, and the Overflow popup cannot show or activate it.

Expected: the hidden Trash row remains available in the Overflow Stack with
the full/empty icon, its own menu and click/activation behavior.

Actual: the row is omitted; no Trash action is available while it is in
overflow.

Recommended fix: admit Trash in `representsRow()` and add Trash handling to
`OverflowStackPopup` (display name, `user-trash`/`user-trash-full`, click and
context menu). Add a regression test with a hidden Trash row.

Merge blocker: **yes** for the agreed v0.8.0 integration scope.

### R2 — High — Trash does not magnify in the live dock

Files and lines:

- `src/models/dockpresentationmodel.cpp:369-393` (`zoomLayoutSpecs`, used by
  `main.qml:2678`)
- `src/models/dockpresentationmodel.cpp:405-427` (`allZoomLayoutSpecs`, used
  by `DockView` sizing)

The PR added `trash` to `canMagnify` only in `allZoomLayoutSpecs()`. The
per-row layout consumed by the live dock still uses:

```cpp
{ "canMagnify", !widget || launcher || downloads
    || (media && m_mediaPlayerDisplayMode == 0) }
```

Therefore a Trash row reports `canMagnify=false` during hover, even though it
is icon-sized and intended to magnify like an application.

Evidence: the integration test fails in both configurations:

- Production: `Application Launcher and compact media participate in dock
  magnification` at `tests/unit/test_dock_presentation_model.cpp:322`.
- Diagnostic: the same test fails at the same assertion.

Expected: `canMagnify=true` and `scalesWithIcon=true` for Trash.

Actual: `scalesWithIcon=true`, `canMagnify=false`; the live dock does not
magnify it.

Recommended fix: add `trash` to the `canMagnify` expression in
`zoomLayoutSpecs()` as well, and keep the current test expectation.

Merge blocker: **yes**.

### R3 — High/Medium — Drop accepts unsupported URLs and reports success before KIO completes

Files and lines:

- `src/models/trashstate.cpp:66-81`
- `src/qml/main.qml:3021-3030`

`TrashState::moveToTrash()` only filters `url.isValid()` and the `trash`
scheme. It accepts `applications:`, remote URLs, and other non-local schemes.
`processDrop()` then sets `drop.accepted = true` unconditionally and does not
observe the KIO job result.

A failed or ignored operation can therefore look accepted to the drag source.
This is a misleading success/failure contract and a file-safety concern.

Expected: only local file paths are offered to `DeleteOrTrashJob`; a job
failure is surfaced or at least not reported as an accepted operation.

Recommended fix: require `url.isLocalFile()` (and reject empty/invalid
paths) in `TrashState`, return a result or expose a job/error signal, and
accept the drop only for an actually started job. Add tests for
`applications:`, `trash:/`, remote URLs, and a failing KIO URL.

Merge blocker: **yes** for the destructive-action path; at minimum a
mandatory follow-up before merge.

### R4 — Medium — A crafted config can load more than one Trash widget

Files and lines:

- `src/models/dockentriesmodel.cpp:133-144`
- `src/models/dockentry.cpp:145-163`

`DockEntriesModel::setEntries()` deduplicates only by entry ID. Each valid
Trash descriptor has a unique UUID, so two Trash descriptors with different
IDs are both accepted on load. `appendTrash()` prevents a second live append,
but does not validate persisted input.

Expected: at most one `widgetKind="trash"` at any time, including after
loading a malformed or hand-edited configuration.

Recommended fix: reject or normalize duplicates in `setEntries()` /
`DockEntriesCodec`, and add a test that loads two Trash descriptors and keeps
one.

### R5 — Medium — KIO errors and empty-trash completion are not surfaced reliably

Files and lines:

- `src/models/trashstate.cpp:80-97`

`moveToTrash()` starts a job without connecting its result. `emptyTrash()`
shows a completion notification only on success, but no error notification or
UI delegate is explicitly attached. If KIO reports a permission/space/worker
failure, the dock can remain visually unchanged with no explanation.

Expected: user-visible failure reporting through KIO's UI delegate or a
notification; no false success.

Recommended fix: attach a UI delegate to both jobs, connect `result`, report
errors, and avoid duplicate empty jobs while one is running. Test the failure
path with a mock or an intentionally invalid local path.

### R6 — Medium/Low — Trash menu has no Remove From Dock or custom icon

File and line: `src/models/dockcontextmenu.cpp:238-258`.

The menu contains Open, Empty Trash and the dock submenu. Removing the widget
requires Manage Widgets. Empty/full artwork is fixed to the theme icons; there
is no per-widget custom icon.

This may be acceptable because the agreed scope only required theme icons and
the existing widget manager, but it is a UX decision for the owner. Do not add
new settings without approval.

### R7 — Low — State relies on `trashrc` watch only

Files and lines:

- `src/models/trashstate.cpp:27-56`

KDirWatch is correct for normal KIO writes and the contributor's test passes.
There is no refresh on dock visibility, resume from sleep, or a fallback for a
missed inotify event. Official KIO uses the same `trashrc` state, so this is a
robustness question rather than a proven defect. Do not add periodic polling
without evidence; a visibility/resume refresh would be cheaper.

### R8 — Low — Diagnostic trash store is intentionally isolated

The candidate's TrashState and KIO operations use the isolated diagnostic
environment. This is correct for isolation, but the owner will not see the
real system trash while testing the diagnostic candidate. A real-trash
acceptance run needs a profile that preserves the real `XDG_DATA_HOME` and
`XDG_CONFIG_HOME` for `trashrc`/KIO while keeping the dock configuration
separate. Do not remove general diagnostic isolation just to make the icon
match the real trash.

## KIO isolation and safety

Test setup: safe file under
`.agent-work/fixtures/trash-pr8-review/`, with the review profile's
`XDG_CONFIG_HOME` and `XDG_DATA_HOME`.

- `kioclient move <fixture> trash:/` placed the file in
  `diagnostics/v080-dev/launcher-state/runtime-data/Trash/files/` and wrote
  `[Status] Empty=false` to the profile `xdg-config/trashrc`.
- The real `~/.local/share/Trash` and `~/.config/trashrc` were not changed.
- The running candidate switched from `user-trash` to `user-trash-full`.
- Restoring the fixture through `trash:/0-...` restored it and the isolated
  `trashrc` returned to `Empty=true`; the candidate returned to the empty
  icon.
- Clicking Trash opened Dolphin's isolated empty Trash while the real trash was
  non-empty.
- The test fixture was restored. No real trash was emptied, and the Empty
  Trash confirmation was not confirmed.

The state path and KIO storage are consistent in the isolated profile. The
real user trash is not used by the diagnostic candidate.

## Tests

Review branch full runs:

- Production CTest: **279/280 passed**, one failure:
  `Application Launcher and compact media participate in dock magnification`
  (`test_dock_presentation_model.cpp:322`, Trash `canMagnify`).
- Diagnostic CTest: **283/284 passed**, the same failure.
- All other Trash unit, model, context-menu, QML and integration tests pass.
- The contributor's claimed baseline failures (four localisation tests and
  `kdockw_task_icons_tests`) were not reproduced on this machine; no test was
  weakened or removed.
- The integration-only test expectation change is `79ba70c`; the remaining
  failure is the product gap R2.

## Candidate

- Branch: `review/v080-trash-pr8`
- Worktree: `.agent-work/worktrees/trash-pr8-review`
- Binary: `.agent-work/worktrees/trash-pr8-review/build/v080-diagnostic-release/stage/bin/kdockw`
- Version: `0.8.0-dev`
- GNU Build ID: `3a4e2c56ed0a9de4fed9052c0129a2ac18152422`
- Profile: `trash-pr8-review`
- The profile contains one Trash widget, Downloads Stack, and the real XDG
  Downloads directory; the dock config is isolated.
- The candidate is running for owner inspection.

## Recommendation

**Request Changes.** The core widget builds, persists, switches empty/full
state, opens the isolated trash, accepts file/folder/desktop drops, and its
menu is correctly disabled when empty. However, R1 and R2 are concrete
v0.8.0 integration failures, and R3 is a safety/contract issue on a
destructive operation. Do not merge PR #8 or mark the Trash task `done` until
these are resolved and the owner accepts the behavior.
