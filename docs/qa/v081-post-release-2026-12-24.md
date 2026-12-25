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

## 2026-12-25 — Owner acceptance PASS, trace recovery and final branch audit

### DND-ICON-REG-01 status: OWNER ACCEPTED / CI PENDING

The owner completed manual acceptance of candidate `baea416`, GNU Build ID
`613f505985d667522df4794cad466605f347a118`: **12/12 PASS**.

Confirmed by the owner in a real Plasma/Wayland session:

- moving a running pinned application left and right;
- returning to the original position;
- repeated reorders;
- moving a non-running pinned application;
- moving across a Folder Stack and widgets;
- grouped windows of one application;
- no duplicates in Task Manager;
- no foreign icons or letter placeholders;
- no flicker or noticeable delays;
- stability without a Task Manager refresh.

The successful code is unchanged. No further product edit was made in this
follow-up.

### Latest opt-in trace analysis (2026-12-25)

Analyzed session in `diagnostics/v081-dev/logs/kdockw.log`, lines
34813–40588 (start timestamp `138209.093`, profile `v081-trace`). The
read-only analyzer/evidence is retained in
`.agent-work/sessions/dnd-icon-reg-01-acceptance-2026-12-25/`.

Session-level counts:

- `moveDockEntry request`: 2; `moveDockEntry applied`: 2; both
  `path=moveSyncLaunchers taskOrderChanged=true`.
- `drag drop`: 2 (`Kate -> OpenCode`, then `Kate -> AnyDesk`).
- `tasks rowsMoved`: 2 (`start=20/end=20/destinationChild=25`, then
  `start=24/end=24/destinationChild=21`).
- `tasks layoutChanged`: 4 (2 per move); `tasks modelReset`: 0.
- `tasks dataChanged rows=0-28 roles=QList(268)` (`HasLauncher`): 2.
- `iconName EMPTY`: 0; `iconRevision NULL`: 0.

Invariant check of the rebuild after each move:

- the pre-move/after-move and stable snapshots contain **33/33** rows with
  **28 pinned Task rows**; every pinned Task row has a valid, unique
  `taskIndex`, matching launcher URL, `taskDataPresent=true`, and a
  non-empty icon; the unpinned Spectacle row is preserved and unique;
- TaskManager diagnostic snapshots after each move report
  `rows=29 windows=9 launchers=20` (later `windows=11` after a new grouped
  Konsole window appears), with no duplicate root application row; the
  presentation stays stable without a TaskManager refresh;
- `moveDockEntry applied` reports `entries=33 taskRows=29` both times and the
  final rebuilds at `138215.325` and `138219.714` are clean; later unrelated
  window events keep the same clean row invariants.

The synchronous trace also contains short-lived intermediate rebuild
snapshots during each move: line 37945 (`138215.315`, Proxy Reset
`taskIndex=-1`) and line 38593 (`138219.704`, LocalSend `taskIndex=-1`),
followed by clean rebuilds at `138215.320/321/325` and
`138219.708/710/714`. These intermediate states are inside the synchronous
`TasksModel::move()` + `syncLaunchers()` sequence before the final
invalidation/rebuild; they are not persistent, and the owner confirmed no
visible flicker, no wrong final icon and no delay. Under opt-in tracing the
extra logging of thousands of QML source changes makes the observed
synchronous interval ~60–75 ms; the non-traced owner acceptance confirmed no
noticeable delay. This is recorded as an observation, not a blocker and not
a reason to change accepted code.

### Final audit of `main..fix/v081-post-release`

Baseline `main@9c12ef9`; branch head `9ccbcfe`. Net diff: 27 files, 2246
insertions / 35 deletions, 19 commits, no push/merge/version bump/tag/release.

- **ISSUE-09 (Wayland popup crash, P1):** `PopupGlass.qml` now never calls
  `KWindowEffects` for a hidden or disappearing target; switching only
  disables a still-visible old window. The regression
  `test_popupCloseDoesNotDisableGlassOnHiddenWindow` in
  `tests/qml/tst_downloads_stack.qml` passes in full QML CTest. Residual
  limitation remains for explicitly disabling blur while a popup is still
  visible on KWindowSystem < 6.32; owner live acceptance for this mitigation
  is not separately recorded in the 2026-12-25 DND acceptance result.
