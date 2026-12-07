# KDockW v0.8.0 — Release Readiness

Date: 2026-12-01 (updated 2026-12-07)

This record supersedes the 2026-11-30 release-readiness snapshot. The owner
later returned Issue #5 to v0.8.0 for the public beta; this record reflects that
decision. The owner authorized the public `0.8.0-beta.1` release on 2026-12-07.

## Issue #5 architecture decision

The owner reversed the earlier deferral:

- Standard reservation remains the default and no-reservation remains available.
- Plasma panel compatibility is an explicit experimental opt-in for Always
  visible docks.
- Implementation uses the prepared Sol plan and a separate reservation surface.
- Critical lifecycle, stale-reservation, input-interception and
  existing-functionality regressions are blockers.
- Unresolved foreign-panel overlap is documented; KDockW does not claim
  automatic detection of every panel intersection.
- Unsupported geometry or initialization falls back safely to Standard.
- Issue #5 is owner-accepted and `done`; results are confirmed.

The host-based Plasma harness remains retired. Any native reproduction or
acceptance must use a dedicated VM with full process, UID, IPC and runtime
isolation. No nested KWin or test `plasmashell` was started for this record.

## v0.8.0 status

- Adaptive Dock Sizing, Dock Overflow Protection, Downloads Stack, Stale Icon,
  Update Checker Scheduling, Trash Widget and Application Launcher
  Improvements are `done`.
- Stable & Beta Update Channels is `done`: owner accepted **6/6 PASS** on
  2026-12-02 on the `feat/v080-update-channels` candidate at `9abafe0`.
