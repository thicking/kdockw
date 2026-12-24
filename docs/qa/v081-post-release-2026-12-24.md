# KDockW v0.8.1 post-release maintenance — 2026-12-24

Branch: `fix/v081-post-release` (baseline `main@9c12ef9`, v0.8.0).
No push, no version bump, no release/tag. The diagnostic candidate is for
owner manual acceptance only; the installed production KDockW and the user
`kdockwrc` were not modified, and no Plasma/KWin session was restarted.

## ISSUE-09 — Wayland popup crash (P1)

Status: FIXED (KDockW-side mitigation; full upstream fix is KWindowSystem 6.32).

Evidence:

- GitHub issue #9 (fetched): opening the Application Launcher or Downloads
  Stack ends with `ext_background_effect_surface_v1#109: error 0: tried to
  set blur region on destroyed surface`, EGL failures and a fatal Wayland
  protocol error.
- KDE bug 522547 (fetched): RESOLVED FIXED, "Version Fixed/Implemented In:
  6.32", Latest Commit `7de6ab4cecbc00896ecf98da666132e011573025`. The
  upstream change only erases the stale `ext_background_effect_surface_v1`
  object when blur is disabled. The installed KWindowSystem here is 6.24.0.
- KDockW's `PopupGlass.apply()` called `setPopupGlass(..., false, false)` on
  every popup hide, i.e. `KWindowEffects::enableBlurBehind(window, false)`
  on a surface that was about to be destroyed — the exact sequence in bug
  522547. The next enable then reused the stale object.

Fix (`src/qml/PopupGlass.qml`): apply glass only to a visible window; never
touch `KWindowEffects` for a hidden or disappearing target, and only switch
effects between two windows. Blur and contrast still apply on show and when
the popup is visible. A regression test in
`tests/qml/tst_downloads_stack.qml`
(`test_popupCloseDoesNotDisableGlassOnHiddenWindow`) asserts that closing
a popup issues no `setPopupGlass` call and that reopening applies the glass.

Residual risk: disabling blur while a popup is still visible (for example a
style change mid-popup) still goes through the old `enable(false)` path on
KWindowSystem < 6.32. Upgrading to KWindowSystem 6.32 or newer removes the
whole class; the issue reply draft in the session workspace asks the reporter
for their Plasma/Frameworks versions to confirm.

## DND-ICON-REG-01 — letter placeholders while reordering icons (P2)

Status: FIXED (code-level root cause; not live-reproduced in a Plasma session,
which the task forbids starting).

Evidence:

- The letter is `DockItem.qml`'s `iconPlaceholder`, shown whenever
  `iconImage.status !== Image.Ready`, and it draws the first letter of
  `model.display`.
- The icon source is built from `DockModel::iconName(taskIndex)`, whose
  binding depends on `model.decoration`. When TaskManager re-resolves a
  row's decoration after a reorder, `iconName()` can transiently return an
  empty name, the source becomes `""`, and the letter appears until the
  decoration re-arrives.
- The previous fixes (CI-CRASH-01 / DND-REG-01 / DND-REG-02) already keep
  `QIcon` work on the GUI thread, bound the provider queue and hold the
  global `iconCacheVersion` during drags; they do not cover a transiently
  empty per-row name.

Fix (`src/qml/DockItem.qml`): a delegate keeps the last successfully
resolved icon source for its stable `dockEntryId` and reuses it while the
name is transiently empty; a real name change still replaces it. The letter
placeholder now shows only for `Image.Null` / `Image.Error`, not while a new
decoration revision is loading. No timers, no periodic refresh, no `QIcon`
work off the GUI thread. The QML mock models an empty decoration as an
empty `iconName()` (as in production), and
`test_transientEmptyIconNameKeepsLastGoodSource` in
`tests/qml/tst_dock_main.qml` fails on the pre-fix `DockItem.qml` and passes
with the fix.

## CI-IMAGES-403 — scheduled CI image build failure (P2)

Status: FIXED (verified locally; CI itself cannot be run from this branch
without a push, which is prohibited).

Evidence:

- Run 51302940053 (fetched): scheduled 2026-12-23; only the three distro
  image jobs failed, at `git fetch --depth 1 origin "${SWAS_COMMIT}"` from
  `https://invent.kde.org/sdk/selenium-webdriver-at-spi.git` with HTTP 403.
- From this host the pinned commit
  `d45a21e8f1b3591dc921f0be85f1ecd834cbe413` is fetchable from
  invent.kde.org, and the KDE organisation's GitHub mirror contains the
  identical commit object: same tree
  `79be3ea5cfd7bf452dcd9c3af984ee93dbd7a980` and identical file hashes.
  The 403 is therefore a runner-side availability problem, not a missing
  commit.