- **DND-ICON-REG-01 (P2):** final implementation is
  `DockModel::moveDockEntry()` -> `TasksModel::move()` + `syncLaunchers()` for
  Task-order changes, exact mixed `DockEntriesModel` order, presentation
  pre-refresh, targeted changed-row notifications, stable-URL icon fallback,
  and derived diagnostic tracing. `refreshActivatedLauncherFilter()`, the
  old passing-independent KWin test, and the orphan mock change are gone.
  The KDE bug draft has the correct `TaskGroupingProxyModel` root cause and
  `ac7651caf5f1`; not published. Owner accepted 12/12; CI pending.
- **CI-IMAGES-403 (P2):** both Dockerfiles use the KDE GitHub mirror fallback
  after invent.kde.org and verify `FETCH_HEAD` equals the pinned
  `SWAS_COMMIT`. Local fetch-path verification was recorded; actual CI image
  rebuild/push is pending. Because both Dockerfiles changed, the image input
  hashes changed (`ctest-fedora-43-a90e5089daa2`; runtime/builder hashes for
  required targets are recomputed by `tests/distro/image-ref.sh`); a PR CI
  run may build the missing ctest image locally, while the CI-images workflow
  should publish the new refs after a main push.
- **Repository hygiene/scope:** `ISSUE-09` and CI-IMAGES-403 files are
  unchanged by the DND follow-up; production `/usr/bin/kdockw`, user
  `kdockwrc`, and `branding/kdockw3.png` were untouched. Local build/test
  artifacts and `.agent-work/` evidence are retained; no code defect was
  found in the final audit.

### Local test status and CI readiness

- Local non-nested Production CTest: **350/350 passed** (367 registered);
  Diagnostic: **357/357 passed**, 1 opt-in Wayland skip (374 registered).
  The 17 nested-KWin tests are built in both configurations but were not run
  locally by explicit constraint (no nested compositor on the work host).
- New integration test `tests/kwin/test_dock_entry_reorder.cpp` is built
  into `kdockw_dock_entry_reorder_tests`, registered in
  `tests/kwin/CMakeLists.txt` when `kwin_wayland` and `dbus-run-session` are
  found, has timeout 300 s, and is not excluded by `ctest -LE e2e`. It uses
  `run-with-kwin.sh`, unique test app IDs and `QTemporaryDir`, so it is
  parallel-safe. The CI `ctest-image` (`tests/appium/Dockerfile`) includes
  `kwin-wayland`, `dbus-tools`, `plasma-workspace-devel`, `kf6-kservice-devel`
  and icon themes; `.github/workflows/e2e.yml` runs `ctest -LE e2e` on
  `tests/**` changes and `ci.yml` marks build tests applicable for PRs.
- **Negative control:** no dedicated CI job is configured. The test is
  expected to fail on the previous candidate (`51eb2c7` or reverting the
  `baea416` product hunk while keeping the test files) because the old
  `moveDockEntry()` only updates entries and calls `setLauncherList()`; the
  presentation rebuild is queued, so `settleAndCheck()` observes stale row
  order/duplicate mapping instead of the moved expected order. A one-off CI
  negative-control run should apply the test-only
  `tests/kwin/test_dock_entry_reorder.cpp` + CMake registration on the old
  revision and run `kdockw_dock_entry_reorder_tests`; **NOT VERIFIED locally**
  because nested KWin is prohibited on this host.

### Remaining v0.8.1 release blockers / pending gates

1. No push/merge/version bump has been performed by instruction; exact-SHA
   CI Build & tests (including the new nested-KWin test and negative control)
   and required Distro E2E/packaging checks remain unrun.
2. ISSUE-09 mitigation has no separately recorded owner live acceptance for
   this v0.8.1 candidate; confirm it during owner acceptance before release.
3. CI-IMAGES-403 requires the changed Dockerfiles' image refs to be built
   and published (or rebuilt locally by the first CI run); no actual CI
   image run has occurred.
4. Release preparation (version bump, release notes/tag/GitHub Release) is
   explicitly out of scope and not started. DND-ICON-REG-01 is OWNER
   ACCEPTED / CI PENDING, not released.

## 2026-12-25 — Complete owner acceptance (19/19 PASS) and CI qualification start

### Owner manual acceptance on `baea416`

Candidate: commit `baea416` (product head), GNU Build ID
`613f505985d667522df4794cad466605f347a118`.

- **DND-ICON-REG-01 — OWNER ACCEPTED / CI PENDING:** 12/12 PASS (details in the
  preceding section; no product change after acceptance).
