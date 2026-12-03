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
Status: **owner accepted 8/8; R5 fixed and independently re-tested**; final
owner confirmation and integration are pending. PR #8 remains open and
unmodified on GitHub.

> [!NOTE]
> Artifact retention update — 2026-12-03: the `trash-pr8-review` worktree build
> paths recorded below were removed during the repository artifact cleanup as
> reproducible build outputs. The `review/v080-trash-pr8` checkout remains at
> `edc2fbe`, and the recorded GNU Build IDs and test results are unchanged.
> Rebuild a diagnostic candidate before repeating the checks:
>
> ```sh
> cmake -S . -B build/v080-diagnostic-release \
>   -DCMAKE_BUILD_TYPE=Release -DKDOCKW_DIAGNOSTIC_BUILD=ON -DBUILD_TESTING=ON \
>   -DCMAKE_INSTALL_PREFIX="$PWD/build/v080-diagnostic-release/stage" \
>   -DCatch2_DIR="$PWD/../../../build/_deps/catch2-prefix/lib/cmake/Catch2"
> cmake --build build/v080-diagnostic-release --parallel
> cmake --install build/v080-diagnostic-release
> ```
>
> The rebuilt binary will have a different GNU Build ID unless the source and
> toolchain are identical; compare the test result, not the path.

## Owner acceptance — 2026-11-29

The owner completed the final manual Trash acceptance with **8/8 PASS** and
accepted the interface, connection logic and functionality. Accepted build:

- Version: `0.8.0-dev`
- GNU Build ID: `4548463353ef583de798621dec726be1c82ea5fc`
- Production CTest: **284/284**
- Diagnostic CTest: **288/288**

After the R5 fix the candidate was rebuilt as `0.8.0-dev`, GNU Build ID
`e4960fb5d47e466e7924c1740b8703120c6ed519` after the busy-state message box
was added. Production **284/284** and Diagnostic **288/288**. The owner's
8/8 acceptance applies to the UI/behavior; final confirmation of this rebuilt
error-path binary is pending.

## Independent review — 2026-11-29

Initial result: **Request Changes** for one confirmed Medium defect (R5).
R5 was fixed in `4117d2a` and re-tested; the current result is **PASS** for the
code in the review branch. Final owner acceptance of the rebuilt candidate is
still required.

- Reviewed the original `f3432a5` diff and every follow-up commit against the
  actual source, not only the previous report.
- PR #8 is still open at `f3432a54371aa95cfde45b569168381a3a4a9a84`; its base
  is `main` at `e33f7ca8ef7da693566aa218c61166eb81cac9a6`, and GitHub reports
  it `MERGEABLE` / `CLEAN`.
- Independently re-ran the full suites: Production **284/284**, Diagnostic
  **288/288**.
- R1–R8 remain as recorded below; no new functional defect was found.
- **R5 defect (Medium, fixed in `4117d2a`, `b630a0f` and `ee392c1`): KIO errors were silent.**
  `DeleteOrTrashJob` installs a plain `KJobUiDelegate(AutoErrorHandlingEnabled)`
  when no delegate is supplied. Its `showErrorMessage()` in KCoreAddons 6.24
  only executes `qWarning() << job->errorString()`; it does **not** open a
  dialog. A local probe using the real `TrashState` and an access-denied source
  confirmed that the failure was logged but no error UI appeared before the
  fix.
- The fix connects each job's `result` signal and shows the standard KDE
  `KMessageBox` for real failures, skipping `ERR_USER_CANCELED` and
  `KilledJobError`. The busy guard uses a standard KDE information
  dialog; `ee392c1` replaced an app-specific notification event that was not
  present in the shared plasma_workspace configuration. A failing-move probe after the fix showed exactly one
  visible `QDialog` titled "Trash". A failing-empty probe using an isolated
  read-only bind mount in a user/mount namespace also showed exactly one
  visible dialog; no sudo and no real trash were used. Cancellation produces
  no dialog and no success notification.
- The full test suites do not cover this failure UI; the real-`TrashState`
  probe is the direct evidence (
  `.agent-work/tmp/trashstate-probe/move.log`,
  `trashstate-move-error-final.png`).
