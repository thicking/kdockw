# HOVER-FREEZE-01 — magnification remains engaged after the pointer leaves the row

Status: **Accepted / Done** — owner confirmed on 2026-12-16 that the symptom
has not recurred after the primary-axis fix; the original mid-row/foreign-popup
cause remains unproven and is retained as a documented caveat
Date: 2026-12-12
Base: `2e061b72c9f8d019da3073e79e79516cf2a8875b` + local changes
Build: production/diagnostic QML tests, `0.8.0-beta.4`

## Report

During daily use of the production candidate a dock icon sometimes stays
magnified while a browser context menu is open. The owner confirmed:

- moving the pointer back over the dock always restores normal behaviour;
- magnification sometimes collapses without interaction;
- there is no stable reproduction yet;
- the whole GUI is not frozen.

## Code audit

### Hover and magnification path

1. `dockMouseArea` (`src/qml/main.qml`) tracks the pointer. In Wayland mode
   (`DockView.pointerSourceMode === 1`) its `onExited` is deliberately ignored;
   the authoritative input is `PointerFocusTracker` and
   `processAuthoritativePointerSample()`.
2. `processAuthoritativePointerSample()` converts `wl_pointer` surface samples
   into `trackPointer()`. A non-dock surface (`pointerSampleValid == false`)
   calls `_pointerLeft()`.
3. `trackPointer()` (`main.qml:1372`) sets `dockPanel.mouseX` for any sample
   inside the secondary-axis hover band. For a horizontal dock the band is
   only `panelTop - zoomExtension .. panelBottom`; there is no primary-axis
   x bound.
4. `resolveDockItemHit()` (`main.qml:1532`) resolves the icon under the
   pointer. If nothing matches, the reason controls whether zoom is released:
   `releaseZoom`, `outside-row-depth`, or an ordinary primary-axis gap.
5. `updateHoveredItem()` (`main.qml:1677`) clears `_zoomActive` only for
   `releaseZoom === true` or `outside-row-depth`; otherwise it keeps zoom
   active so small gaps between icons do not flicker.
6. `dockPanel.mouseInside` is
   `mouseX >= 0 && root._zoomActive && !root._dragActive`.
   `zoomAmount` (Classic `Behavior` or Spring controller) follows it.

### Proven stale-state path

The primary-axis hysteresis is not bounded at the row ends. A pointer just
beyond the first or last icon, but still inside the secondary-axis band:

- is not over any icon, so `hoveredIndex` becomes `-1`;
- does not match `outside-row-depth`, so `_zoomActive` stays `true`;
- keeps `mouseX >= 0`, so `mouseInside` stays `true` and `zoomAmount` stays 1.

The layout still uses the last `zoomCursor`, so the edge icon remains enlarged
by the Gaussian tail even though no icon is hovered.

Offscreen probe before the change (3 items, pointer 30 px past the last icon,
same vertical band):

```text
hoveredIndex -1
_zoomActive true
panel.mouseInside true
panel.mouseX 202
last icon currentScale 1.246 (at hover 1.593)
```

This is deterministic and matches the report: an icon stays enlarged while the
pointer is next to the dock (for example on a context menu) until the pointer
leaves the secondary band or re-enters an icon.

### Related paths checked

- **Own context menu:** `DockContextMenu.open` sets `_menuHeld`, holds hover
  and hides the preview; on close QML reconciles from the compositor focus or
  calls `_pointerLeft()`. No stuck path found in the normal open/close cycle.
- **Foreign context menus / popup grabs:** the tracker's own `wl_pointer`
  receives compositor enter/leave and is independent from Qt's synthetic
  popup leave. A foreign grab that never produces a leave would still leave
  `mouseX`/`_pointerOnDock` stale; this remains unproven and needs a trace.
- **`_hoverHeld` / `_hoverReconciling`:** a missed menu close or a reconcile
  that never runs would suppress `trackPointer()` and `updateHoveredItem()`.
  Normal QMenu `aboutToHide` and the 50 ms geometry refresh cover the current
  paths; no evidence of a stuck hold yet.
- **`_dragPending` / `_dragActive`:** `processAuthoritativePointerSample()`
  ignores samples while either is set. A lost release after a popup grab could
  in principle leave `_dragPending` set; not observed, and re-hover would not
  restore while it is set.
- **Window Preview retention:** `_pointerLeft()` intentionally keeps
  `mouseX`/zoom while a preview is visible, then `PreviewController` clears it
  when the preview hides. A preview that stays visible keeps zoom by design;
  no failure found in the normal close path.
- **Media-popup compact retention:** guarded by `_currentCompact...`,
  compositor focus and a valid pointer sample. The terminal icon in the report
  is a normal task, not the compact media widget.
