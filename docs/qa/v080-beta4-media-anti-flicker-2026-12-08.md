# KDockW v0.8.0-beta.4 — Media Player anti-flicker

Date: 2026-12-08

## Acceptance context

The owner accepted PERF-01, PERF-02 and AP-06. All eight previous beta.4
tasks are Done: AP-01–AP-05 and PERF-01, PERF-02, AP-06.

This record covers the new MEDIA-01 defect and the diagnostic launcher
installed-version fix. The accepted appearance, magnification, Adaptive Dock
Sizing, Overflow and popup behavior are not being redesigned.

## MEDIA-01 — reproduction

While a browser plays a short notification sound, the dock Media Player widget
appears and disappears several times. The dock item row and dock length
change with it. Short notification sounds must not expose the automatically
shown media widget.

## Proven event path

The defect is in automatic **availability**, not in metadata or PlaybackStatus
handling alone:

1. A transient MPRIS service is added, or an existing browser player reports
   `Playing`.
2. `MediaPlayerController::addService()` / `onPropertiesChanged()` calls
   `updateAutomaticSelection()` and then `updateVisibility()`.
3. Before the fix, `updateVisibility()` set `m_available` immediately. DockModel
   forwarded that to `DockPresentationModel::setMediaPlayerAvailable()`, which
   rebuilt the row set and inserted the media widget.
4. The short sound ends as `Stopped`, or the browser removes the transient MPRIS
   service. `removeService()` clears the selection and `updateVisibility()`
   immediately set `m_available=false`; the widget was removed.
5. Repeated notifications repeat steps 1–4, producing visible flicker and
   repeated dock-length changes.

The existing `MediaPlayerStoppedHideTimer` did not cover the service-removal
case; it only delayed clearing a session that remained registered as stopped.

## Fix

Two asymmetric visibility timers were added in `MediaPlayerController`:

- **Show delay:** 2000 ms of continuous suitable playback.
- **Hide delay:** after no suitable session remains, the existing
  `MediaPlayerStoppedHideDelay` setting is used; its default is now 3 seconds.
  Explicit values in existing user configs are preserved.

Behavior:

- A short sound that ends before the show delay cancels the pending show and
  does not create a dock model row.
- Resuming playback before the hide delay cancels the hide.
- Playback/pause/track/artist/volume updates and an already visible widget are
  not delayed.
- A brief `Stopped`/`Playing` transition does not remove and re-add the widget.
- Switching the active player does not remove the widget while any suitable
  session remains.
- `MediaPlayerAutoVisibility=false` (manual visible mode) bypasses both
  timers and keeps the widget visible.
- `MediaPlayerShowPaused` continues to control whether a paused session is
  suitable and resumable.
- No new UI setting was added.

The existing stopped-session selection timer and the new visibility timer are
separate; both use the existing stopped-hide delay. No MPRIS data, playback
command, artwork, metadata or volume path is debounced.

## Regression tests

New tests in `tests/unit/test_mpris_backend.cpp` use the existing private D-Bus
MPRIS fixture and a real `DockPresentationModel` row set:

- 100 ms, 500 ms and 1000 ms short sounds stay below the default 2000 ms show
  delay.
- Continuous playback adds the widget once.
- Stopped playback keeps it for the configured delay, then removes it once.
- Brief stopped transitions cancel a pending hide.
- Pause/resume and track changes leave availability unchanged.
- Active-player/registration changes do not flicker; service removal and
  re-registration preserve the visible widget during the hide delay.
- Manual visible mode bypasses the debounce.
- A short notification does not create a presentation-model row; continuous
  playback creates one row and removal deletes it.
- Visibility timers are stopped in the controller destructor.

The tests assert both `MediaPlayerController::availabilityChanged` count and
actual `DockPresentationModel` row count, not only timer state.

## Launcher installed-version fix

`tools/lib/kdockw-stable-version.sh` detects the version reported by the
installed `kdockw` binary. The v0.8 start/restore wrappers use it only when
`KDOCKW_STABLE_VERSION` is not set. Existing path/version/restore safety checks
in the shared launcher remain in force. The old hard-coded v0.7.2 default no
longer requires a manual override on the beta.3 installation.