- The prune job keeps current refs and previous versions for at least
  2 days (14 days for superseded hashes), so a failed daily refresh does
  not remove the previous working images.

Fix: both `tests/distro/image/Dockerfile` and `tests/appium/Dockerfile`
fetch from invent.kde.org first, fall back to
`https://github.com/KDE/selenium-webdriver-at-spi.git`, and verify
`FETCH_HEAD` equals the pinned `SWAS_COMMIT` before checkout. A commit hash
identifies its tree, so a match proves the sources are identical. The
pinned commit, patches and E2E semantics are unchanged. Both fetch paths
were exercised locally with the same verification snippet.

## Tests

- Release tooling: `python3 -m unittest discover -s tests/release`
  — 164 tests OK, 1 skipped.
- Production CTest (`build/v081-production-release`, Release, testing on):
  **363/363 passed**.
- Diagnostic CTest (`build/v081-diagnostic-release`, Release,
  `KDOCKW_DIAGNOSTIC_BUILD=ON`): **370/370 passed** (369 passed, 1 opt-in
  Wayland launch-environment test skipped, as in v0.8.0).
- Targeted QML regression tests were also run individually, including a
  negative check: the new DockItem test fails on the pre-fix `DockItem.qml`
  and passes with the fix.
- The diagnostic install (`cmake --install`) copies
  `stage/bin/kdockw` successfully but exits non-zero at the pre-existing
  absolute `/etc/xdg/autostart` step, which needs root; the staged binary
  itself runs (`kdockw 0.8.0-dev`).
- Distro E2E was not run: it needs Docker images and a push, both prohibited
  for this task. The CI Dockerfile change was verified by exercising both
  fetch paths locally.

## Addendum 2026-12-24: DND-ICON-REG-01 owner acceptance FAIL, root-cause fix

Owner manual acceptance of the first candidate **failed**: the letter
placeholders were gone, but dragging a running application showed other
applications' icons and duplicates of AnyDesk until the display recovered.
The first fix (last-good source in `DockItem.qml`) only masked the symptom
and was reverted.

Root cause (proved by a regression test that failed before and passes
after): `DockPresentationModel::rebuild()` reordered `Row` objects with
`beginMoveRows()`/`endMoveRows()` but refreshed `taskIndex` and the other
fields only in a final loop. The visible-rows proxy forwards `dataChanged`
on `rowsMoved`, so QML delegates resolved `iconName()`/`iconRevision()`
through the pre-move `TaskManager` index and displayed the icon and name of
a different application. Fix: refresh every surviving row's fields from
the desired state before any structural signal is emitted
(`86c8dfd`); the `DockItem` workaround is removed (`0086d10`).
Regression test: `Dock presentation publishes fresh task indices during
rowsMoved` in `tests/unit/test_dock_presentation_model.cpp` observes every
`rowsMoved` emission across several moves of four differently identified
tasks and asserts each row's `taskIndex` resolves to its own task; it
reported 6 and 3 inconsistent rows on the old code.

New candidate: `build/v081-diagnostic-release/bin/kdockw` (built, not
installed — the previously staged binary was left untouched while it may be
running; the launcher installs the new binary into `stage/` when the owner
starts it). GNU Build ID
`7485eb1b019d8235de43462df053b2ad76707971`, SHA-256
`51c06ec38eea63f3480e25c8bc3c608a9fa70c0bd0b88dc8c0ea37c23c03af39`.
Production CTest **364/364**, Diagnostic CTest **371/371** (370 passed,
1 opt-in skip). Launch with the standard wrapper:

```sh
tools/kdockw-v081-dev-start --profile v081-acceptance
```

For a traced run, add `--task-diagnostics` (existing opt-in; writes
`[KDOCKW_DOCK_ROW]` traces to the diagnostic log). No new diagnostic
instrumentation was needed: the regression test covers the defective
intermediate state deterministically.

## Diagnostic candidate for owner acceptance

- Binary: `build/v081-diagnostic-release/stage/bin/kdockw`
- GNU Build ID: `29bc249d78bf13a02e9fd3d32607b8a986b2eb24`
- SHA-256 (staged): `d4eedbd4e77a8a11234fa87646a5277389e6b5613443c6de2a371b98c79b1971`
- Display version: `0.8.0-dev` (application version not bumped).
- Start (isolated profile, seeds from the installed `kdockwrc` on first
  use; add `--refresh-config` to re-seed an existing profile):

  ```sh
  KDOCKW_CANDIDATE_VERSION=0.8.0 \
  KDOCKW_DIAGNOSTIC_BUILD_DIR="$PWD/build/v081-diagnostic-release" \
  KDOCKW_DIAGNOSTIC_ROOT="$PWD/diagnostics/v081-dev" \
  KDOCKW_CANDIDATE_DESKTOP_ID=kdockw-v081-diagnostic-release.desktop \
  KDOCKW_CANDIDATE_SERVICE=kdockw-v081-diagnostic-release.service \
  tools/kdockw-v070-dev-start --profile v081-acceptance
  ```