- Former documentation drift was corrected: `docs/kde/trash.md` and
  `docs/architecture/built-in-dock-widgets.md` now describe the validated drop
  rules, the native dock menu, the Overflow QML menu, error reporting, the
  asynchronous contract and the one-instance rule.
- `git diff --check`, `scripts/check_docs_seo.py`, RU catalog generation,
  `msgfmt`, PM Compass validation and Obsidian schema lint pass.
- Worktree LFS state: `git lfs` is not on `PATH`, although the configured
  absolute LFS helper exists. The seven `website/*.png|ico` files are committed
  as binary blobs in the index despite the LFS attributes. After the worktree
  checkout changed their mtimes, `git status` runs the LFS clean filter, gets a
  pointer hash and reports a false modification; `git hash-object --no-filters`
  matches the index. They are not part of any commit and must not be staged.
- `clang-format` is not installed; formatting was checked manually only. This
  remains **NOT VERIFIED** by the project tool.
- Non-blocking documentation drift: `docs/kde/trash.md` and
  `docs/architecture/built-in-dock-widgets.md` still describe all dropped
  files/folders/`.desktop` files broadly and the native menu only. The
  hardened validation and the overflow QML menu are documented in
  `docs/kde/drag-and-drop.md` and this report, but those two files should be
  refreshed separately.
- Low observation: `file:relative` URLs can pass validation if they resolve
  relative to the dock process, then KIO resolves them in the worker context.
  External drag sources use absolute URLs and no data loss was observed; an
  explicit absolute-path check would be a small future hardening.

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

The worktree's `website/*` assets appear as local modifications because the
index stores binary blobs despite the LFS attributes and the LFS clean filter
runs after checkout. They were not staged or committed.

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
  (removed during the 2026-12-03 artifact cleanup; see the retention note above)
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
| R5 | Medium | **Fixed** | Result refresh, duplicate-empty suppression, visible KDE error reporting, success only on an actually empty state, and a move/empty concurrency guard are implemented and probed. |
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

Files: `src/models/trashstate.cpp:139-218`.

- Move jobs are tracked in `m_moveJobs`; `emptyTrash()` refuses to start while
  any move is active, and `moveToTrash()` refuses while an empty job is active.
  A non-blocking `Trash: busy` notification explains the wait. Independent
  move jobs are still allowed to run in parallel.
- `emptyTrash()` keeps a `QPointer<KJob>`, ignores a second request while the
  first is running, refreshes state on completion, and emits
  `Trash: emptied` only on `KJob::NoError` **and** a refreshed empty state.
- Real failures are reported with `KMessageBox::error`; cancellation
  (`ERR_USER_CANCELED`) and `KilledJobError` are silent. No false success is
  sent.
- `open()` keeps the existing `OpenUrlJob` UI delegate and job lifetime.

Undo support remains in `DeleteOrTrashJob`. The confirmation policy remains
`DefaultConfirmation`; system KDE settings were not changed. The KIO trash
protocol permits two worker instances (`maxInstances: 2`), so the move/empty
guard avoids relying on unspecified cross-worker ordering.

### R7 — State freshness

`KDirWatch` already receives `deleted` and `created` for atomic replacement.
A new regression test replaces `trashrc` through `QSaveFile` and verifies the
state changes without a manual refresh. Normal KIO rewrites, Dolphin moves and
restores were exercised live. Sleep/resume and dock re-show were not
reproduced as a failure, so no polling or additional refresh path was added.

### R5 probe evidence — 2026-11-29

The probe compiles and uses the real `src/models/trashstate.cpp` (not a mock):

- **Before fix:** `kio-error-probe` with an access-denied source logged
  `Доступ … запрещён` and showed no dialog (`kio-error-probe4.png`).
- **After fix, failing move:** `trashstate_probe move` returned true, logged the
  KIO failure, and showed exactly one visible `QDialog` titled «Trash»;
  `DIALOGS 1` (`trashstate-move-error-final.png`, `move-final.log`).
- **Successful move:** `trashstate_probe move-ok` returned true, produced no
  dialog and placed the file in the isolated Trash (`move-ok.log`).
