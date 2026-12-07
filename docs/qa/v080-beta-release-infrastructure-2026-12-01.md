# Beta Release Infrastructure

Date: 2026-12-01

Branch: `feat/v080-beta-release-infrastructure`

Base: `06d7100` (includes the docs-only Issue #5 investigation and packaging
commit `10ab7da`)

Commits: `4980ea0` (release tooling), `2b8b122` (Issue #5/readiness docs),
`fca1e88` (package build evidence). The final branch HEAD is reported in the
task hand-off.

Status: owner-accepted on 2026-12-07 and integrated into the v0.8.0-beta.1 release candidate. No tag or publication was performed by the infrastructure branch itself.

## Scope

Extend the existing GitHub release tooling for public beta and RC tags. The
implementation branch kept `KDOCKW_VERSION` at `0.7.2`; the later release
commit sets it to `0.8.0-beta.1`. The work covers tag parsing,
the full application version, native Debian/RPM package versions, GitHub
pre-release metadata, regression tests and safe local verification.

## Version model

| Release | Application / AppStream | Debian upstream | RPM Version / Release |
| --- | --- | --- | --- |
| `0.8.0-beta.1` | `0.8.0-beta.1` | `0.8.0~beta.1` | `0.8.0` / `0.1.beta.1` |
| `0.8.0-beta.2` | `0.8.0-beta.2` | `0.8.0~beta.2` | `0.8.0` / `0.1.beta.2` |
| `0.8.0-beta.10` | `0.8.0-beta.10` | `0.8.0~beta.10` | `0.8.0` / `0.1.beta.10` |
| `0.8.0-rc.1` | `0.8.0-rc.1` | `0.8.0~rc.1` | `0.8.0` / `0.1.rc.1` |
| `0.8.0` | `0.8.0` | `0.8.0` | `0.8.0` / `1` |
| `0.8.1-beta.1` | `0.8.1-beta.1` | `0.8.1~beta.1` | `0.8.1` / `0.1.beta.1` |

The source archive and extracted directory use the full version. GitHub
Releases for beta/RC use `prerelease=true` and `make_latest=false`; the prior
stable release remains Latest. Stable releases use `prerelease=false` and
`make_latest=true`.

## Code changes

- `scripts/release_common.py`: full SemVer tag/version parsing, beta/RC
  validation, Debian/RPM mapping, version precedence and stricter source
  metadata checks (CMake, AppStream, PO, RPM spec, DSC, Debian changelog).
- `scripts/release.py`: new read-only `versions` command that prints the
  application, Debian, RPM, source-asset and GitHub pre-release mapping.
- `scripts/release_github.py`: create beta/RC drafts with `--prerelease`, set
  `prerelease` and `make_latest` on publication, verify an existing release's
  flag and fail closed on a mismatch.
- `tests/version_mapping.cmake`: shared CMake mapping for the application,
  Debian and RPM forms, including development builds.
- `tests/check_version_metadata.cmake`: checks the mapped RPM Version/Release
  and full source version.
- `tests/check_stable_version_fixture.cmake`: normalizes stable, development,
  beta and RC checkouts before testing the reverse stable-to-development
  conversion.
- GitHub Actions audit: `.github/workflows/distro-e2e.yml` has no tag filter
  and is dispatched with `--ref <tag>`; the gate already binds
  `expected_sha` to the tag commit. A regression test now verifies that a
  `kdockw-vX.Y.Z-beta.N` tag is passed as the workflow ref. No workflow-file
  change was required for prerelease tags.
- Regression tests in `tests/release/test_release_core.py` and
  `tests/release/test_release_policy.py`, including a guard for the KSvg
  runtime dependencies from `10ab7da`.

## Packaging audit

Commit `10ab7da` is included in this branch. It requires `ksvg-imports` on
SUSE and `kf6-ksvg` on Fedora because the Panel Inherit QML imports
`org.kde.ksvg` at runtime. Debian/Ubuntu already declare
`qml6-module-org-kde-ksvg`. A release-policy regression test now guards these
runtime dependencies.

## Verification

- Python release suite: **164 tests run, 0 failed, 1 opt-in skip** (final audit 2026-12-07).
- CMake version metadata and mapping: **4/4 targeted tests passed**
  (`kdockw_version_metadata`, `kdockw_version_mapping`,
  `kdockw_version_metadata_stable`, `kdockw_distro_source_version`).
- Full production CTest on this branch: **312/312 passed**; the branch carries
  one additional mapping test beyond the historical 311 on this base.
- Final tooling audit 2026-12-07: 22/22 GitHub metadata tests, 6/6 version
  mappings, Debian and Fedora RPM ordering, Update Checker 13/13, KSvg policy
  5/5. The opt-in real-LFS test fails because the repository media are direct
  PNG blobs rather than LFS pointers; this is a fixture limitation.
- Temporary beta.1 and rc.1 source trees passed both
  `release_common.check_source_versions()` and
  `tests/check_version_metadata.cmake`; the stable/development fixture also
  passed when run against the beta tree.
- Version dry-run: all six requested tags produced the expected mapping:
  `0.8.0-beta.1`, `0.8.0-beta.2`, `0.8.0-beta.10`, `0.8.0-rc.1`,
  `0.8.0` and `0.8.1-beta.1`.
- Debian 13 package: `kdockw_0.8.0~beta.1-1_amd64.deb`; package metadata
  reports `Version: 0.8.0~beta.1-1`, the installed binary reports
  `kdockw 0.8.0-beta.1`, and `Depends` includes
  `qml6-module-org-kde-ksvg`.
- Ubuntu 26.04 package: `kdockw_0.8.0~beta.1-1_amd64.deb`; package metadata
  reports `Version: 0.8.0~beta.1-1`, the installed binary reports
  `kdockw 0.8.0-beta.1`, and `Depends` includes
  `qml6-module-org-kde-ksvg`.
- Fedora 45 package: `kdockw-0.8.0-0.1.beta.1.fc45.x86_64.rpm`; RPM metadata
  reports `Version=0.8.0`, `Release=0.1.beta.1.fc45`, the installed binary
  reports `kdockw 0.8.0-beta.1`, and the package requires `kf6-ksvg`.
- Debian ordering with `dpkg --compare-versions`: beta.1 < beta.2 < beta.10 <
  rc.1 < stable. RPM ordering with `rpm.vercmp` in the Fedora builder:
  `0.8.0-0.1.beta.1` < `0.8.0-0.1.beta.2` < `0.8.0-0.1.beta.10` <
  `0.8.0-0.1.rc.1` < `0.8.0-1`.
- The local packages were built from an exported temporary source tree whose
  version metadata was rewritten to `0.8.0-beta.1`. They are historical
  evidence, not artifacts of the final integration HEAD. No package was
  installed on the host.
- Package hashes:
  - Debian 13: `61e0dffbb9f8893f7d09d39f91e08a02df3f60b472207eeba5a540359a89651c`
  - Ubuntu 26.04: `4db1a91ac5d8270cea165aa460ce3881cc3149b6273764bf2135e3b81ed95e77`
  - Fedora 45: `47fb5cbd7deef7af9d0262bc5e5672c55ae21a43abe1d493c96853431945f9c5`

## Not verified

- A real signed beta tag and GitHub pre-release.
- Exact-SHA Distro E2E and the complete release gate.
- Real GitHub Latest state after a pre-release publication.
- A real beta package install/upgrade in a disposable target image; local
  package metadata and binary version were inspected, and version ordering
  was checked, but the full install/upgrade flow was not run as Distro E2E.
- An openSUSE package build; the `ksvg-imports` metadata is audited but only
  the Debian, Ubuntu and Fedora packages were built locally.
- Any `KDOCKW_VERSION` bump, tag, release or package publication.