- Restore production:

  ```sh
  KDOCKW_CANDIDATE_VERSION=0.8.0 \
  KDOCKW_DIAGNOSTIC_BUILD_DIR="$PWD/build/v081-diagnostic-release" \
  KDOCKW_DIAGNOSTIC_ROOT="$PWD/diagnostics/v081-dev" \
  KDOCKW_CANDIDATE_DESKTOP_ID=kdockw-v081-diagnostic-release.desktop \
  KDOCKW_CANDIDATE_SERVICE=kdockw-v081-diagnostic-release.service \
  KDOCKW_RESTORE_SERVICE=kdockw-v081-restored.service \
  tools/kdockw-v070-dev-stop-and-restore
  ```

  Verify the installed production dock is running again and that the
  user `kdockwrc` was not modified before continuing.

## Manual acceptance checklist (owner)

1. Start the candidate with the command above; confirm the dock appears
   with the same entries/order as the installed v0.8.0.
2. ISSUE-09: open and close the Application Launcher at least three times
   and the Downloads Stack at least three times (blur/acrylic enabled).
   The dock must not exit; blur must be visible on each opening.
3. ISSUE-09: toggle the dock background style between Acrylic and Tinted
   while a popup is open, then close and reopen the popup.
4. DND-ICON-REG-01: drag a running (unpinned) app icon to a new position;
   repeat several times, also with a pinned app and a grouped app. Icons
   must not turn into letter placeholders during the drag.
5. DND-ICON-REG-01: close the dragged app after the drag and confirm the
   remaining icons stay correct; reopen the app and confirm its icon.
6. Stop and restore production with the restore command above.

## Addendum 2026-12-24: DND-ICON-REG-01 independent audit and supported reorder fix

The earlier DND-ICON-REG-01 status above was superseded by an independent
audit of the owner's trace and the installed `plasma-workspace 6.6.6`
sources.

### Proven root cause

With the default `SeparateLaunchers=true`, a pinned-to-pinned dock-entry drag
uses `main.qml reorderDockEntries()` -> `DockModel::moveDockEntry()` ->
`DockEntriesModel::moveEntryById()` -> `TasksModel::setLauncherList()`. The
previous candidate's `refreshActivatedLauncherFilter()` was not on this path.

