# DOWNLOADS-DND-CRASH-01 — DEB drag to terminal crash

Date: 2026-12-11
Branch: `fix/v080-stable-blockers`
Status: **Review** — no core/backtrace yet; diagnostic candidate prepared.
Priority: P0 / stable release blocker.

## Observed crash

Dragging a DEB from the Downloads Stack to a terminal crashed KDockW. The
owner reports that dragging other files worked before and that many other
drag scenarios were checked; only the DEB-to-terminal case reproduced.

### Evidence collected

- Kernel log, 16:24:04:
  `kdockw[2673389]: segfault at 0 ip 0000000000000000 sp ... error 14`.
  The systemd app scope ended with `status=11/SEGV`.
- PID `2731641` at 16:34:43 logged
  `KCrash: Application 'kdockw' crashing... crashRecursionCounter = 2`.
- `coredumpctl list`: **No coredumps found**. `kernel.core_pattern = core`,
  the app's shell core limit is 0, and no `core` file exists in the likely
  working directories.
- DrKonqi had no core (`No corefile found. Cannot resolve modules.`).
  No KDockW crash report was saved under `~/.cache/drkonqi/crashes`; DrKonqi
  only logged a Bugzilla resolution failure.
- `journalctl --user _PID=2673389` and `_PID=2731641` have been saved under
  `.agent-work/sessions/downloads-dnd-crash-01-2026-12-11/`.

### Exact binaries

- **16:24:04 crash (PID 2673389):** this process predates the 16:26:47 package
  install. The installed package at that time was the `fe98bd8` candidate
  (package Build ID `b3a7778fc4e6c391e072ab716087d28d5d068632`).
- **16:34:43 crash (PID 2731641):** this process started at 16:27:01, after the
  `badfbb5` package install (Build ID
  `835c7fa329de8e4fa2e949e4f8101b201f28445e`).
  Its QML came from the stale `~/.cache/kdockw/qmlcache` files written at
  15:49 (no `downloadsStackFanBackdrop`/`arcMode` symbols), i.e. the
  pre-FAN-01 drag code. The owner cleared that cache later; the FAN visual fix
  then appeared.
- Installed package version in both cases: `0.8.0~beta.4-1`. Version strings
  cannot distinguish the candidates; the Build IDs above do.

**The 16:24 crash happened on `fe98bd8`, before the FAN-01 QML was installed
or loaded, so the FAN-01 backdrop cannot be a prerequisite for the crash.**
The 16:34 crash ran the pre-FAN drag QML as well.

## Diagnostic trace — proven premature destruction

The owner reproduced with the diagnostic candidate and captured:

```text
106579.250  curved-drag-started
106579.518  popup-closed
106579.523  curved-card-destroyed (row 0 and the other cards)
            curved-drag-finished: absent
MIME: application/vnd.debian.binary-package
Icon: package-x-generic; thumbnail: false
ImageSource: image://icon/package-x-generic
```

The popup closed **268 ms after the native drag started**, its `onClosed`
cleared `curvedSlots`/`fanSlots`, and the card that owns the `Drag` proxy was
destroyed while the native `QDrag` was still active. No `dragFinished` was
ever delivered. This is the proven premature destruction of the drag source;
the exact faulting instruction of the original SIGSEGV is still not
backtraced, and the diagnostic process itself stayed alive.

`close-requested` was not logged, so our `closeWithAnimation()` was not the
closer. The popup window was closed by Qt/the compositor (window deactivation
or popup dismissal); the new `popup-window-active`/`popup-focus` logs and the
`NoAutoClose` policy during a drag will show the remaining trigger.

## Investigation

Checked so far:

- `DownloadsStackPopup.qml` drag sources: Fan/Curved/Grid cards use a hidden
  1×1 proxy with `Drag.dragType: Drag.Automatic`, `Drag.active` bound to the
  MouseArea drag, `text/uri-list` + `text/plain` mime data, and
  `Drag.imageSource` = thumbnail URL or `image://icon/<name>`.
- The native `QDrag` runs a nested event loop. The drag source window is the
  popup window. The popup's `onClosed` clears `fanSlots`/`curvedSlots` and
  destroys the card delegates; `closeWithAnimation()` can close the popup
  during/after a drag.
- The DEB icon is not a cached thumbnail; its drag image goes through the
  asynchronous `TaskIconProvider` introduced with the QIconLoader race fix.
  An uncached icon queues a GUI render and emits `iconReady()`, which bumps
  the global icon cache version.
- Kernel `ip=0` is consistent with a destructed object callback, but this is a
  hypothesis, not proof.

No root cause is claimed until a symbolized backtrace or lifecycle trace shows
it.

## Journal analysis on the fix candidate (run 167)

