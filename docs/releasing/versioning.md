# KDockW versioning

KDockW's first standalone stable version was `0.1.0`. Starting with `0.3.0`,
KDockW release tags use the permanent `kdockw-vX.Y.Z` form (for example,
`kdockw-v0.4.3`). Historical Krema `v0.x.x` tags and release notes remain
unchanged and are not renamed or reused. The release tools continue to
recognize legacy `vX.Y.Z` tags so existing records remain verifiable.

The application version is read from `KDOCKW_VERSION`; the release tooling
binds checksums to the exact immutable source archive and package artifacts
verified for the GitHub Release. Checksums from older versions are never reused
for published artifacts.

## Source of truth

`KDOCKW_VERSION` in the top-level `CMakeLists.txt` is the single product-version
source. It is compiled into `KAboutData` and the `kdockw --version` output. The
numeric `project(kdockw VERSION ...)` value is derived from its `x.y.z` core
because CMake requires a numeric project version. AppStream records stable
releases without the `development` type; public beta and RC releases use the
full version and the `development` release type.

Release tooling checks the canonical value and generated metadata against the
signed release tag. A stable release is not considered published until its
tagged source passes the full Distro E2E gate and all GitHub assets are
verified. GitHub Releases is the only publication channel. From v0.3.2,
packages are built for the required targets in
`tests/distro/release-targets.txt`. The published v0.7.2 release passed the
required exact-SHA Distro E2E on Debian 13, Ubuntu 26.04 LTS, and Fedora 45.
Manual compatibility rows are not required gates or release assets.

## Package version forms

Package formats use their own spelling for development builds:

| Format | Stable example | Development equivalent | Rule |
| --- | --- | --- | --- |
| AppStream | `0.4.3` | `0.4.3-dev` | Stable releases omit `type="development"`; development builds include it. |
| RPM | `0.4.3` | `0.4.3~dev` | RPM accepts `~` in `Version` and sorts the prerelease before stable. |
| Debian | `0.4.3-1` | `0.4.3~dev-1` | Debian `~dev` sorts before stable; `-1` is the Debian revision. |

These mappings follow [RPM version rules](https://rpm.org/docs/4.20.x/manual/spec.html) and
[Debian Policy](https://www.debian.org/doc/debian-policy/policy.pdf). AppStream's
`development` release type and required date follow its
[release metadata specification](https://www.freedesktop.org/software/appstream/docs/sect-Metadata-Releases.html).

Public beta and RC tags follow the same SemVer sequence:

| Git tag | Application | Debian upstream | RPM Version / Release |
| --- | --- | --- | --- |
| `kdockw-v0.8.0-beta.1` | `0.8.0-beta.1` | `0.8.0~beta.1` | `0.8.0` / `0.1.beta.1` |
| `kdockw-v0.8.0-beta.2` | `0.8.0-beta.2` | `0.8.0~beta.2` | `0.8.0` / `0.1.beta.2` |
| `kdockw-v0.8.0-rc.1` | `0.8.0-rc.1` | `0.8.0~rc.1` | `0.8.0` / `0.1.rc.1` |
| `kdockw-v0.8.0` | `0.8.0` | `0.8.0` | `0.8.0` / `1` |

Debian `~` and RPM's leading release component make every beta/RC sort before
the final package. Beta.10 sorts after beta.2 in both package managers. The
release tooling does not yet implement this beta/RC mapping; the current
`TAG_RE`, source-version checks and GitHub publication path accept only stable
tags and do not set the GitHub `prerelease` flag. That gap must be closed before
the first public beta release.

These metadata mappings do not prove a binary package has been published. From
v0.3.2, the CI Distro E2E matrix builds and installs one package for each
required target in `release-targets.txt`; only artifacts from the full
successful matrix for the exact release commit are eligible for GitHub Release
uploads. `SHA256SUMS` covers the source archive and every package asset.

## Public beta and RC releases

Public pre-releases keep the full SemVer application version but use native
package-manager ordering:

| Release | Application / AppStream | Debian upstream | RPM Version / Release |
| --- | --- | --- | --- |
| `0.8.0-beta.1` | `0.8.0-beta.1` | `0.8.0~beta.1` | `0.8.0` / `0.1.beta.1` |
| `0.8.0-beta.2` | `0.8.0-beta.2` | `0.8.0~beta.2` | `0.8.0` / `0.1.beta.2` |
| `0.8.0-beta.10` | `0.8.0-beta.10` | `0.8.0~beta.10` | `0.8.0` / `0.1.beta.10` |
| `0.8.0-rc.1` | `0.8.0-rc.1` | `0.8.0~rc.1` | `0.8.0` / `0.1.rc.1` |
| `0.8.0` | `0.8.0` | `0.8.0` | `0.8.0` / `1` |
| `0.8.1-beta.1` | `0.8.1-beta.1` | `0.8.1~beta.1` | `0.8.1` / `0.1.beta.1` |

The source archive and its top-level directory always use the full application
version (`kdockw-0.8.0-beta.1.tar.gz` and `kdockw-0.8.0-beta.1/`). The RPM
`%global upstream_version` and `Source0` tag path also use the full version.
Debian's `~` and RPM's leading-zero `Release` make every beta/RC sort before
the final package. Numeric SemVer identifiers compare numerically, so beta.10
sorts after beta.2. The GitHub Release for beta/RC is marked `prerelease=true`
with `make_latest=false`; the latest stable release remains Latest. The final
stable release is published without the prerelease flag and becomes Latest.

The read-only mapping check is:

```sh
python3 scripts/release.py versions --tag kdockw-v0.8.0-beta.1   --tag kdockw-v0.8.0-rc.1 --tag kdockw-v0.8.0
```

This command performs no network or repository writes. It reports the
application, Debian and RPM forms, the source asset name and the GitHub
prerelease/latest decision. The release tooling still requires the version
bump, signed tag and full Distro E2E gate before publication.

Historical matrix note: v0.5.0 release packages targeted Debian 13 and Ubuntu
26.04 LTS; Fedora 45 was added to the required matrix later and is included in
the published v0.7.2 release. Arch Linux packaging was removed. Existing
signed tags and historical release assets remain unchanged.

The JSON and research files under `packaging/submissions/` and the local
Flatpak validation package are historical receipts for earlier Krema or
pre-release source snapshots. Their versions are evidence of those past checks,
not the current KDockW application version or package source.

## Attribution and licenses

The About copyright statement names Krema and KDockW contributors and says that
KDockW is based on Krema, originally created by Byeonghoon Yoo. Existing
file-level SPDX notices and the GPL-3.0-or-later and MIT-CMU license texts are
preserved; this project does not claim that all inherited code is owned by the
current KDockW maintainer. Historical Krema release notes remain in
[`docs/history/krema-changelog.md`](../history/krema-changelog.md).