- **Successful empty:** `trashstate_probe empty-live` removed the fixture and
  sent the success path with no error dialog (`empty-live-final.log`).
- **Failing empty:** a private user/mount namespace bind-mounted an isolated
  Trash read-only. `trashstate_probe empty-existing` failed to delete the
  fixture and showed exactly one visible `QDialog` titled «Trash»
  (`trashstate-empty-error-ro.png`, `empty-ro.log`). No sudo and no real trash
  were used. This verifies the shared empty result handler directly.
- **Cancellation:** the earlier live dock-menu cancel kept the fixture and
  full icon; the new handler explicitly skips `ERR_USER_CANCELED`.
- **Concurrency:** KIO `trash.json` has `maxInstances: 2`; the widget now
  blocks empty while move jobs are active and blocks moves while an empty job
  is active. A probe during a failing empty returned false for the move and
  invoked the busy-message path; the empty failure dialog was the visible top
  dialog, so the busy dialog itself was not separately captured. `ee392c1`
  uses a standard KDE information message box instead of an app-specific
  notification event. Calling Empty Trash twice produced exactly one error
  dialog. Independent moves remain parallel. No data loss was reproduced.
- **Relative URL:** `tests/unit/test_trash_state.cpp` rejects
  `file:relative` even when the file exists relative to CWD; absolute local
  paths still pass.

### Tests

Final review-branch runs after the hardening and QML menu changes:

- Production CTest: **284/284 passed**.
- Diagnostic CTest: **288/288 passed** on the clean rerun.
- The first diagnostic full run after the fix had one unrelated failure,
  `kdockw_update_checker_launcher_tests`, with an environment mismatch
  (`KDOCKW_DIAGNOSTIC_CONFIG`, `KDOCKW_DIAGNOSTIC_RELEASE_MOCK`,
  `XDG_DATA_DIRS`, `XDG_RUNTIME_DIR`). The test passed in isolation and the
  complete diagnostic rerun passed 288/288. This is recorded as test
  instability, not a product pass.
- All Trash unit/model/QML/overflow tests pass; no tests were weakened,
  skipped or removed.
- Logs: `ctest-prod-final3.log` (284/284), `ctest-diag-final3.log` (288/288);
  earlier post-fix run `ctest-diag-r5fix.log` (287/288 with the isolated
  launcher flake) and `ctest-diag-r5fix-rerun.log` (288/288).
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
  (removed during the 2026-12-03 artifact cleanup; see the retention note above)
- GNU Build ID: `e4960fb5d47e466e7924c1740b8703120c6ed519` for the final
  R5-fixed candidate; the owner-accepted UI build was
  `4548463353ef583de798621dec726be1c82ea5fc`.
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

### Git/GitHub integration plan — original PR marked Merged

Goal: preserve `f3432a5` and `svan71`'s authorship, keep the hardening commits,
avoid duplicate application, and avoid publishing unprepared code to `main`.

Validated facts:

- PR #8 is based on `main` at `e33f7ca`; its merge into `main` is clean.
- A local simulation on a throwaway branch from `main` merged `f3432a5` without
  conflicts.
- Merging the development branch into that simulated branch produced the same
  conflict set as the original cherry-pick. Resolving code/test/PO/docs-kde
  files from `0a57ed5` and ROADMAP from `24e9191` produced a tree identical to
  the review branch for `src`, `tests`, `docs/kde`, `CHANGELOG.md` and
  ROADMAP. Only the main-branch Downloads QA document differed, as expected.
- GitHub supports changing the base branch of an open pull request and merging
  into any branch. The standard merge action marks the PR **Merged**.

Recommended sequence (do not execute before owner approval):

1. Create an integration branch from current `main`, not from the development
   branch:

   ```bash
   git switch -c v080/trash-integration main
   git push -u origin v080/trash-integration
   ```

2. Change PR #8's base to `v080/trash-integration`:

   ```bash
   gh pr edit 8 --base v080/trash-integration
   ```

   Verify the PR still shows one commit, the original author and `CLEAN`.