Nine drag operations were captured: curved/DEB 4, Fan/DEB 1, Grid/DEB 3,
curved/CSV 1. `active-drags` returned to 0 in all 9; `arc-clear-deferred`
fired 5 times.

| # | Mode/type | Start | Finish/cancel | Close/deferred | Counter |
|---|---|---|---|---|---|
| 1 | curved/DEB | 110450.332 | 110451.559 | close after finish (active 0) | 1→0 |
| 2 | curved/DEB | 110470.106 | handler (no log line) | close .286 active 1, deferred | 1→0 at .486 |
| 3 | curved/DEB | 110473.015 | handler (no log line) | close .267 active 1, deferred | 1→0 at .441 |
| 4 | curved/DEB | 110475.405 | handler (no log line) | close .661 active 1, deferred | 1→0 at .811 |
| 5 | grid/DEB | 110480.053 | 110480.432 | none | 1→0 |
| 6 | grid/DEB | 110481.784 | 110482.121 | none | 1→0 |
| 7 | grid/DEB | 110519.095 | 110519.803 | close .625 active 1, deferred | 1→0 |
| 8 | fan/DEB | 110500.265 | handler (no log line) | close .412 active 1, deferred | 1→0 at .623 |
| 9 | curved/CSV | 110557.881 | 110558.302 | close after finish (active 0) | 1→0 |

The four operations without an explicit `drag-finished`/`drag-cancelled` line
(2, 3, 4, 8) are a **logging-order artifact of the deferred clear**, not a
premature source destruction:

- `active-drags 0` is logged **before** the card-destruction events, and the
  destruction events carry `dragging: false`; the card-destruction handler is
  therefore not what decremented the counter.
- The only remaining decrement paths are the `Drag.onDragFinished` and
  `Drag.onActiveChanged` handlers, i.e. the native operation had already
  signalled completion/cancellation.
- Inside `arcDragFinished()`, `pendingArcClear` triggered `clearArcState()`
  synchronously; for Fan/Curved that destroys the delegates (and the card whose
  handler is still executing) before the handler's subsequent trace line, so
  the `drag-finished`/`drag-cancelled` line is never written.
- Operation 7 proves the mechanism: the deferred clear ran for the Grid case,
  but `clearArcState()` does not clear the Grid model, so the `grid-drag-finished`
  line survived.

No counters went negative or remained non-zero, no deferred clear stayed
pending (each closed operation destroyed its cards after the finish), and
`closePolicy` was 0 (NoAutoClose) during active drags and 17
(Escape|Outside) on every drag-free close. No `dragging: true` card destruction
appeared in the nine operations. The source lived until the native completion
or cancellation signal; the visible drop, Escape cancel, reopen and file-type
cases all passed.

The original SIGSEGV could not be symbolicated: no core, `coredumpctl` empty,
and DrKonqi could not resolve modules. This remains recorded.

## Fix

After the trace, `src/qml/DownloadsStackPopup.qml` now:

- counts native drags (`activeArcDrags`); each Fan/Curved/Grid proxy increments
  on `dragStarted`, decrements on `dragFinished`, and also on
  `Drag.active` becoming false (cancelled drag) with a per-card guard;
- defers the `fanSlots`/`curvedSlots`/`fanResult`/`curvedResult` clear in
  `onClosed` while a drag is active (`pendingArcClear`); the clear runs when the
  last drag finishes or is cancelled;
- sets `closePolicy: NoAutoClose` while a native drag is active and restores
  Escape/Outside afterwards;
- accounts for a card destroyed during a drag so the counter cannot leak;
- adds `popup-window-active`/`popup-focus` diagnostics for the close trigger.

The card, its `Drag` proxy, the delegate and the slot model now survive until
the native operation reports completion or cancellation. The fix is not
DEB-specific; it applies to every file and folder in Fan, Curved and Grid.

Regression tests in `tests/qml/tst_downloads_stack.qml`:

- `test_popupDefersArcClearWhileNativeDragIsActive` (Fan and Curved): a close
  during an active drag keeps the slots/cards; `arcDragFinished` then runs the
  deferred clear.
- `test_popupClearsArcStateImmediatelyWithoutDrag`: normal close still clears
  immediately.

## Previous diagnostic candidate

Commit `8ae5702f5a1d785875f9f5782555562d3dce859f` (local, not pushed):

- `src/qml/DownloadsStackPopup.qml`: lifecycle logs gated by
  `DockModel.taskDiagnosticsEnabled`:
  `[KDOCKW_DND_DOWNLOADS]` popup-opened / popup-closed / close-requested,
  press, drag-started (row, icon, mime, thumbnail, imageSource),
  drag-finished, fan/curved card destroyed, grid tile destroyed.
