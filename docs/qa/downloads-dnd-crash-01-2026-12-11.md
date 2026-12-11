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

## Status

**Review.** The premature destruction is proven and fixed; the owner must
confirm that the DEB-to-terminal drag no longer crashes and that the drop still
reaches the terminal. The absence of a crash in the diagnostic run alone is not
accepted as proof. Push, merge, version bump, tag and release were not
performed.