3. Merge PR #8 through GitHub with **Create a merge commit**. Do not squash or
   rebase. This creates the merge commit with `f3432a5` as a parent and marks
   PR #8 **Merged**. It does not touch `main`.

4. Fetch the merged integration branch and merge the development branch:

   ```bash
   git fetch origin
   git switch v080/trash-integration
   git pull --ff-only
   git merge --no-ff feat/v0.8.0-adaptive-dock-sizing
   ```

   Resolve conflicts using the validated integration tree: `0a57ed5` for code,
   tests, PO, CHANGELOG and `docs/kde`; `24e9191` for ROADMAP. Do not add
   `0a57ed5` itself to the final history; it is only a resolution reference.

5. Cherry-pick the hardening and documentation commits with provenance:

   ```bash
   git cherry-pick -x 79ba70c f3fef24 f868b4f ee32b6e 248a69d 24e9191 8a83c9e e320afa 4117d2a c3a4da9 b630a0f bba4e5b ee392c1
   FINAL_DOCS=$(git log -1 --format=%H --grep='^docs: record Trash final busy verification$' review/v080-trash-pr8)
   git cherry-pick -x "$FINAL_DOCS"
   ```

   The final branch must contain `f3432a5` and the hardening commits, but not a
   duplicate Trash implementation.

6. Verify before pushing:

   ```bash
   git merge-base --is-ancestor f3432a5 HEAD
   git diff --stat review/v080-trash-pr8..HEAD -- src tests docs/kde CHANGELOG.md
   ```

   The second command must be empty. Re-run full Production and Diagnostic
   CTest, RU/msgfmt, SEO and `git diff --check`.

7. Push `v080/trash-integration` and open a PR to
   `feat/v0.8.0-adaptive-dock-sizing`. Merge that PR. This brings the original
   PR merge commit and all hardening into the v0.8.0 branch without touching
   `main`.

8. Issue #6: merging into the non-default integration branch should not close
   it automatically. Verify after step 3. The original commit body contains
   `Closes #6`; if GitHub nevertheless closes it, reopen it and keep it open
   until the v0.8.0 release. Closing on the final release merge to `main` is
   then intentional.

9. Do not delete the contributor's branch or rewrite its history. Keep the
   integration branch until the v0.8.0 release acceptance is complete.

Why this is preferred: it uses GitHub's normal merge event, so PR #8 is
genuinely **Merged**, not Closed/superseded; the original commit and author are
in the final ancestry; the hardening commits remain separate; and `main` stays
untouched. The only cost is a base-branch change and one controlled conflict
resolution when the development branch is merged into the integration branch.

Risks and checks:

- Changing the base is visible on PR #8. It has one commit and no published
  review comments, so the timeline impact is minimal.
- GitHub must still report the PR mergeable after the base change. The new
  branch starts at the same `e33f7ca` commit, so this is expected; verify in the
  UI before merging.
- Conflict resolution must follow the validated tree exactly; compare the
  final branch against `review/v080-trash-pr8` before pushing.
- Do not merge PR #8 into `main` just to obtain the Merged badge; that would
  publish unprepared code and is explicitly rejected.

## Recommendation

**PASS / accept for v0.8.0 integration**, subject to the owner's final
confirmation of the rebuilt candidate. R1–R5 are fixed and probed, R6 is
accepted UX, R7 is not reproduced and R8 is confirmed isolation. Production is
284/284 and Diagnostic is 288/288 on the clean rerun; the one diagnostic
first-run failure was isolated to an unrelated launcher-test environment
mismatch and passed both isolated and full reruns. Documentation drift and the
relative-URL gap are closed; `clang-format` remains NOT VERIFIED because the
tool is unavailable. Use the GitHub merge plan above so PR #8 is marked
**Merged** without publishing unprepared code to `main`.

---

## Final hardening after independent architecture review — 2026-11-29

The owner accepted the widget UI and behavior 8/8. This follow-up keeps that
interface and addresses the independent review findings against the current
v0.8.0 architecture. It does not modify PR #8, Issue #6 or the installed
stable v0.7.2.

### Integration candidate

- Main v0.8.0 base: `7eb16f935447079b471112468891bc4d29955678`.
- Trash review branch: `review/v080-trash-pr8`, HEAD
  `edc2fbe6cade2a4f65b21fcbaeba4a6ee7b095e4`.