- `tools/kdockw-v070-dev-start`: the isolated diagnostic service gets
  `--property=LimitCORE=infinity`; no global core settings are changed. The
  service `WorkingDirectory` is the repository root, so a core is written
  there (or `core.<pid>` if the kernel setting adds it).

### Fix candidate

`build/v080-diagnostic-release/stage/bin/kdockw`, `0.8.0-dev`,
Build ID `28f3f796088ec0393fa78b0035e66543d99622f7`,
SHA-256 `751591fa45c4d4c57f08c6476334b5801141fc8add221e2ea8e42d652ff5f289`.
The previous diagnostic binary was
`1781d47c5564b4ba71762263ca2dc3b3a346c07a` / `ef692ef2…`.

Tests on the fix candidate: Production CTest **350/350**, Diagnostic CTest
**357/357**; `qml_tst_downloads_stack` includes the two new lifecycle tests.

## Reproduction and data collection

The owner must stop the running production dock first (the diagnostic launcher
refuses to start while any `kdockw` runs) and restore it afterwards:

```bash
# stop the production dock (owner action; do not leave it stopped)
pkill -TERM -x kdockw
# or use the session's normal launcher
tools/kdockw-v080-dev-start --profile ci-blockers-review --task-diagnostics
```

Then:

1. Open the Downloads Stack in Fan and in Curved.
2. Drag a DEB to Konsole. Note the exact moment: drag start, leaving the
   popup, entering the terminal, button release, or after the drop.
3. If KDockW crashes, collect:

```bash
journalctl --user -u kdockw-v080-diagnostic-release.service --since "10 min ago" > dnd-crash.log
cp diagnostics/v080-dev/logs/kdockw.log dnd-crash-qml.log
ls -l core core.* 2>/dev/null
file core core.* 2>/dev/null
gdb -batch -ex 'thread apply all bt full' \
    build/v080-diagnostic-release/stage/bin/kdockw core > dnd-backtrace.txt
```

4. Restore production:

```bash
tools/kdockw-v080-dev-stop-and-restore
```

If no core appears, report the `journalctl` trace; it contains the new
`[KDOCKW_DND_DOWNLOADS]` sequence (drag start/finish vs card destruction and
popup close).

## Comparative matrix (owner-run)

Use test files outside the user's Downloads directory. Do not install
beta.4/fe98bd8 in the system.

| Source | Terminal | Dolphin | Text editor |
|---|---|---|---|
| DEB | required | required | required |
| TXT | required | — | — |
| ZIP | required | — | — |
| PDF | required | — | — |
| RPM | required | — | — |
| PNG | required | — | — |
| Directory | required | — | — |

For each: Fan, Curved and Grid; successful drop, Escape cancel, and dragging
outside every accepting window.

## Not verified

- No symbolized backtrace or core was obtained.
- The crash was not reproduced in the local offscreen QML harness; a physical
  Wayland session is required.
- The exact trigger (drag start vs drop vs card destruction) is unknown.
- The DEB icon path through the async provider is a hypothesis, not proof.

## Owner acceptance

**8/8 PASS.** The owner confirmed: DEB drags correctly to Konsole; Fan, Curved
and Grid work; other file types drag correctly; DnD cancellation works; popup
reopen/close works; DOWNLOADS-FAN-01 is preserved; no repeated crashes.

**DOWNLOADS-DND-CRASH-01 — ACCEPTED / Done.**
**DOWNLOADS-FAN-01 — ACCEPTED / Done.**
**Owner acceptance — PASS.**

## Final gate history

- Full matrix `48951298534` on `b3c6ea5`: Debian 13 and Ubuntu 26.04 passed
  (222/21 and 230/13 + 12 + 1); Fedora 45 failed at startup with
  `/usr/bin/kdockw: symbol lookup error: /lib64/libKF6KIOWidgets.so.6:
  undefined symbol: _ZNK7KFormat14formatByteSize...`. The package built and
  installed; the failure is a KF6 KIO/KCoreAddons mismatch in the Fedora
  runtime image, not KDockW code.
- `ci-images.yml` force rebuild `48957570738` republished the Fedora
  runtime/builder images successfully.
- Fedora rerun `48958485203`: the library mismatch was gone. The main shard
  failed `SetFocus action missing from check box 'Use system color'`
  (`test_06_settings.py:807`); the two-output suite passed 12/12 and the
  three-output subset 1/1.