- Panel Inherit (Issue #4) is `done`: owner accepted **6/6 PASS** on the same
  candidate; the functional integration commit remains `becfa33`.
- Issue #3 remains `blocked` on reporter/compositor evidence.
- Issue #5 reservation modes are `done`: owner accepted the native VM result;
  a follow-up warning wrap fix `da6c10a` is included and verified.
- Ten of thirteen v0.8.0 workstreams are complete.
- Beta Release Infrastructure is `done`: owner accepted the final tooling audit
  on 2026-12-07.
- Integration Acceptance & Release Readiness remains `todo`.

## Owner acceptance — 2026-12-02

Candidate: `feat/v080-update-channels`, HEAD `9abafe0`.

- **Panel Inherit (Issue #4): ACCEPTED, 6/6 PASS**, no remarks: theme
  inheritance, style switching, transparency, live Plasma theme change,
  settings preview and popups.
- **Stable/Beta Update Channels: ACCEPTED, 6/6 PASS**, no remarks: full version
  display, default channel, Beta switch/warning, Beta check, Stable filtering
  and persistence.

Both functional tasks are `done` in PM Compass and the roadmaps. GitHub Issues
remain open until a release. Issue #5 was accepted on 2026-12-07 and its
experimental warning wrap fix is complete; Issue #3 remains `blocked`.

## Beta release infrastructure

The separate branch implements:

- public `beta.N` and `rc.N` tags with the full application version;
- Debian `X.Y.Z~beta.N`/`~rc.N` and RPM `X.Y.Z` / `0.1.beta.N`/`0.1.rc.N`
  package forms;
- GitHub pre-release publication with `prerelease=true` and
  `make_latest=false`, leaving the stable release as Latest;
- a read-only `release.py versions` dry-run command;
- CMake and Python regression tests for mapping, metadata and publication;
- a guard for the KSvg runtime dependency from `10ab7da`.

Details and results are in `v080-beta-release-infrastructure-2026-12-01.md`.
The final release commit sets `KDOCKW_VERSION` to `0.8.0-beta.1`; the
infrastructure branch itself kept `0.7.2`.

## Native VM validation — 2026-12-07

The Issue #5 candidate was rebuilt natively in the isolated Debian 14 VM
(Plasma 6.7.4/KWin 6.7.4). Standard, Plasma Compatibility and No Reservation
were exercised with four native panels:

- Standard dock-first displaced the top-left panel to x=76.
- Compatibility kept the top-left panel at x=0 with the same 76 px work-area
  reservation; the helper was Bottom-layer, input-transparent, non-focusable
  and absent from Task Manager.
- No Reservation left the work area at x=0.
- A maximized control window reached `[76,54,1164,746]`.
- Lock/unlock initially lost the helper and reservation. The local fix
  `6df0db8` re-evaluates the unchanged reservation on unlock; native retest
  restored both.
- The long-dock overlap (`overlap-compat`) remains a documented limitation.

VM candidate: `0.8.0-dev`, GNU Build ID
`5a26ed153c3a967b01e153bd2e39b0386d2c7eec`, SHA-256
`c7bfeae0948b9f63eb7f78e1e25e4f6202d5b8fcec4e21574d675f6cd863708b`.

Automated suites now pass on the stabilized tree. The earlier failure was a
test-synchronization race in `kdockw_hittest_tests`: the test used a cached
media rectangle before the dock finished its asynchronous layout. The test now
waits for the media scene rectangle to settle and re-reads it after the popup;
no assertion was weakened, no test was skipped, and no retry was added.
Evidence:

- Production Release CTest: **328/328 passed**.
- Diagnostic Release CTest: **335/335 passed**, including
  `kdockw_wayland_launch_environment` executed with
  `KDOCKW_WAYLAND_INTEGRATION=1` and `WAYLAND_DISPLAY=wayland-0` rather than
  skipped.
- Targeted media-popup scenario: **100/100** passed across all four edges.
- Full `kdockw_hittest_tests`: **30/30** passed.

Two intermediate Production runs were affected by VM memory pressure: one
integration test was killed under `-j2`, and one timed out under `-j1` while
the VM swap was full. The same test passed isolated in 75.32 s; after stopping
a leftover diagnostic KDockW candidate and freeing about 253 MB of swap, the
final `-j1` run passed 321/321 with the integration test at 44.57 s. The test
timeout was not changed. Details are in
`docs/qa/v080-hittest-stabilization-2026-12-07.md`.

Issue #5 is owner-accepted and `done`; the warning wrap fix (`da6c10a`) is
verified. UI-fix candidate: `0.8.0-dev`, GNU Build ID
`e3b3752a1eb98b80dbeb7e1c651e3918781c3da8`, SHA-256
`aa5583ad46b57529f5a083d93c6c1f526e4ef3ffa635d0b23281dc08e406e01c`.
The owner authorized the public beta release on 2026-12-07. Final integrated
release commit; local package builds, install/upgrade and native VM
smoke passed. Exact-SHA Distro E2E and publication are the remaining gates.

## Release gate checklist

- [x] Issue #5 decision recorded and returned to the v0.8.0 release scope.
- [x] Roadmap, QA and PM Compass reflect the three-mode contract and owner acceptance.
- [x] Issue #5 implementation, automated lifecycle/geometry tests, native VM
  acceptance and warning-wrap UI test completed. The full CTest hittest case
  was separately stabilized test-only and passed; no assertion was waived.
- [x] Issue #5 VM/manual acceptance of experimental mode and documented overlap limits (owner accepted 2026-12-07).
- [x] Stable & Beta Update Channels manually accepted (6/6, 2026-12-02).
- [x] Panel Inherit owner visual acceptance (6/6, 2026-12-02).
- [ ] Issue #3 reporter evidence or an agreed non-blocking disposition.
- [x] Beta release tooling implemented and locally tested, including local
  Debian 13, Ubuntu 26.04 and Fedora 45 packages for `0.8.0-beta.1`.
- [x] Beta release tooling owner-accepted 2026-12-07.
- [x] Owner authorized the `0.8.0-beta.1` version bump and publication.
- [x] Release candidate passes full Production/Diagnostic CTest: 328/328 and
  335/335, including the opt-in Wayland launch test.
- [ ] Exact-SHA Distro E2E passes for Debian 13, Ubuntu 26.04 and Fedora 45.
- [ ] Signed tag verified with the pinned key.
- [ ] GitHub pre-release published and verified; previous stable remains Latest.
- [ ] Release notes, README, website and package references synchronized.

## NOT VERIFIED

- A real signed beta tag or GitHub pre-release.
- Distro E2E on an exact beta candidate.
- Real GitHub Latest state after a pre-release.
- Final-HEAD package builds, install/upgrade and exact-SHA Distro E2E.
- A public package publication.

No push, merge, tag, GitHub Release, package publication or production
configuration change was performed.