`LauncherTasksModel::setLauncherList()` implements a same-set reorder with
`beginMoveRows()`/`endMoveRows()`. The forwarded `rowsMoved` is converted by
`TaskFilterProxyModel` (`QSortFilterProxyModel`) to `layoutAboutToBeChanged` /
`layoutChanged`. Installed `TaskGroupingProxyModel` 6.6.6 does not connect to
source layout changes, so it silently keeps its row map and emits no change
signal. The outer `TasksModel` `hideActivatedLaunchers` filter remains attached
to old source row slots. The result observed in the trace is a duplicate
launcher row for the running pinned application next to its window row and a
displaced pinned launcher with `taskIndex=-1`; returning the drag to the
original order restored the old slot alignment without any reset. Upstream
master fixes this in `ac7651caf5f1539b4ef80c10e13873fce96c4ed5` ("libtaskmanager:
Handle sourceLayout changing") by handling source layout changes in
`TaskGroupingProxyModel`.

The standalone probe using the installed `TaskFilterProxyModel` and
`TaskGroupingProxyModel` with a fake concat source (and two grouped Kate
windows) confirms the old path (`... AnyDesk, LocalSend, Kate` instead of
`... Proxy Reset, AnyDesk, LocalSend`) and that `invalidateFilter()` after the
reorder restores the clean list. `TasksModel::syncLaunchers()` already calls
`invalidateFilter()` after `setLauncherList()` in 6.6.6, so the supported
`move() + syncLaunchers()` path is consistent.

### Product changes

- `DockModel::moveDockEntry()` now moves the typed `DockEntriesModel` entry
  first (preserving exact mixed order of tasks, Folder Stacks, widgets and
  separators) and, when the relative order of pinned Task entries changes,
  resolves each pinned task entry to its single visible `TasksModel` row and
  applies `TasksModel::move()` + `syncLaunchers()`. Non-task moves and
  task-preserving moves remain entries-only.
- `refreshActivatedLauncherFilter()` was removed from `moveTask()` and
  `reconcileTaskPartition()`; it was a false premise and is unnecessary on
  those paths.
- `DockPresentationModel::rebuild()` keeps the `86c8dfd` pre-refresh
  invariant. The unconditional all-row `dataChanged` broadcast from
  `ce631d9` was replaced by narrow notifications for surviving rows whose
  fields actually changed, with a regression test for an order-only
  TaskManager move that changes `taskIndex` without changing row keys.
- The KService icon fallback for a pinned entry with `taskIndex == -1` is
  retained as an independent robustness improvement (a pinned row can have no
  live `TasksModel` row while filtered/absent); its presentation test now
  checks a single stable row and URL-resolved icon instead of encoding the
  duplicate-row anomaly.
- The orphan QML mock behavior from `42bd0e5` was removed.
- Opt-in `[KDOCKW_ICON_REORDER]` diagnostics were extended with
  `moveDockEntry request/applied` records (`sourceType`, `targetType`,
  `taskOrderChanged`, source/target task rows, `path=moveSyncLaunchers` or
  `entriesOnly`).
- `docs/qa/kde-bug-report-tasksmodel-move-filter-draft.md` was rewritten with
  the correct `TaskGroupingProxyModel` layer, probe reproduction and
  `ac7651caf5f1` reference; it was not published.

### Regression coverage

- Replaced the old KWin test that passed independently of the fix with
  `tests/kwin/test_dock_entry_reorder.cpp` (`kdockw_dock_entry_reorder_tests`).
  It exercises the actual `moveDockEntry()` and `moveTask()` user paths with
  `SeparateLaunchers=true/false`, mixed pinned Task/Folder Stack/widget/
  separator entries, unpinned tasks, two grouped windows of a pinned app
  (multiple instances), repeated moves and return to origin, asserting exact
  entries order, one visible row per pinned app, valid/unique `taskIndex`
  values and non-empty icons.
- Rewrote/added unit coverage in `tests/unit/test_dock_presentation_model.cpp`
  for the stable-URL icon fallback and targeted changed-row notifications.

### Verification performed locally

- Standalone probe (`dnd_probe.cpp`): PASS, reproduces old stale duplicate/loss
  and verifies the reorder + invalidation path and return-to-origin, including
  grouped windows.
- Production CTest (`build/v081-production-release`): **350/350 executed
  tests passed** (367 registered including 17 nested-KWin harness tests).
- Diagnostic CTest (`build/v081-diagnostic-release`): **357/357 executed tests
  passed**, with the existing 1 opt-in `kdockw_wayland_launch_environment` skip
  (374 registered including the same 17 nested-KWin harness tests).
- **NOT RUN locally:** the 17 tests that launch a nested `kwin_wayland`
  compositor via `tests/run-with-kwin.sh`, including the new
  `kdockw_dock_entry_reorder_tests`: `kdockw_cli_version_while_running`,
  `kdockw_cli_unknown_option`, `kdockw_cli_desktopfile_default`,
  `kdockw_cli_desktopfile_option`, `kdockw_integration_tests`,
  `kdockw_launcher_entry_tests`, `kdockw_kwin_tests`,
  `kdockw_selected_output_tests`, `kdockw_grouped_activation_tests`,
  `kdockw_task_icons_tests`, `kdockw_launch_in_place_tests`,
  `kdockw_dock_entry_reorder_tests`, `kdockw_showdesktop_tests`,
  `kdockw_tooltip_tests`, `kdockw_hittest_tests`, `kdockw_preview_tests`,
  `kdockw_delegate_geometry_tests`. They are built in both configurations;
  running them requires the isolated KWin/CI or owner session because nested
  compositor starts on the work host are prohibited by task constraints.
- Manual acceptance in a real Plasma Wayland session remains required before
  declaring DND-ICON-REG-01 accepted. The probe and model tests do not replace
  visual/owner acceptance.

### New diagnostic candidate

- Binary: `build/v081-diagnostic-release/stage/bin/kdockw`
  (identical source build also at `build/v081-diagnostic-release/bin/kdockw`)
- GNU Build ID: `613f505985d667522df4794cad466605f347a118`
- SHA-256 (staged): `cb1469de0675d2cdc0cb31d81b93950bf5c83fa603c142c8a14b1ca93150b982`
- SHA-256 (build bin): `650393917678ba26ff643f5626052273edafe26db3056eba0ccbc74ce8714349`
- Display version: `0.8.0-dev` (no version bump).
- The staged binary was not running when updated; the installed production
  `/usr/bin/kdockw` (`kdockw 0.8.0`) and user `kdockwrc` were not modified.
- Launch/restore commands are unchanged from the candidate commands above;
  use `tools/kdockw-v081-dev-start --profile v081-acceptance` (add
  `--task-diagnostics` for `moveDockEntry` traces). No Plasma/KWin restart was
  performed.