- Fedora rerun `48961010210`: the same `SetFocus` failure, now deterministic
  on the updated Fedora 45 image (Qt 6.11 no longer lists `SetFocus` in that
  check box's AT-SPI action names). The control still supports the standard
  AT-SPI Component interface.
- Test-only fallback: `invoke_atspi_action` now falls back to
  `node.queryComponent().grabFocus()` when the named action is absent; the
  following Space key, state and config assertions are unchanged. No product
  code was changed.
- Full matrix `48963976610` on `627b8a5`: Debian 13 and Ubuntu 26.04 passed;
  the Fedora 45 main shard reached `test_tzone001` and kdockw aborted with
  `SIGABRT` (exit -6). The two-output (12/12) and three-output (1/1) suites
  passed. The core showed `std::__glibcxx_assert_fail` with
  `std::clamp<double>: Assertion '!(__hi < __lo)' failed`, called from
  `computeDockZoomItems`.
- Root cause: when the zoom growth exactly filled both available rooms,
  `fitted == roomL + roomR`, but `fitted - roomR` can round one ulp above
  `roomL`. `std::clamp(fitted * leadingShare, fitted - roomR, roomL)` then
  received inverted bounds. Fedora RPM builds define `_GLIBCXX_ASSERTIONS`,
  so the precondition failure aborted the process. Debian and Ubuntu builds
  do not define it, and the visible result there was only a one-ulp geometry
  overshoot. The Settings MiniDock preview is the narrowest row and the
  practical trigger.
- Fix: compute `leadingMin`/`leadingMax` with the same `[0, fitted]` limits and
  use the upper bound when rounding inverts them. Added a unit regression with
  the failing room values and enabled `_GLIBCXX_ASSERTIONS` on the unit test
  target, matching Fedora. With the old expression the regression aborts with
  the same assertion; with the fix it passes. All zoom tests pass 24/24.
- Local full production CTest on the fix: 349/350, one isolated
  `MPRIS pause, track changes and player switching keep the widget stable`
  SEGFAULT in the parallel run. The same test passed 20/20 isolated runs; the
  MPRIS path is unrelated to the zoom change and the CI run is the recorded
  full-suite result.
- Full matrix `48967742310` on `2b4f63d`: Fedora 45 passed completely (main
  115/7 skip, two-output 12/12, three-output 1/1), so the zoom assertion fix
  is verified on the affected distro. Debian 13 and the Ubuntu 26.04 main and
  three-output suites passed. Ubuntu's two-output suite failed only
  `test_set008_monitor_mode_all_monitors_from_open_settings` when returning
  from two docks to primary: `pick(..., "Primary monitor only")` timed out on
  its AT-SPI checked-state query with `WebDriverException`. The product did
  switch: kdockw logged `Monitor mode changed: 1 -> 0`, the saved config no
  longer contained `MonitorMode`, and the failure screenshot shows the
  primary card selected. The relayed accessibility tree was unavailable
  while the second dock shell was destroyed. The test now clicks the card and
  verifies the applied setting plus the single remaining dock instead of the
  transient checked state; product code was unchanged.
- Test-fix validation on `2e061b7`: the targeted Ubuntu two-output scenario
  `test_set008_monitor_mode_all_monitors_from_open_settings` passed
  (`48970737314`), then Build & tests (`48970740965`) passed with CTest
  351/351 and release tooling 164 / 1 opt-in skip.
- Final full matrix `48971069396` on `2e061b7` — **SUCCESS** on all required
  targets: Debian 13 111 + 111 passed (10 + 11 skipped), Ubuntu 26.04
  115 + 115 passed (6 + 7 skipped) plus two-output 12/12 and three-output
  1/1, Fedora 45 115 + 115 passed (6 + 7 skipped) plus two-output 12/12 and
  three-output 1/1. Zero failed, zero errors, no core files, no SIGSEGV or
  SIGABRT. This includes the Fedora 45 run that previously aborted in
  `computeDockZoomItems`.
- Final Ubuntu 26.04 DEB from artifact `kdockw-package-ubuntu-26.04`:
  manifest commit `2e061b72c9f8d019da3073e79e79516cf2a8875b`, SHA-256
  `f75e966a284860382a6079d1199a350089dd365a64d376f6a7d0f3c6774e63c9`,
  Build ID `cf99f0a3be20e2cc7c0bda48bde06d36ba9f02a9`, version
  `0.8.0~beta.4-1`, 1,184,614 bytes. All runtime dependencies are satisfied
  on TUXEDO OS 24.04; the binary needs at most `GLIBC_2.34` and
  `GLIBCXX_3.4.29` (host: `GLIBC_2.39`, `GLIBCXX_3.4.33`), and
  `kdockw --version` runs offscreen.
  Delivered as
  `/home/stout/Downloads/kdockw-0.8.0-stable-candidate-2e061b7-ubuntu-amd64.deb`;
  the `badfbb5` and `fe98bd8` packages are kept.

## Status

Accepted. Final exact-SHA CI on `2e061b7` is green (Build & tests
`48970740965`, full Distro E2E `48971069396`) and the verified Ubuntu 26.04
DEB from that matrix is delivered to `~/Downloads`. No merge, version bump,
tag or release was performed as part of the defect work; the CI pushes are
the authorized stabilization gate.
