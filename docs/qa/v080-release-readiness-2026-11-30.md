> **Historical record.** Superseded by `v080-release-readiness-2026-12-01.md`. The owner subsequently deferred the Issue #5 Plasma panel compatibility mode beyond v0.8.0; it is not a release blocker.

# v0.8.0 — Release Readiness and Packaging Audit

Date: 2026-11-30

Scope: non-destructive audit while the owner is temporarily unavailable. No
release, tag, package publication or system package installation was performed.

## Candidate state

Combined diagnostic ELF (accepted v0.8.0 work + Panel Inherit #4):

- Staged path: `build/v080-diagnostic-release/stage/bin/kdockw`
- GNU Build ID: `d8cb8cf065ee6a01813535c43482efd22fa3856f`
- SHA-256:
  `a77e40ffd4b4937d8a2dd155733ad66a541639998cf1763cb27a74956504aeda`
- Profiles with isolated configs:
  - `panel-inherit-review`
  - `always-visible-review` (reproduction/diagnostic profile, not a fix)

Both profiles share the same ELF. Switching profiles uses separate
`diagnostics/v080-dev/profiles/<name>/kdockwrc` files and does not copy one
profile's settings into the other.

Always Visible #5 is **not included as a fix**: the full-edge request,
KWin work-area mechanics and the dock-first panel move were reproduced in
nested KWin 6.6.6, but no KDockW-only partial-reservation fix is proven. The
profile is provided for reproduction, not as an accepted change. The
recommended upstream change is to prioritize every Top/Bottom-anchored layer
surface, not only full-width horizontal panels, in KWin's placement order.

Stable v0.7.2 remains installed and running. Production configuration hash
remains
`48d3d333052880d8726e091fe38821f4e070e27bcccba5f6955c8fa0e05d8416`.

## Packaging audit — KSvg QML dependency

Panel Inherit imports `org.kde.ksvg` at runtime. It is not a C++ link
dependency, so no `find_package()` or `target_link_libraries()` change is
required. The test/CI image already has the QML module.

Verified package names using the project's prepared distro images and official
package indexes:

| Target | Runtime package | Verification |
| --- | --- | --- |
| Debian 13 | `qml6-module-org-kde-ksvg` | installed in `debian:13`; `plasma-workspace` depends on it; `debian.control` already lists it |
| Ubuntu 26.04 | `qml6-module-org-kde-ksvg` | installed in `ubuntu:26.04`; `plasma-workspace` depends on it; `debian.control` already lists it |
| Fedora 45 | `kf6-ksvg` | provides `.../qt6/qml/org/kde/ksvg/qmldir`; no installed package required it, so the RPM spec now requires it explicitly |
| openSUSE Leap 16.0 / Tumbleweed | `ksvg-imports` | package exists in the official repositories and provides the QML module; added to the SUSE spec branch |

Changes made in this audit:

- `packaging/obs/kdockw.spec`: `Requires: kf6-ksvg%{?_isa}` for Fedora and
  `Requires: ksvg-imports%{?_isa}` for openSUSE.
- `packaging/obs/debian.control`: explicit `qml6-module-org-kde-ksvg` was
  already present from the Panel Inherit change.

No minimum Qt/KF version was raised. No BuildRequires were added because the
QML module is not compiled or linked.

## Test and CI status

- Production CTest baseline on the integrated app code: **311/311**.
- Diagnostic CTest baseline: **318/318**.
- These results were obtained before the Always Visible investigation; the
  Only documentation and RPM metadata changed afterwards.
- The combined staged ELF was preflighted with both profiles:
  - `tools/kdockw-v080-dev-start --preflight-only --profile panel-inherit-review`
  - `tools/kdockw-v080-dev-start --preflight-only --profile always-visible-review`
- No full package build, Distro E2E or release gate was run in this audit.

## Release readiness checklist

### Blocking

1. **Panel Inherit #4** — owner visual acceptance in a real Plasma/Wayland
   session, including the Settings miniature and a custom Plasma theme.
2. **Always Visible #5** — decide whether to pursue the upstream KWin
   placement change or an agreed documented limitation. The reporter's exact
   6.3/6.7 session evidence is still missing; nested 6.6.6 only reproduces the
   dock-first order.
3. **Background Rendering #3** — reporter environment, config, background style
   and `[KDOCKW_BACKGROUND_RENDERING]` trace; remains blocked.
4. **Package builds** — build the DEB/RPM for Debian 13, Ubuntu 26.04 and
   Fedora 45 and verify `kf6-ksvg` / `ksvg-imports` resolves at install time.
5. **Distro E2E** — required target matrix in `tests/distro/release-targets.txt`.
6. **CI** — all checks green on the final head, including clang-format. The
   formatter is unavailable in this environment, so formatting is NOT VERIFIED.
7. **Release documentation** — move `[Unreleased]` to the release version,
   synchronize ROADMAP/ROADMAP.ru and publish user-facing release notes.

### Not blocking

- Multi-monitor and fractional-scaling checks remain NOT VERIFIED.
- Settings-window screenshot evidence for Panel Inherit was not captured; QML
  coverage exists.
- Additional popup/compositor pixel-alpha checks remain NOT VERIFIED.
- The owner can accept Panel Inherit and evaluate the Always Visible diagnostic
  profile independently.

## Status

Integration & Release remains **TODO**. v0.8.0 parent remains **In-Progress**.
Seven of eleven tasks are complete; Panel Inherit is Review, Background
Rendering is Blocked, Always Visible is Blocked, and Integration & Release is
TODO. No status is promoted to Done without owner acceptance.
