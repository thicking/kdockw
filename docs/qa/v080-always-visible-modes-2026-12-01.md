# Always Visible reservation modes — implementation and acceptance matrix

Date: 2026-12-01

Branch: `feat/v080-always-visible-modes` (base `4ffa376`; commits `5ee9f96`
implementation/tests, `25b9846` docs/roadmap/QA, `2a50aa4` evidence binding).
The final branch HEAD is reported in the hand-off.

Status: Review. Native VM acceptance is pending; no production integration or
release was performed.

## Implemented contract

| Effective mode | Visual DockView | Separate surface | Default |
| --- | --- | --- | --- |
| Standard | Existing positive exclusive zone | None | Yes |
| Plasma Compatibility (Experimental) | Zone −1 | Transparent, input-transparent Layer Shell reservation surface with positive zone | No |
| No Reservation | Zone 0 | None | No |

`ReserveScreenSpace=true` is required for both reserved modes.
`ReservationStrategy=0` selects Standard and `1` requests compatibility.
`ReserveScreenSpace=false` always means No Reservation, including when an old
configuration still contains strategy 1.

The visual dock keeps its existing full-edge visual role, full DockView,
launcher/preview popup parentage, edge trigger, tooltips, zoom and input mask.
The helper has no QML tree, no input, no keyboard focus, no activation and no
Task Manager entry.

## Lifecycle guarantees

- The requested and effective modes are separate.
- The visual positive zone is released before the helper is mapped; the helper
  is activated after the QQuickWindow frame that commits the visual zone.
- Changing back to Standard or No Reservation destroys the helper
  synchronously before restoring the visual zone.
- Changing edge, screen, output geometry or resting span destroys and recreates
  the helper; stale geometry is rejected.
- Lock/DPMS/screen-recovery suspends the helper before the visual surface is
  recreated.
- Unsupported platform, missing screen/output, zero resting span or helper
  initialization failure falls back to Standard with a diagnostic reason.
- The helper is created only for Always Visible; Auto Hide and Dodge retain
  their existing behavior.
- The resting span is published by QML from the rest-size panel, excluding
  zoom, tooltip and hover growth.

## Settings and localization

Settings → Behavior contains the existing **Reserve screen space** switch and
the new **Plasma panel compatibility (experimental)** switch. The latter is
shown only for Always Visible with reservation enabled. A warning explains that
the mode is experimental, that overlapping panels can still be displaced, and
that KDockW falls back to Standard for unsupported configurations. Turning
reservation off writes `false`/`0`; re-enabling starts in Standard. English and
Russian strings are included.

## Automated verification

- New reservation controller tests: 7 cases / 56 assertions covering mode
  selection, no surface for None/hidden modes, ordering of release/acquire,
  no double positive zone, same-spec deduplication, unsupported/invalid
  geometry fallback, helper initialization failure, suspend and recreate.
- QML settings tests: three-mode behavior, warning visibility, live strategy
  write and Russian labels.
- Full Production CTest: **320/320**.
- Full Diagnostic CTest: **327/327**, including Russian QML localization and
  the reservation settings tests.
- Diagnostic candidate: `build/av-diagnostic/stage/bin/kdockw`, version
  `0.8.0-dev`, GNU Build ID
  `2b36f7c1b53c408943e32f0c4779f28ec7ccc235`, SHA-256
  `18935cc0428a24fe072f13d58a9bb9ce4144af2b185348b1fff957d088f50ec4`.
  Preflight with `reservation-modes-review` passed; stable v0.7.2 remained
  running.

Launch the candidate only in the isolated acceptance VM:

```sh
cd /home/stout/Documents/vibecoding/kdockw/.agent-work/worktrees/always-visible-modes
tools/kdockw-v080-dev-start --profile reservation-modes-review
# stop and restore:
tools/kdockw-v080-dev-stop-and-restore
```
- `msgfmt`, documentation SEO and `git diff --check` are run before hand-off.
- The native diagnostic candidate is prepared with the
  `reservation-modes-review` profile; preflight only.

## Manual acceptance matrix (dedicated VM only)

Use a disposable VM with an isolated UID, own runtime directory, own D-Bus and
Wayland session. Never use the host session or the retired host harness.

### A. Baseline and configuration

- [ ] Fresh config: Always Visible + Standard + Reserve on. Verify a maximized
  window ends above the dock; no helper surface appears in Task Manager,
  Alt+Tab or screen capture.
- [ ] Existing config without `ReservationStrategy`: behavior is unchanged,
  Standard is effective and the key is not rewritten on load.
- [ ] No Reservation: maximized windows extend under the dock; no positive zone.
- [ ] Auto Hide and Dodge: behavior is unchanged; no helper is created.
- [ ] Toggle Standard → Experimental → No Reservation → Standard while the
  dock is mapped; verify one positive owner at every step and no stale
  reservation.

### B. Reporter-shaped layout

- [ ] Left Always Visible dock with a non-overlapping floating top-left Plasma
  panel. Compare Standard and Experimental in both map orders.
- [ ] Short dock centered on the edge: panel stays at x=0/top position while
  maximized work area shrinks by the reservation depth.
- [ ] Restart the dock; verify the panel position, maximize area, mode and
  reservation persist and only one reservation surface exists.
- [ ] Panel-first and dock-first creation orders; close/reopen the panel and
  dock; verify no stale reservation or double zone.

### C. Known limitation / overlap cases

- [ ] Long dock that actually intersects a panel: document the overlap; do not
  claim automatic collision detection or a fix.
- [ ] Same-edge panels, corner panels, full and finite panels; record which
  panel moves.
- [ ] Move/resize the panel while the dock is running; verify no crash,
  input capture or stale reservation and that fallback remains safe.
- [ ] Rotate the output, change DPR, move the dock to each edge, add/remove a
  monitor and change the primary output. Verify the helper is pinned to the
  correct output and released on the old one.
- [ ] Lock/unlock, DPMS off/on, suspend/resume and dock restart. Verify the
  old reservation does not survive and a maximized window returns to the
  correct geometry.

### D. Input and existing functionality

- [ ] Click, wheel, touch, drag-and-drop and context menus pass through the
  reservation strip; the helper receives no focus or Task Manager entry.
- [ ] Dock icons, launcher, Downloads/Folder/Overflow stacks, previews,
  tooltips, keyboard navigation, drag reorder and edge trigger still work in
  all three modes.
- [ ] Panel Inherit/KSvg background, shadows, floating gap and window gap render
  correctly.
- [ ] Update checker and notification badges work; no settings/notification
  regression.

### E. Fallback

- [ ] Force unsupported/missing screen geometry or helper initialization
  failure; verify Standard reservation is restored, the helper is gone and the
  reason is recorded in the trace.
- [ ] Verify fallback does not write a different user preference and does not
  silently enable No Reservation.

## Known limitations

- An overlapping foreign panel can still be displaced.
- Exact reporter behavior on Plasma 6.3/6.7 is not reproduced.
- Native dock-first, output transitions, same-edge stacking, touch/DnD input
  transparency and popup interaction require VM verification.
- An experimental option cannot excuse stale reservations, hidden input
  capture or uncontrolled overlap.

## NOT VERIFIED

- Native KWin/Plasma behavior of the separate reservation surface.
- Input transparency, focus and Task Manager absence in a real compositor.
- All four edges, multi-monitor, fractional scaling, rotation and hotplug.
- Lock/DPMS/suspend lifecycle and actual maximized-window recovery.
- Reporter-specific panel arrangement and overlap behavior.
- Owner acceptance.