- **ISSUE-09 — MITIGATION OWNER ACCEPTED / CI PENDING / REPORTER CONFIRMATION
  PENDING:** 7/7 PASS in a real Plasma/Wayland session:
  1. Application Launcher — repeated open/close;
  2. Downloads Stack — repeated open/close;
  3. fast switching between Launcher and Downloads Stack;
  4. closing a popup by clicking the desktop;
  5. closing a popup by clicking another application;
  6. transparency and blur correctness;
  7. no KDockW crash or hang.

Combined owner result: **19/19 PASS**. The upstream KDE bug 522547 reporter is
not contacted; reporter confirmation remains pending because the reply draft is
not published. The KWindowSystem < 6.32 residual limitation for disabling blur
on a still-visible popup remains documented and unchanged.

### Product tree identity check

`git diff baea416..HEAD -- src tests tools .github CMakeLists.txt packaging
CHANGELOG.md` is empty; only QA/Obsidian/state documentation changed after the
accepted product commit. The accepted product tree therefore equals `baea416`.

## 2026-12-25 — CI qualification completed

Final tested candidate: `5c9a315c6471a0a7c766683a366a2de9552f91e9` (product
code identical to accepted `baea416`; only the new KWin test's CI setup was
fixed after the first run exposed an absent CI icon `text-editor` and two test
assumptions). Evidence is in `docs/qa/v081-ci-qualification-2026-12-25.md`:

- CI images run `51714094862` SUCCESS; CI-IMAGES-403 fallback verified on all
  three distro runtime builds (invent.kde.org 403 -> github.com/KDE, FETCH_HEAD
  = pinned `d45a21e8f1b3591dc921f0be85f1ecd834cbe413`).
- Build & tests exact SHA `5c9a315` run `51716043818`: 367/367 CTest,
  `kdockw_dock_entry_reorder_tests` Passed 8.39s; release tooling 164 OK / 1
  opt-in skip.
- Negative control run `51716073412` on old product `51eb2c7` + updated test
  (`9d290f7`): only `kdockw_dock_entry_reorder_tests` failed, 20 assertions all
  on DND invariants (`taskPositions` 14, `pinnedRowIds` 6); no build/env
  failures. Temporary branch deleted.
- Distro E2E exact SHA `5c9a315` run `51716875314`: 708 passed, 0 failed
  (Ubuntu 230+12+1, Debian 222, Fedora 230+12+1; expected skips).
- Local clean install/remove and v0.8.0 -> candidate same-version overwrite
  preserving `kdockwrc` PASS on Debian 13, Ubuntu 26.04, Fedora 45. Package
  version intentionally unchanged (`0.8.0-1`).
- Verdict: **READY** for v0.8.1 release preparation; no merge/version bump/
  tag/release/publication performed.

## 2026-12-25 — KDockW v0.8.1 Stable published

- Final owner acceptance: **25/25 PASS** (pre-release 19/19 + final installed
  production package 6/6: error-free upgrade, preserved settings/icon layout,
  pinned-app drag works, Application Launcher and Downloads Stack work, no
  appearance/performance regressions, Settings shows 0.8.1).
- Release commit `2dd5f7ed7a0c661eb17bcbbde44e66bf038f4bcf` fast-forwarded to
  `main`; signed tag `kdockw-v0.8.1` (tag object
  `c7551bb8b35d3b8f339422cc029f42a087f8bd07`), verified with pinned key
  `90798370719E91DDE1D5028AAA660B7C5AB258E7`.
- GitHub Release https://github.com/thicking/kdockw/releases/tag/kdockw-v0.8.1
  published `2026-12-25T09:44:31Z` as Latest Stable (`draft=false`,
  `prerelease=false`); all five assets downloaded and verified against
  `SHA256SUMS`.
- Pages run `51764941249` succeeded; live site shows v0.8.1.
- Issue #9 reply posted: https://github.com/thicking/kdockw/issues/9#issuecomment-8062630580
  (issue remains OPEN pending reporter confirmation).
- KDE Store (corrected 2026-12-25): existing KDockW card **2382610**
  (https://store.kde.org/p/2382610/) verified via OCS API, owner `thicking`,
  currently version `0.8.0`; record `2376676` is Krema (`isac322`) and is
  unrelated. No new card created; v0.8.1 update packet prepared and awaiting
  owner authentication. Details: `docs/qa/kde-store-2382610-2026-12-25.md`.
- Final report: `docs/qa/v081-release-2026-12-25.md`.
