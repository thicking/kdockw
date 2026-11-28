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
Status: **review / hardening complete**; owner final acceptance pending. PR #8 remains open and unmodified on GitHub.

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


---

## Hardening follow-up — 2026-11-28

Owner decision: keep the contributor's accepted widget design and behavior, do
not send the PR back for changes, and perform the integration and reliability
work locally. The review branch now contains the original author commit plus
separate hardening commits. PR #8 and Issue #6 were not modified.

### Commits

Contributor and original integration:

- `f3432a54371aa95cfde45b569168381a3a4a9a84` — original PR #8 commit by
  `svan71`.
- `0a57ed5` — cherry-pick of `f3432a5` with the author preserved.
- `79ba70c` — integration test expectation for v0.8.0 `scalesWithIcon`.
- `248a69d` — initial independent review report.

Local hardening commits:

- `f3fef24` — Overflow Stack and magnification integration.
- `f868b4f` — drop validation and KIO operation hardening.
- `ee32b6e` — single-Trash configuration normalization.
- This documentation commit records the final status, evidence and candidate.

### Final finding status

| ID | Severity | Status | Resolution |
|---|---|---|---|
| R1 | High | **Fixed** | Trash is admitted to the Overflow hidden-suffix model and rendered with its live icon, activation and menu. |
| R2 | High | **Fixed** | `zoomLayoutSpecs()` now marks Trash as magnifiable, matching `allZoomLayoutSpecs()` and the effective icon size. |
| R3 | High/Medium | **Fixed** | Only local user files, directories, symlinks and non-installed `.desktop` files are accepted; application-menu, installed-entry, remote, virtual and mixed requests are rejected before KIO starts. |
| R4 | Medium | **Fixed** | Loading keeps the first valid Trash descriptor and ignores later UUIDs while preserving its ID and slot. |
| R5 | Medium | **Fixed** | KIO results refresh state, duplicate Empty Trash jobs are suppressed, and success is reported only after a successful result; errors and cancellation use KIO's standard UI. |
| R6 | Medium/Low | **Accepted UX** | No new settings page, custom icons, menu items or widget-manager changes. Native dock menu and Manage Widgets remain unchanged. |
| R7 | Low | **Not reproduced / no change** | `KDirWatch` follows normal rewrites and atomic `trashrc` replacement. No polling was added; sleep/re-show was not reproduced. |
| R8 | Low | **Not a defect** | The diagnostic candidate keeps an isolated Trash store and profile `trashrc`; the real user trash remains untouched. |

### R1 — Overflow Stack

Files:

- `src/models/dockrowmodels.cpp:318-335` — `representsRow()` admits
  `widgetKind="trash"`.
- `src/qml/OverflowStackPopup.qml:195-199` — left click opens `trash:/`.
- `src/qml/OverflowStackPopup.qml:216-222` — right click opens the Trash menu.
- `src/qml/OverflowStackPopup.qml:235-276` — in-scene QML menu with Open,
  Empty Trash and the KDockW submenu.
- `src/models/dockcontextmenu.cpp:267-285` — request wrappers that emit the
  same Manage Widgets, Settings, About and Quit commands for the QML menu.
- `src/qml/OverflowStackPopup.qml:424-473` — live `user-trash` /
  `user-trash-full` icon and localised display name.

A native `QMenu` opened from the overflow surface was visible but off-screen or
stacked below the popup on Wayland; the popup surface reports an unreliable
cursor position while closing. The overflow Trash menu therefore uses an
in-scene `QQC2.Menu`. The native dock-icon menu is unchanged.

Regression coverage:

- `tests/unit/test_dock_presentation_model.cpp` — hidden suffix contains one
  Trash with its real entry ID, the full row restores the same identity, and
  separators/spacers stay out.
- `tests/qml/tst_overflow_stack.qml` — live empty/full icon, menu items,
  disabled/enabled Empty Trash, Open activation and menu visibility.

### R2 — Magnification

File: `src/models/dockpresentationmodel.cpp:369-394`. Trash is included in
`canMagnify` in the live `zoomLayoutSpecs()`, matching `allZoomLayoutSpecs()`.
The existing magnification test now verifies both lists, `scalesWithIcon`,
size equality and Trash magnifiability. Live hover on the final candidate shows
the Trash icon growing and returning to rest.

### R3 — Safe drops

Files:

- `src/models/trashstate.cpp:33-114` — validation helpers.
- `src/models/trashstate.cpp:134-161` — `canTrashUrls()` and
  `moveToTrash()` returning whether a job started.
- `src/qml/main.qml:3025-3039` — the drop is accepted only when the backend
  returns true; a rejected request does not fall through to launcher or Folder
  Stack handling.

Accepted: local files, directories, symlinks (including broken symlinks) and
user `.desktop` files outside application directories.

Rejected: non-`file:` schemes (`applications:`, `trash:`, remote and virtual
URLs), `file://host/...`, missing paths, `.desktop` files under any
`QStandardPaths::ApplicationsLocation` directory (system, user, Flatpak), and
paths inside the home Trash directory. A multi-file drop is all-or-nothing.

QML rejects Plasma task-manager drags before calling the backend. Application
menu drags carry `applications:` or a system `.desktop` path and are rejected
by the backend even if the MIME format differs.

Asynchronous contract: `moveToTrash()` returns true after validation and job
start; KIO confirmation, cancellation and completion remain asynchronous. A
cancelled or failed job is not a success notification, and the GUI never blocks
on KIO.

### R4 — Duplicate configuration

File: `src/models/dockentriesmodel.cpp:133-156`. `setEntries()` tracks a local
`hasTrash` flag, keeps the first valid Trash descriptor and skips later ones.
The saved ID and slot are preserved, and other entries are untouched.

This mirrors the existing singleton append guards. The same loader-level gap
exists for Application Launcher, Media Player and Downloads Stack duplicates;
it is recorded as separate pre-existing debt, not expanded into this task.

Regression coverage: `tests/unit/test_dock_entries_model.cpp` loads two Trash
descriptors with distinct UUIDs and verifies one row, the first ID/slot and no
second presentation row.

### R5 — KIO reliability

File: `src/models/trashstate.cpp:163-191`.

- Move jobs refresh state on `KJob::result`; no global lock is introduced.
- `emptyTrash()` keeps a `QPointer<KJob>`, ignores a second request while the
  first is running, refreshes state on completion, and emits
  `Trash: emptied` only on `KJob::NoError`.
- Cancellation and failures are left to KIO's standard `DefaultConfirmation`
  and UI delegate; no duplicate success or custom error dialog is added.
- `open()` keeps the existing `OpenUrlJob` UI delegate and job lifetime.

Undo support remains in `DeleteOrTrashJob`. The confirmation policy remains
`DefaultConfirmation`; system KDE settings were not changed.

### R7 — State freshness

`KDirWatch` already receives `deleted` and `created` for atomic replacement.
A new regression test replaces `trashrc` through `QSaveFile` and verifies the
state changes without a manual refresh. Normal KIO rewrites, Dolphin moves and
restores were exercised live. Sleep/resume and dock re-show were not
reproduced as a failure, so no polling or additional refresh path was added.

### Tests

Final review-branch runs after the hardening and QML menu changes:

- Production CTest: **284/284 passed**.
- Diagnostic CTest: **288/288 passed**.
- All Trash unit/model/QML/overflow tests pass; no tests were weakened,
  skipped or removed.
- Russian catalog builds and is staged; the overflow menu uses the translated
  `Открыть`, `Очистить корзину`, `Управление виджетами…`, `Параметры…` and
  `Выйти из KDockW` strings.
- `git diff --check` passes.
- `scripts/check_docs_seo.py` passes.

### Live verification

Environment: TUXEDO OS, KDE Plasma 6.6.6, Qt 6.10.2, KDE Frameworks 6.24,
Wayland.

| Check | Result |
|---|---|
| Add via Manage Widgets | Covered by the owner's PR #8 acceptance and `test_widgetManagerAddsOneTrashWidget`; not repeated in the final live pass. |
| Empty icon | Verified live. |
| Full icon after file/folder move | Verified live with isolated `kioclient` moves. |
| Open Trash | Verified live; Dolphin opened the isolated empty Trash while the real Trash was non-empty. |
| Dock context menu | Verified live: Open, disabled/enabled Empty Trash and KDockW submenu. |
| Empty Trash | Verified live on the isolated Trash from the dock menu; icon returned to empty and the KIO success path ran. |
| Cancel Empty Trash | Verified live: the fixture and full icon remained. |
| Magnification | Verified live with hover/rest screenshots. |
| Adaptive sizing / overflow | Verified live at 72 px with ten fixed spacers: icons shrank, the ellipsis appeared and Trash moved to the hidden suffix. |
| Trash in Overflow | Verified live: the popup showed one Trash tile with the live icon. |
| Open from Overflow | Verified live: the Trash tile opened the isolated Dolphin Trash. |
| Overflow context menu | Verified live: in-scene menu showed Open, Empty Trash and KDockW; Empty Trash triggered the KIO confirmation. |
| Return to main area | Verified by restarting the normal profile; the same Trash entry ID remained visible. |
| Remove and re-add | QML widget-manager test covers add/limit; not repeated live. |
| Persistence after restart | Normal profile `kdockwrc` SHA-256 was unchanged across restarts; one Trash with the same ID and `end` slot remained. |
| Neighbour icons | No substitution or duplicate appeared in the normal and overflow screenshots. |

