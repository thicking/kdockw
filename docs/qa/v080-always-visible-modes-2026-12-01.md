# Always Visible reservation modes — implementation and acceptance matrix

Date: 2026-12-01

Branch: `feat/v080-always-visible-modes` (base `4ffa376`; commits `5ee9f96`
implementation/tests, `25b9846` docs/roadmap/QA, `2a50aa4` evidence binding).
The final branch HEAD is reported in the hand-off.

Status: Done — owner accepted the native VM result on 2026-12-07. The
experimental warning text was subsequently wrapped in Settings → Behavior
(`da6c10a`) and verified visually and by a QML regression test. The unrelated
intermittent `kdockw_hittest_tests` media-popup case was separately stabilized
test-only on 2026-12-07; see
`docs/qa/v080-hittest-stabilization-2026-12-07.md`. No production integration
or release was performed.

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
  `4b5c395cdcf7c2e6f5651cc71ac33266feb08956`, SHA-256
  `d77f6702145ab10fbba7e7b661cc325d8cbad12a84d53e4af81b149e89c3aa94`.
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

## Native Debian 14 VM — 2026-12-07

The candidate was rebuilt natively inside the isolated Debian 14 VM
(Plasma 6.7.4, KWin 6.7.4, Qt 6.11.2, KF6 6.32, LayerShellQt 6.7.4,
llvmpipe). Source HEAD was `5d8ea48` plus the local unlock fix `6df0db8`.
The VM build produced a new candidate:

- path `build/v080-diagnostic-release/stage/bin/kdockw`;
- version `0.8.0-dev`;
- GNU Build ID `5a26ed153c3a967b01e153bd2e39b0386d2c7eec`;
- SHA-256 `c7bfeae0948b9f63eb7f78e1e25e4f6202d5b8fcec4e21574d675f6cd863708b`.

Native observations with four native Plasma panels and a left Always Visible
dock:

| Mode | Work area | Helper | Top-left panel |
|---|---|---|---|
| Standard, panel-first | `[76,54,1164,746]` | absent | x=0 |
| Standard, panel recreated after dock | `[76,54,1164,746]` | absent | **x=76** (reported defect) |
| Compatibility, panel-first | `[76,54,1164,746]` | `[0,206.5,76,441]` | x=0 |
| Compatibility, panel recreated after dock | `[76,54,1164,746]` | `[0,206.5,76,441]` | **x=0** |
| No Reservation | `[0,54,1240,746]` | absent | x=0 |

The helper protocol trace shows Bottom layer, scope `dock`, explicit Left
anchor, exclusive zone 76, size 76×441, keyboard interactivity 0, and an empty
`wl_region` input region. KWin reports the helper as `skipTaskbar`, with no
caption or focus. A maximized control window reached `[76,54,1164,746]`.
Short/long resting spans produced helper spans 174/441/633. The
`overlap-compat` long-dock case reproduced the documented overlap
(`83×22`-class) and is not claimed as collision detection.

Lock/unlock initially destroyed the helper and left the work area at x=0.
`DockView::handleScreenLockChanged()` now re-evaluates the unchanged
reservation on the kept-surface path (and after the recovery path). Rebuild
and native retest restored the helper and the 76 px reservation after unlock.
The local fix commit is `6df0db8`; a controller regression test was added.

Post-fix CTest in the VM:

- Production: **320/321**, one failure in the known intermittent
  `kdockw_hittest_tests` media-popup case.
- Diagnostic: **326/328**, the same hittest failure and one skipped Wayland
  launch test; the skipped test passed separately.
- Isolated hittest retries were inconsistent (different edges failed), so the
  full-suite failure is recorded rather than waived. No assertion was
  weakened.

Follow-up on 2026-12-07: the media-popup failure was traced to a cached media
rectangle sampled before the asynchronous dock layout settled. The test now
waits for the current scene rectangle and re-reads it after the popup. Final
CTest on the final integrated tree: Production **328/328** and Diagnostic **335/335**,
including the opt-in Wayland launch test. The targeted scenario passed
**100/100** and the full hittest binary passed **30/30**. The earlier counts
above are retained as the pre-stabilization snapshot. See
`docs/qa/v080-hittest-stabilization-2026-12-07.md`.

Owner acceptance was completed on 2026-12-07. The compatibility candidate was
later stopped on 2026-12-07 to free memory for the final full CTest; the four
native panels remain. Mode switch and expected geometry are in
`.agent-work/sessions/issue5-native-vm-2026-12-07/HANDOFF.md`.

### Settings warning wrap fix — 2026-12-07

The owner found one UI remark after acceptance: the orange warning under
**Plasma panel compatibility (experimental)** did not fit the Behavior page
width and was elided. The text was unchanged; `BehaviorPage.qml` now sets:

```qml
textItem.wrapMode: Text.Wrap
textItem.elide: Text.ElideNone
```

The warning renders on two lines and the full text is visible. Commit
`da6c10a` also adds a QML regression test that checks `Text.Wrap`,
`Text.ElideNone`, at least two rendered lines and no horizontal overflow.
Targeted Production and Diagnostic `qml_tst_reservation_settings` and
`qml_tst_settings_layout` pass.

UI-fix candidate: `0.8.0-dev`, GNU Build ID
`e3b3752a1eb98b80dbeb7e1c651e3918781c3da8`, SHA-256
`aa5583ad46b57529f5a083d93c6c1f526e4ef3ffa635d0b23281dc08e406e01c`.
Visual evidence:
`.agent-work/sessions/issue5-native-vm-2026-12-07/evidence/settings-behavior-final-clean.png`.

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