- Common base: `36e30d0b3fb3cb5647ccaefe8694210948f4f158`.
- Integration branch: `integration/v080-trash-hardening`.
- Integration worktree:
  `.agent-work/worktrees/trash-hardening-integration/`.
- Three-way merge commit: `23d2f9ed23ff3cddf0be185531264fb0350434d9`.
- The review branch and main v0.8.0 are both ancestors of the merge.
- The original author/commit `f3432a5` and all hardening commits remain in
  history; no tree copy or history rewrite was used.

### Merge conflicts

Only `ROADMAP.md` and `ROADMAP.ru.md` conflicted. Both branches had updated the
Update Checker and Trash milestone lines from different baselines. Resolution
kept the current v0.8.0 architecture, marked Update Checker `done` after owner
acceptance, kept Trash in `review`, and added the integration/safe-diagnostic
status. All source, test, localization, changelog and documentation changes
merged automatically.

### Finding status

| ID | Status | Final resolution |
| --- | --- | --- |
| R1 Overflow | Fixed | Trash remains in the overflow hidden suffix and popup with live icon/actions. |
| R2 Magnification | Fixed | `zoomLayoutSpecs()` and `allZoomLayoutSpecs()` both magnify Trash. |
| R3 Drop validation | Fixed + hardened | Production accepts only absolute local user files/dirs/symlinks/user `.desktop`; `file://localhost` is normalized; diagnostic sources must stay inside the explicit fixture root. |
| R4 Duplicate config | Fixed | Loading keeps the first Trash descriptor and ignores later UUIDs. |
| R5 Error/KIO lifetime | Fixed + reentrancy fix | Result accounting is completed before queued `KMessageBox`; move and empty are symmetric; cancel/killed silent; success only after a confirmed empty state. |
| R6 Menu/custom icon | Accepted UX | No new settings or menu items; accepted interface unchanged. |
| R7 State freshness | No change | `KDirWatch` still follows atomic `trashrc` replacement; no polling added. |
| R8 Diagnostic trash | **Replaced by safe backend** | Diagnostic operations no longer use a redirected global `XDG_DATA_HOME` or KIO trash. An explicit fixture/store backend is fail-closed and never calls production Trash. |
| Sol HIGH: Trash isolation | Fixed | Diagnostic backend never calls KIO trash or `trash:/`; it moves only inside the fixture root and empties only `<store>/files`. |
| Sol MEDIUM: reentrancy | Fixed | Finished jobs are removed and state refreshed before queued error presentation; no `KJob` pointer survives the result handler. |
| Sol MEDIUM: `file://localhost` | Fixed | Localhost authority is cleared before `toLocalFile()`; remote hosts remain rejected. |
| Sol LOW: Undo in Dolphin | Documentation corrected | `DeleteOrTrashJob` records an in-process KIO undo command. Cross-process Ctrl+Z in Dolphin is not published or claimed. The diagnostic backend has no production Undo and fixtures are restored with the reset helper. |

### Production / diagnostic boundary

Production keeps `KIO::DeleteOrTrashJob`, standard confirmation, `trashrc`,
`trash:/` opening, KIO error reporting and in-process Undo recording.

The diagnostic launcher sets `KDOCKW_DIAGNOSTIC_TRASH=1` plus absolute
`KDOCKW_DIAGNOSTIC_TRASH_FIXTURE_ROOT` and
`KDOCKW_DIAGNOSTIC_TRASH_STORE` for every profile. A diagnostic session without
safe paths is unavailable; move/empty/open fail with a diagnostic message and
never fall back to production. The backend:

- rejects relative paths, `..` traversal, remote-host `file:` URLs, duplicate
  sources, symlinked roots, symlinked parents outside the root and paths under
  the home Trash/config/data/cache locations;
- permits a symlink inside the fixture as a link object and never follows its
  target;
- uses same-filesystem `QFile::rename`, rolls back already moved entries on a
  partial failure, and never copies across filesystems;
- opens `<store>/files` instead of `trash:/`;
- empties only the contents of `<store>/files` and keeps the store root.