The overflow profile was a copy with ten 512 px spacers added only to force a
real hidden suffix. The normal profile was not rewritten.

### Candidate

- Branch: `review/v080-trash-pr8`
- Worktree: `.agent-work/worktrees/trash-pr8-review`
- Version: `0.8.0-dev`
- Stage/running binary:
  `.agent-work/worktrees/trash-pr8-review/build/v080-diagnostic-release/stage/bin/kdockw`
- GNU Build ID: `4548463353ef583de798621dec726be1c82ea5fc`
- Profile: `trash-pr8-review`; isolated `XDG_CONFIG_HOME`, `XDG_DATA_HOME` and
  `XDG_CACHE_HOME`.
- The stage and running executable are byte-identical; the source build has the
  same Build ID but a different install RPATH.
- The candidate is running for final owner acceptance.
- Stop and restore: `tools/kdockw-v080-dev-stop-and-restore` from the worktree.

### Isolation evidence

- Isolated Trash: `diagnostics/v080-dev/launcher-state/runtime-data/Trash`.
- Profile `trashrc`: `[Status] Empty=true`.
- Real `~/.local/share/Trash/files` still contains the owner's two pre-existing
  items; it was never emptied or modified.
- Test fixtures were restored or removed from the isolated Trash. No real
  document, desktop file or trash entry was touched.

### Remaining limitations

- KIO's native confirmation dialog is a QWidget surface; automated pointer
  clicks on it are less reliable than keyboard activation. The live cancel and
  successful-empty paths were verified, but the final owner check should use
  the real UI.
- Automated tests cover validation, the QML acceptance contract, duplicate
  configuration, overflow presentation and state watching. They do not
  simulate a KIO worker failure or a real external file-manager drag.
- Application Launcher, Media Player and Downloads Stack have the same
  loader-level duplicate gap as R4; they are intentionally out of scope.
- The diagnostic profile's isolated Trash can diverge from a copied profile's
  `trashrc` because `trashrc` lives per `XDG_CONFIG_HOME` while the Trash store
  lives in `XDG_DATA_HOME`. This is a test-profile artifact, not a normal
  single-profile setup.
- The overflow Trash menu is a QML menu for Wayland stacking reliability; the
  dock icon continues to use the native menu. Both expose the same actions.

### Integration plan

1. Keep PR #8 open and unmodified.
2. Merge the current development branch into `review/v080-trash-pr8` (do not
   rebase or squash) so the main-branch docs and the original author commit
   coexist.
3. After owner acceptance, create an integration PR from the review branch to
   `feat/v0.8.0-adaptive-dock-sizing`. The PR body must credit `svan71`, link
   PR #8 and Issue #6, list the hardening commits and state that the original
   commit is preserved.
4. Merge the integration PR; close PR #8 as superseded with a thank-you note,
   or leave it open only if the owner prefers a different GitHub workflow.
   Do not push to the contributor's branch and do not force-push history.
   The original commit body contains `Closes #6`; merging to the default branch
   may auto-close Issue #6. If the owner wants the issue kept open until the
   release, adjust the integration PR text or reopen the issue after merge.
5. Re-run the release gates from `docs/releasing/` before the v0.8.0 release.


## Recommendation

**Request Changes.** The core widget builds, persists, switches empty/full
state, opens the isolated trash, accepts file/folder/desktop drops, and its
menu is correctly disabled when empty. However, R1 and R2 are concrete
v0.8.0 integration failures, and R3 is a safety/contract issue on a
destructive operation. Do not merge PR #8 or mark the Trash task `done` until
these are resolved and the owner accepts the behavior.