- **Animation:** Classic uses one `Behavior` on `zoomAmount`; Spring uses
  `SpringZoomController`. `setTarget(..., 0)` restarts the 5 ms timer whenever
  the spring is not settled, including after a partial return. `synchronize()`
  is only called on mode changes, drag transitions, component start and entry
  re-anchor. No mechanism was found that stops the return animation with
  `amount` left above zero; a lost target update is downstream of the stale
  `mouseInside` state.
- **Last fix `2b4f63d`:** it only changes `leadingGrowth`/`trailingGrowth` at
  the one-ulp boundary when `fitted == roomL + roomR`. It does not touch
  pointer, hover, timers or spring targets. No causal link found; it is not
  considered the cause without evidence.
- **Whole GUI vs state:** owner interaction (menu remains responsive, re-hover
  works, delayed self-recovery) and the code path show a QML magnification
  state problem, not a blocked GUI thread. Formal proof can use the existing
  read-only IPC snapshot: a snapshot response during the freeze proves the GUI
  thread is alive.

## Local fix candidate

Bound the primary-axis hover retention to the row plus the normal inter-icon
gap (`max(4, effectiveIconSpacing)`). When the pointer is outside that envelope
and no icon/widget/popup candidate was hit, `resolveDockItemHit()` reports
`outside-row-primary` and `updateHoveredItem()` clears `_zoomActive`. The
zoom-out animation runs normally; there is no timer, watchdog or forced reset.

Regression coverage in `tests/qml/tst_dock_main.qml`:
`test_zoomReleasesBeyondPrimaryRowEdge` covers Classic and Spring, all four
screen edges, both ends of the row, and a custom 18 px inter-icon gap. It
reproduces the old state (pointer past the row end, secondary band still
inside) and requires `_zoomActive == false`, `mouseInside == false`,
`zoomAmount -> 0` and the icon returning toward rest.

Additional verification:

- 16 edge/end/mode combinations: pass.
- Full `qml_tst_dock_main`: pass, including fast Spring re-entry, separator and
  zone-boundary cases, and popup magnification cases.
- Full production CTest: 351/351 sequential. The parallel run's MPRIS
  failures are recorded separately in
  `docs/qa/mpris-parallel-test-investigation-2026-12-12.md`; the changed QML
  is not on the MPRIS path.
- Real Plasma/Wayland visual and owner acceptance: **NOT VERIFIED**.

## Diagnostic plan for a residual freeze

Do not enable this in the production candidate by default. Extend the existing
hover-diagnostic framework with a compact, environment-gated profile:

### Events (state transitions only)

- `hover-enter` / `hover-leave` with source: Qt MouseArea, Wayland tracker,
  menu close, preview close, pointer-source change, drag.
- `hover-index-changed`: old/new index, name, item rest/current geometry,
  `mouseX/Y`, `_pointerOnDock`, `_zoomActive`, `mouseInside`.
- `pointer-focus`: tracker `wayland-pointer-enter/leave`, stable surface ID and
  generation, focused window role (dock/preview/media-popup/other). The raw Qt
  `Enter/Leave/HoverLeave` stream is intentionally omitted in compact mode.
- `zoom-target`: spring/classic target, current amount, cursor, why it changed
  (enter, leave, menu, preview, drag, mode, rehit), not every frame.
- `animation-start` / `animation-settled` / `animation-cancelled`:
  monotonic timestamps, from/to amount, cause.
- `popup` / `drag`: `DockContextMenu.open`, preview visible/pinned, media popup
  state, `_mediaPopupHoldIndex`, `_dragPending`, `_dragActive`,
  `externalFileDragActive`.
- `input-region`: controller state remains available in the read-only snapshot;
  geometry updates are not written to the compact trace to avoid per-frame
  noise.
- `model/rehit`: rows inserted/removed/moved/reset, pending rehit, reconcile
  result.

Do not log every pointer motion or every spring tick. Keep the existing 16 ms
Qt-event throttle only for targeted diagnosis, not in the compact profile.

### Volume, privacy and operations

- Environment gated: `KDOCKW_HOVER_TRACE=1`, path under the diagnostic profile;
  no default file in production.
- Hard cap 2 MiB per file, keep one previous file, rotate/truncate on write;
  JSONL lines, private permissions, no global log.
- Reuse the existing local-socket snapshot (`marker-ipc`): a read-only
  `snapshot` request on the GUI thread returns pointer/focus/magnification
  state. A marker command records `freeze-observed` without moving the pointer.
- Reproduction: enable on an isolated diagnostic candidate, use the dock
  normally. On a freeze, first send `snapshot` and a marker, then collect the
  trace. If the snapshot returns, the GUI thread is alive and the bug is
  state-only; if it does not, collect thread/core evidence for a GUI freeze.
- No periodic forced reset, no watchdog and no synthetic pointer movement.