The trust model is trusted local acceptance data. A hostile same-UID writer
could still race a path between validation and the rename, but the backend
cannot reach production Trash through KIO and has no global Empty Trash path.

### Undo check

The KF6 6.24 sources show `DeleteOrTrashJob` calls
`FileUndoManager::recordJob(Trash, ...)`. `FileUndoManager::self()` is a
process-global singleton and its undo stack lives in the calling process.
Registering a D-Bus object on the caller's session-bus connection does not
publish that stack as another application's Ctrl+Z command. KDockW therefore
documents restore-from-Trash rather than promising Dolphin Undo. No code for a
new global undo system was added. Cross-process Undo remains **NOT VERIFIED /
not supported**.

### Final verification — integration candidate

| Check | Result | Evidence |
| --- | --- | --- |
| Production CTest | **307/307 passed** | `.agent-work/logs/trash-hardening/ctest-prod-confirm-final.log` |
| Diagnostic CTest | **314 registered, 313 passed, 1 skipped, 0 failed** | `.agent-work/logs/trash-hardening/ctest-diag-confirm-final.log` |
| Skipped test | `kdockw_wayland_launch_environment` (opt-in live Wayland) | passed separately |
| Trash-targeted tests | 21/21 in Production and Diagnostic | `ctest-prod-trash-confirm.log`, `ctest-diag-trash-confirm.log` |
| Live Wayland launch | PASS | `.agent-work/logs/trash-hardening/live-wayland-confirm.log` |
| Launcher reliability | PASS | `test_kdockw_v080_launcher_reliability.sh` |
| `msgfmt --check` | PASS | terminal |
| `git diff --check` | PASS | terminal |
| Docs SEO | PASS | terminal |
| PM Compass | critical=0, warning=0 | terminal |
| Obsidian schema | 0 violations | tool result |
| Production destructive KIO integration | **NOT VERIFIED** | no VM/mount-isolated environment used |
| DEB/RPM package builds | **NOT VERIFIED** | not built in this stage |
| `clang-format` | **NOT VERIFIED** | executable unavailable |

The baseline main v0.8.0 was 286 Production / 293 Diagnostic. The integration
adds 21 Trash-specific tests (the review history, diagnostic backend,
reentrancy, URL, confirmation and localization cases), giving 307 / 314. No existing test was weakened,
skipped or removed. Diagnostic has one opt-in live test skipped by default; it
passed separately.

Final candidate:

- Version: `0.8.0-dev`
- Integration HEAD at candidate start: `03e48531bbd13d84e0843cf0a64df98956815c98`; later documentation-only commits do not change the binary.
- GNU Build ID: `bdf820164a28d3a681a1f5a5b3e8dc0c41b1b4aa`
- Integration worktree:
  `.agent-work/worktrees/trash-hardening-integration/`
- Profile: `trash-widget-review`
- Diagnostic backend: active
- Fixture root:
  `diagnostics/v080-dev/profiles/trash-widget-review/trash-fixtures`
- Store: `diagnostics/v080-dev/profiles/trash-widget-review/trash-store`
- Normal KDE environment; no diagnostic XDG overrides.
- Production config SHA-256:
  `48d3d333052880d8726e091fe38821f4e070e27bcccba5f6955c8fa0e05d8416`
  (unchanged by the candidate; the backup matches).
- Stop/restore:
  `.agent-work/worktrees/trash-hardening-integration/tools/kdockw-v080-dev-stop-and-restore`

The final owner acceptance must exercise the live widget with the safe fixtures:
drag `note.txt`, `with spaces.txt`, `привет.txt`, `folder`, `link-to-note`,
`link-outside` and `broken-link`; verify the stored link does not affect the
outside target; try a file outside the fixture root (must be refused); verify
Empty Trash empties only the diagnostic store; open must show the diagnostic
store, not the real Trash.

Safe failure fixture:

```sh
cd /home/stout/Documents/vibecoding/kdockw/.agent-work/worktrees/trash-hardening-integration
tools/kdockw-v080-trash-fixtures lock-store --profile trash-widget-review
# Try a drop or Empty Trash: exactly one diagnostic error should appear.
tools/kdockw-v080-trash-fixtures unlock-store --profile trash-widget-review
```