Tests:

- `test_kdockw_v080_launcher_reliability.sh` checks a valid fake installed
  version and rejects malformed output.
- The actual launcher preflight/restore was run without
  `KDOCKW_STABLE_VERSION`; it detected `0.8.0-beta.3`.

## Verification

- Production Release CTest: **342/342 PASS**
  - `.agent-work/sessions/v080-beta4-appearance/ctest-prod-media-final2.log`
- Diagnostic Release CTest: **349 tests, 0 failed, 1 opt-in skip**
  - `.agent-work/sessions/v080-beta4-appearance/ctest-diag-media-final2.log`
- `MPRIS` targeted suite: **19/19 PASS** (including the new visibility tests).
- QML `tst_media_player_widget`: **PASS**.
- QML `tst_media_player_settings`: **PASS**.
- QML `tst_dock_main`: **PASS**.
- Launcher reliability: **PASS**.
- `msgfmt`, docs SEO, `git diff --check`: PASS.
- `clang-format`: NOT VERIFIED (executable unavailable).

The private D-Bus fixture reproduces the MPRIS event sequence, but it is not a
live browser session. The real browser notification and visual acceptance
remain owner-run NOT VERIFIED.

## Candidate

- Version: `0.8.0-dev`
- Binary:
  `/home/stout/Documents/vibecoding/kdockw/build/v080-diagnostic-release/stage/bin/kdockw`
- GNU Build ID: `73908bfd4c561112e74274f27d42cb426bbd15d4`
- SHA-256:
  `2421890abf81a83ce0b8baac4f5f11768dd3a34299ffa52305392d2e6fb6e105`
- Profile: `diagnostics/v080-dev/profiles/appearance-polish-review`
- Production config: 6502 bytes, SHA-256
  `a2869d0087906697b9fb46d717bbaf0606b182bf4479fcd1af8db11ce2ff51f0`
- Profile matches production; preflight PASS.
- Installed beta.3 is active under `kdockw-v080-restored.service`; no
  diagnostic candidate is active.
- The agent did not launch the candidate.

## Launch and restore

The installed version is detected automatically; no manual
`KDOCKW_STABLE_VERSION=0.8.0-beta.3` is required. For an explicit baseline,
the variable still overrides detection.

```bash
cd /home/stout/Documents/vibecoding/kdockw

tools/kdockw-v080-dev-stop-and-restore
systemctl --user stop kdockw-v080-restored.service 2>/dev/null || true
mapfile -t units < <(systemctl --user list-units --type=service --state=running \
  --no-legend 'app-com.thicking.kdockw@*.service' | awk '{print $1}')
((${#units[@]})) && systemctl --user stop "${units[@]}"

tools/kdockw-v080-dev-start --profile appearance-polish-review --refresh-config
```

Use `--refresh-config` only for the first launch; omit it on restarts to keep
test settings. To capture MPRIS source/visibility details, add
`--task-diagnostics` (it enables media diagnostics as well).

Restore:

```bash
cd /home/stout/Documents/vibecoding/kdockw
tools/kdockw-v080-dev-stop-and-restore
```

## Manual acceptance

1. Open a browser page that produces a short notification sound, with no music
   playing. Confirm the Media Player widget does not appear for 100 ms, 500 ms
   or 1 s sounds, and repeated notifications do not change dock length.
2. Start continuous playback; confirm the widget appears after about 2 s.
3. Pause, resume, switch tracks and switch active players; confirm the widget
   does not disappear/reappear and controls continue to respond normally.
4. Stop playback or close the browser; confirm the widget hides after the
   configured stopped delay (default 3 s).
5. Repeat once with `MediaPlayerAutoVisibility` off; the widget stays visible.

## Remaining NOT VERIFIED

- Live browser MPRIS session timing and visual flicker acceptance.
- Real notification sounds from every browser/video site.
- Exact owner configuration variants with an explicit stopped-hide value.
- The previously accepted AP/PERF visual behavior was not redesigned, but the
  final candidate still requires the owner's combined visual acceptance.