## HOVER_TRACE candidate

Implemented as an opt-in compact profile in the existing diagnostic
framework:

- `KDOCKW_HOVER_TRACE=1`;
- `KDOCKW_HOVER_TRACE_OUT=<jsonl path>`;
- `KDOCKW_HOVER_BUILD_ID=<ELF build id>`;
- `KDOCKW_HOVER_TRACE_PROFILE=<profile>` for the launcher record.

The compact profile keeps the existing magnification-state trace, hover
index changes, enter/leave, context-menu and drag state, Spring/Classic
animation start/settle/cancel, popup/preview state and Wayland focus events.
It suppresses the high-rate Qt input stream and pointer samples. The trace is
JSONL, owner-readable only, capped at **2 MiB** with one `.1` rotation. It is
off by default; there is no frame logging, watchdog or forced reset.

Read-only snapshot command while the candidate is running:

```bash
tools/kdockw-hover-snapshot --pid "$(systemctl --user show kdockw-v080-diagnostic-release.service -p MainPID --value)"
```

A freeze marker (before re-hovering):

```bash
tools/kdockw-hover-snapshot --pid "$(systemctl --user show kdockw-v080-diagnostic-release.service -p MainPID --value)" --marker freeze-observed
```

The snapshot is served on the GUI thread and does not poll, hit-test or change
state. A response proves the GUI thread is alive; the returned state identifies
whether `mouseX`, `_pointerOnDock`, `_zoomActive`, the popup hold, or the
spring target is stale.

Candidate: `build/v080-diagnostic-release/stage/bin/kdockw`, version
`0.8.0-dev`, Build ID `aa6143ea7f0e436c47a4bfdd2d2b2a6af36930ad`, SHA-256
`9ac9c578ac9943b3400244acf0db8e243be9eed21282d721626da5350b44c18a`.
Diagnostic CTest: **358/358** sequential; the expanded DockMain test and the
full QML DockMain suite pass.

Launch after the owner stops production (the launcher does not stop it):

```bash
tools/kdockw-v080-dev-start --profile hover-freeze-review --hover-trace
```

Restore production:

```bash
tools/kdockw-v080-dev-stop-and-restore
```

The command uses an isolated diagnostic profile and does not modify the
user's production configuration. Production was not stopped or restarted by
this investigation.

## Trace audit — 2026-12-14

Seven compact trace files from the diagnostic sessions were analysed
(2026-12-12 hover-freeze review, 2026-12-14 PERF-IDLE-01 NVIDIA run and the
owner's GPU acceptance session). Re-run with
`python3 .agent-work/sessions/hover-freeze-01-2026-12-12/analyze-hover-traces.py`.

| Check | Result |
| --- | --- |
| Events / trace files | 4192 / 7 |
| `freeze-observed` markers | **0** |
| `owner-marker` events | 2 (`perf-idle-a-startup` only) |
| Zoom active while the pointer is outside the dock, longer than 100 ms | **0** |
| Longest transient `zoomActive` + `mouseInside=false` sample | **7 ms** (released by the next event) |
| Spring animation start / settled / cancelled | **136 / 136 / 0** |
| Magnification hit tests with `fallbackApplied` | **0** of 1121 |
| Context menus captured | 2; closing the menu released zoom to target 0 within 1 ms |

Builds covered: `aa6143ea7f0e` (hover-freeze diagnostic candidate) and
`7928bde475be` (GPU acceptance candidate). The audit found no hung
magnification state in recorded use. It cannot prove that the original
intermittent symptom has no other cause.

Artifacts: `.agent-work/sessions/hover-freeze-01-2026-12-12/trace-audit-2026-12-14.txt`.

## Owner confirmation — 2026-12-16

The owner confirmed that stale magnification has not recurred after the
primary-axis fix (`a4b2802`, included in the v0.8.0 release). The task is
accepted and done. This acceptance does not prove that the original mid-row
context-menu scenario had no second cause: that scenario and the
foreign-popup-grab hypothesis were never reproduced or proven.

## Limitations

- The primary-axis fix is owner-confirmed on a real Wayland session; the
  original random context-menu freeze was not reproduced on camera. The owner
  reported no recurrence on 2026-12-16. The trace audit shows no hung state in
  the recorded sessions, which is supporting evidence rather than absolute
  proof of every possible cause.
- HOVER_TRACE is opt-in and only exists in diagnostic runs. Everyday use of the
  production package does not record a trace, so a future recurrence needs a
  diagnostic session with `--hover-trace` and a `freeze-observed` marker.
- The foreign-popup-grab hypothesis remains unproven. If the symptom recurs
  after this fix, the compact trace above is the next step.
- No production dock stop, Plasma/KWin restart, configuration change, push,
  merge, version bump, tag or release was performed.