`lock-store` changes only the diagnostic store's `files` directory to mode
0500. It never touches the real Trash. `reset` restores the normal mode and
fixtures.

### Owner acceptance follow-up — Empty confirmation and localization

The owner's manual pass accepted display, magnification, move, Empty/Full,
diagnostic open, symlink safety, outside-root rejection, error handling,
Overflow Stack and context menu. Two defects remained:

1. Diagnostic Empty Trash ran without confirmation.
2. A move failure showed
   `...: Не удалось открыть для вывода: Доступ запрещён(I18N_ARGUMENT_MISSING)`.

Fixes:

- Diagnostic Empty Trash now uses the standard KDE
  `KMessageBox::warningContinueCancel` with an **Empty Trash** action. Cancel
  leaves the store untouched. The confirmation is guarded by
  `m_emptyConfirmationOpen`, so a reentrant menu/queued invocation cannot open a
  second dialog. An open error message also blocks another destructive request.
  Production still relies on the `DeleteOrTrashJob` `DefaultConfirmation`; no
  second production dialog was added.
- The marker came from `i18n("... %1").arg(value)`. KI18n sees the `%1` without
  an argument and appends `I18N_ARGUMENT_MISSING` before `.arg()` runs. The
  backend now uses `i18n("... %1", value)` directly for move, rollback and
  delete errors.
- New tests cover: confirmation required, cancel keeps items, no confirmation
  for an already empty store, reentrant confirmation blocked, and RU/EN error
  strings without `I18N_ARGUMENT_MISSING`.

The full suite and final candidate are being rebuilt with these fixes.

Manual checks for the two follow-up fixes:

1. Put a fixture in the diagnostic Trash, choose **Empty Trash**. KDE's
   confirmation must appear. Cancel: the item and Full icon remain. Confirm:
   the store is emptied and the standard `Trash: emptied` notification appears.
   Trigger Empty again while the confirmation is open: only one dialog.
2. `tools/kdockw-v080-trash-fixtures lock-store --profile trash-widget-review`.
   Drag `note.txt`: one error dialog, the message contains no
   `I18N_ARGUMENT_MISSING`, and the file remains. Run Empty Trash, confirm:
   one deletion error dialog, no marker, items remain.
   `unlock-store` afterwards.
3. Repeat step 2 with `Language=ru` and `Language=en` in the diagnostic config.
   The same `%1` value must be substituted in both.

## Official PR acceptance and v0.8.0 integration — 2026-11-29

- Original PR: <https://github.com/thicking/kdockw/pull/8>
- GitHub status: **MERGED**
- Author: `svan71`
- Original head: `f3432a54371aa95cfde45b569168381a3a4a9a84`
- Integration target: `v080/trash-integration`, created from `origin/main`
  `e33f7ca8ef7da693566aa218c61166eb81cac9a6` and published.
- PR base was changed from `main` to `v080/trash-integration`; head, diff,
  mergeability, author and green CI were re-checked before merge.
- Merge strategy: **Create a merge commit** (no squash, no rebase).
- GitHub merge commit:
  `0627f260101c7760e1b2142586e212b2e18989fb`.
- Merge commit parents: `e33f7ca8...` and `f3432a543...`.
- Local merge of that official merge commit into
  `integration/v080-trash-hardening`: `b04031a`.
- The resulting tree is byte-for-byte the accepted integration tree
  (`git diff 6442eaa` is empty for tracked functional files).
- Ancestry verified for `f3432a5`, `0627f26`, `edc2fbe`, `6442eaa` and
  `7eb16f9`.
- `svan71` authorship and the original commit are preserved.
- Issue #6 remains open because the PR targeted a non-default integration
  branch; it is tied to the v0.8.0 release, not closed manually.
- Post-merge tests: Production **307/307**, Diagnostic **314 registered,
  313 passed, 1 skipped, 0 failed**, live Wayland PASS.
- Main v0.8.0 branch was not published; the local integration into
  `feat/v0.8.0-adaptive-dock-sizing` is recorded separately.
