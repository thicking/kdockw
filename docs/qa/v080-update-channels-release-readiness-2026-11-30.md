# v0.8.0 Update Channels — Release Readiness

Date: 2026-11-30

Scope: implementation audit for Stable/Beta update channels and the remaining
v0.8.0 release gates. This is not a release authorization.

## Candidate state

- Branch: `feat/v080-update-channels`
- Base: `a2169c7`
- Staged diagnostic ELF: `build/v080-diagnostic-release/stage/bin/kdockw`
- Version: `0.8.0-dev`
- GNU Build ID and SHA-256 are recorded in
  `docs/qa/v080-update-channels-2026-11-30.md` after the final build.
- Preflight profile: `update-channel-review` (loopback-only synthetic catalog).
- Owner acceptance: **6/6 PASS on 2026-12-02**; accepted functional SHA
  `9abafe0`.
- Stable v0.7.2 is not stopped by this audit.

## Implemented

- `UpdateChannel` KConfig setting with Stable default for stable/internal-dev
  builds and Beta default for public beta/RC builds.
- Stable/Beta filtering of the GitHub Releases list, including draft,
  prerelease, inconsistent-flag and arbitrary-tag filtering.
- SemVer 2.0.0 precedence, including numeric prerelease identifiers and build
  metadata, with `-dev` below public prereleases.
- `per_page=100` catalog requests, bounded pagination and first-page ETag
  reuse.
- Channel UI, beta warning, full `v`-prefixed release display, beta
  notification text and no-downgrade behavior.
- Synthetic channel fixture for diagnostic manual testing.
- Tests: Production 317/317, Diagnostic 324/324; one unrelated hittest flake
  was observed in the first full diagnostic run and passed when rerun alone.

## Version and package audit

`KDOCKW_VERSION` remains the source of truth. The application string can carry
a beta suffix; CMake's numeric project version uses its core. Proposed package
forms:

| Release | Debian | RPM |
| --- | --- | --- |
| `0.8.0-beta.1` | `0.8.0~beta.1-1` | `0.8.0-0.1.beta.1` |
| `0.8.0-beta.2` | `0.8.0~beta.2-1` | `0.8.0-0.1.beta.2` |
| `0.8.0-rc.1` | `0.8.0~rc.1-1` | `0.8.0-0.1.rc.1` |
| `0.8.0` | `0.8.0-1` | `0.8.0-1` |

`dpkg --compare-versions` and Fedora 45 `rpm.vercmp` confirm beta.2 < beta.10 <
rc.1 < stable and that stable upgrades the beta/RC package.

## Blocking release gaps

1. **Prerelease release automation.** `scripts/release_common.py` accepts only
   stable tags; `scripts/release_github.py` creates/publishes without setting
   the GitHub `prerelease` flag; source-version checks expect one literal
   version across CMake, AppStream, RPM and Debian metadata. The tooling must
   add beta/RC parsing, the package-version mapping above, and `prerelease=true`
   while preserving the latest stable release as Latest before a public
   `v0.8.0-beta.1`.
2. **Owner manual acceptance** — completed 2026-12-02, 6/6 PASS.
3. **Real GitHub validation.** No beta/RC tag or GitHub Release was created;
   only local synthetic catalogs were tested.
4. **Package builds and Distro E2E** for a beta package were not run.
5. Panel Inherit owner acceptance is now complete (Issue #4, 6/6 PASS).
   Background Rendering reporter data and Always Visible VM acceptance remain.

## Non-blocking gaps

- Full DEB/RPM package builds and install/upgrade checks.
- Real Plasma notification visual check for a beta release.
- Multi-monitor and fractional-scaling regression checks.
- `clang-format` is unavailable in this environment; not verified.

## Status

Stable & Beta Update Channels is **Review** after implementation and automated
verification. Integration & Release remains **TODO**; v0.8.0 remains
In-Progress. No tag, release, package publication or production configuration
change is part of this audit.
