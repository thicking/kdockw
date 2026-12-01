# KDockW v0.8.0 — Release Readiness

Date: 2026-12-01

This record supersedes the 2026-11-30 release-readiness snapshot. The owner
later returned Issue #5 to v0.8.0 for the public beta; this record reflects that
decision. It does not authorize a release.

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
- Issue #5 remains open until results are confirmed.

The host-based Plasma harness remains retired. Any native reproduction or
acceptance must use a dedicated VM with full process, UID, IPC and runtime
isolation. No nested KWin or test `plasmashell` was started for this record.

## v0.8.0 status

- Adaptive Dock Sizing, Dock Overflow Protection, Downloads Stack, Stale Icon,
  Update Checker Scheduling, Trash Widget and Application Launcher
  Improvements are `done`.
- Stable & Beta Update Channels is `review` on
  `feat/v080-update-channels`; it is not merged or manually accepted.
- Panel Inherit (Issue #4) is `review`; owner visual acceptance is pending.
- Issue #3 remains `blocked` on reporter/compositor evidence.
- Issue #5 reservation modes are `review` on
  `feat/v080-always-visible-modes`; implementation and automated tests are
  complete, VM/manual acceptance is pending.
- Beta Release Infrastructure is `review` on
  `feat/v080-beta-release-infrastructure`.
- Integration Acceptance & Release Readiness remains `todo`.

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
The current `KDOCKW_VERSION` remains `0.7.2`; no beta version was prepared in
this branch.

## Release gate checklist

- [x] Issue #5 decision recorded and returned to the v0.8.0 release scope.
- [x] Roadmap, QA and PM Compass reflect the three-mode contract and keep Issue #5 open.
- [x] Issue #5 implementation and automated lifecycle/geometry tests completed
  (Production 320/320; Diagnostic 327/327).
- [ ] Issue #5 VM/manual acceptance of experimental mode and documented overlap limits.
- [ ] Stable & Beta Update Channels manually accepted and integrated.
- [ ] Panel Inherit owner visual acceptance.
- [ ] Issue #3 reporter evidence or an agreed non-blocking disposition.
- [x] Beta release tooling implemented and locally tested, including local
  Debian 13, Ubuntu 26.04 and Fedora 45 packages for `0.8.0-beta.1`.
- [ ] Beta release tooling owner-accepted.
- [ ] Owner authorizes the `0.8.0-beta.1` version bump.
- [ ] Release candidate passes full Production/Diagnostic CTest.
- [ ] Exact-SHA Distro E2E passes for Debian 13, Ubuntu 26.04 and Fedora 45.
- [ ] Signed tag verified with the pinned key.
- [ ] GitHub pre-release published and verified; previous stable remains Latest.
- [ ] Release notes, README, website and package references synchronized.

## NOT VERIFIED

- A real signed beta tag or GitHub pre-release.
- Distro E2E on an exact beta candidate.
- Real GitHub Latest state after a pre-release.
- Owner acceptance of the channel UI or beta infrastructure.
- A public package publication.

No push, merge, tag, GitHub Release, package publication or production
configuration change was performed.
