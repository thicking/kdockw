# KDockW — hittest media-popup stabilization, 2026-12-07

## Scope and status

This record covers the test-only stabilization of the intermittent
`kdockw_hittest_tests` media-popup failure that blocked the v0.8.0-beta.1
release gate, and the separate documentation-only closure of the notification
badge Known Issue. No application behavior, notification code, version, tag or
publication channel was changed. No push, merge, tag or GitHub Release was
performed.

All native graphics verification ran in the dedicated Debian 14 VM
(`debian14`, Plasma 6.7.4/KWin 6.7.4, Qt 6.11.2). The host Plasma session and
the host stable KDockW were not started, stopped or modified.

## Root cause

The failing test cached the media widget scene rectangle, then used its center
for a synthetic authoritative Wayland pointer sample. The dock re-lays out its
delegates asynchronously after creating the media widget, so the cached
rectangle could be stale by the time the sample was sent. Observed evidence:
the cached `mediaBounds` differed from the current `returnBounds` after the
sample, for example `(11,239,48,40)` versus `(11,489,48,40)`, with
`hovered=0` and `mediaIndex=5`.

The failure reproduced on top, right and bottom edges and at the initial hover
assertion, not only after the popup. It is a test-synchronization race, not
evidence of a production magnification or hit-test defect.

Before the fix, the `[pointer-source] --order lex` scenario failed 5/10 runs.

## Fix

`tests/kwin/test_dock_hit_test.cpp` now waits for the actual media scene
rectangle to remain unchanged across event-loop turns, then samples the current
center. The wait is used before the initial authoritative sample and again
before the post-popup restore sample. The fix is test-only:

- no production code change;
- no assertion weakened or removed;
- no SKIP, disabled test, expected failure or automatic retry;
- no arbitrary sleep or timeout increase.

The stable-rect wait has a 120 ms quiet window and a 3 s ceiling. A timed-out
wait returns an empty rectangle and fails the existing `REQUIRE` immediately.

Patch: `.agent-work/sessions/hittest-stabilization-2026-12-07/patches/hittest-stable-geometry.patch`
(32 insertions, 2 deletions).

## Verification

### Targeted scenario

`kdockw_hittest_tests "[pointer-source]" --order lex` exercises all four edges
in one case:

- passed 3/3 immediately after the fix, 160 assertions each;
- then passed 100/100 stress runs (scenario logs `scenario-1.log` …
  `scenario-100.log`).

### Full hittest binary

`kdockw_hittest_tests --order lex` (three cases, 308 assertions):

- passed 30/30 full runs (`full-1.log` … `full-30.log`).

Combined targeted stress: 130/130 runs passed with zero failures.

### Full CTest

Final clean results on the fixed tree in the VM:

- Production Release: **321/321 passed**, 0 failed, 477.38 s.
- Diagnostic Release: **328/328 passed**, 0 failed, including
  `kdockw_wayland_launch_environment` executed with
  `KDOCKW_WAYLAND_INTEGRATION=1` and `WAYLAND_DISPLAY=wayland-0`, 478.82 s.

`kdockw_hittest_tests` passed in both full suites (16.96 s production,
15.93 s diagnostic).

Intermediate Production attempts are recorded for honesty:

- `-j2`: 320/321; `kdockw_integration_tests` was killed after 144 s. The VM
  had 1 GB swap full; this was memory pressure, not a test assertion.
- `-j1` first attempt: 320/321; `kdockw_integration_tests` hit its unchanged
  180 s timeout after 184 s. It passed isolated in 75.32 s.
- The leftover diagnostic KDockW candidate from the earlier native validation
  was stopped, freeing about 253 MB of swap. The final `-j1` run then passed
  321/321, with `kdockw_integration_tests` at 44.57 s.

The 180 s test timeout was not changed.

### Wayland launch environment

`kdockw_wayland_launch_environment` is diagnostic-only and exits 77 (CTest
SKIP) unless both `KDOCKW_WAYLAND_INTEGRATION=1` and `WAYLAND_DISPLAY` are set.
That is expected outside an explicitly requested live Plasma Wayland run, not a
test failure. It passed separately in 1/1 when exercised inside the VM Plasma
Wayland session.

## Notification badge closure

The owner confirmed on 2026-12-07 that the intermittent lingering notification
badge no longer reproduces and always clears correctly after all notifications
are read or dismissed. The badge card `2c7bca1645871167` is `done`; the
historical root cause remains unknown and the exact fixing commit cannot be
proven from the available history. The last badge-lifecycle changes are
`0778648` and `c87cbfb`. No notification code was changed in this task.

## Evidence

- Pre-fix red runs: `/home/stout/kdockw-v080-review-evidence/hittest-lex-*.log`
- Post-fix targeted runs: `/home/stout/kdockw-v080-review-evidence/hittest-fixed-*.log`
- Stress harness and logs:
  `/home/stout/kdockw-v080-review-evidence/hittest-stress/`
- Session state and patch:
  `.agent-work/sessions/hittest-stabilization-2026-12-07/`

## NOT VERIFIED

- Qt 6.10.2 versus Qt 6.11.2 behavior comparison; the VM runs Qt 6.11.2.
- A real owner-visible media-popup interaction in a live desktop session; this
  record verifies the automated Wayland pointer path only.
- A signed beta tag, Distro E2E on an exact beta candidate, or any publication.
