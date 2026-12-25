# KDockW release process

## Publication scope

GitHub Releases is KDockW's only publication channel. Each release contains
the source archive, SHA-256 manifest, and packages built and tested by the
required Distro E2E matrix. Target IDs are listed in
`tests/distro/release-targets.txt`; the published v0.5.0 matrix was Debian 13
and Ubuntu 26.04 LTS. Fedora 45 passed the full Qt 6.11.2 Distro E2E for
v0.5.1 and is now a required release target. Older compatibility
targets remain available for explicit manual runs but are not release gates
or release assets.

KDockW v0.5.1 was published on 2026-11-13 from commit
`c8819342abc9156b65904726925670fbf2467975`. The final exact-commit Distro E2E
matrix passed in [workflow run 43433604968](https://github.com/thicking/kdockw/actions/runs/43433604968): Debian 13 (212 passed, 21 skipped),
Ubuntu 26.04 (220 passed, 13 skipped), and Fedora 45 / Qt 6.11.2 (220 passed,
13 skipped). Earlier failed candidate runs remain in GitHub Actions history; a
later final full run passed all required targets. The signed tag and five
published assets were verified at the
[v0.5.1 GitHub Release](https://github.com/thicking/kdockw/releases/tag/kdockw-v0.5.1).
Arch Linux is not a supported package target. Its packaging recipe and related
build/test support were removed; historical signed tags and release assets are
unchanged.

KDockW v0.7.0 was published on 2026-11-21 from commit
`2819cb61b0ec441fe56fc643273d95d763855a55` with signed tag
`kdockw-v0.7.0`. The exact-SHA Distro E2E workflow [44794230126](https://github.com/thicking/kdockw/actions/runs/44794230126)
passed on Debian 13, Ubuntu 26.04, and Fedora 45. The public GitHub Release
contains the source archive, all three required packages, and `SHA256SUMS`;
release tooling verified every asset against the prepared context.

KDockW v0.7.1 was published on 2026-11-22 from commit
`e34a758a88f5cb7f542c9ea45f36db13826285c9`. The signed tag
`kdockw-v0.7.1` was verified with the pinned key and matches that commit. Exact-SHA
Distro E2E [44988948824](https://github.com/thicking/kdockw/actions/runs/44988948824),
Build & Tests [44988904252](https://github.com/thicking/kdockw/actions/runs/44988904252),
and CI Images [44988904165](https://github.com/thicking/kdockw/actions/runs/44988904165)
all succeeded. Production/Diagnostic CTest passed 246/246 and 250/250; owner
acceptance was 36/36. The public [GitHub Release](https://github.com/thicking/kdockw/releases/tag/kdockw-v0.7.1)
contains the source archive, Debian 13 and Ubuntu 26.04 DEBs, Fedora 45 RPM,
and `SHA256SUMS`; the publisher verified every asset against the release
context and the published checksum manifest.

KDockW v0.7.2 was published on 2026-11-25 from commit
`36e0c056f297c01a8222aa2e623e679922cb1664` with signed tag
`kdockw-v0.7.2`, verified using the pinned signing key. Exact-SHA Build & Tests
[45616429680](https://github.com/thicking/kdockw/actions/runs/45616429680),
Distro E2E [45616469456](https://github.com/thicking/kdockw/actions/runs/45616469456),
and Pages deployment [45616429802](https://github.com/thicking/kdockw/actions/runs/45616429802)
all succeeded. Production/Diagnostic CTest passed 246/246 and 250/250. Debian
13, Ubuntu 26.04, and Fedora 45 package and E2E jobs passed; the workflow's
Debian multi-output steps were skipped by its target policy. The public
[GitHub Release](https://github.com/thicking/kdockw/releases/tag/kdockw-v0.7.2)
contains the source archive, both DEBs, Fedora RPM, and `SHA256SUMS`; all four
archive/package hashes and the manifest hash were verified against GitHub's
published asset digests. PR #2 by `svan71` remains represented by its original
commit and was merged without squashing; the owner accepted Drop behavior 6/6.
The intermittent notification badge that could remain after a notification was
read or dismissed was a non-blocking Known Issue with unknown root cause at the
time of v0.7.2. The owner confirmed on 2026-12-07 that it now always clears
correctly; the historical note is retained. The exact fixing commit cannot be
proven from the available history; the last badge-lifecycle changes are
`0778648` and `c87cbfb`.

KDockW v0.8.0-beta.3 was published on 2026-12-08 from commit
`992d1373427f8e46ab227e6d4f18c93676a77374` with signed tag
`kdockw-v0.8.0-beta.3` (tag object
`367dfc20217f643d1ec1260ccdc0f44414d38c72`), verified with the pinned key.
Exact-SHA Distro E2E
[47916190736](https://github.com/thicking/kdockw/actions/runs/47916190736)
passed on Debian 13, Ubuntu 26.04 and Fedora 45, including the Ubuntu/Fedora
two-output suites and the three-output selected-subset test. Production and
Diagnostic CTest passed 328/328 and 335/335; the Python release suite passed
169 tests with one opt-in skip. The public
[GitHub Pre-release](https://github.com/thicking/kdockw/releases/tag/kdockw-v0.8.0-beta.3)
contains the source archive, all three required packages, and `SHA256SUMS`;
the publisher verified every asset against the prepared context, and stable
v0.7.2 remains the Latest release.

KDockW v0.8.0-beta.4 was published on 2026-12-09 from commit
`f367f86de4068c329850abca83f7772e0a9c2467` with signed tag
`kdockw-v0.8.0-beta.4` (tag object
`b2ed4881c7cb7fbc1a2057698d84126c295772f9`), verified with the pinned key.
The release commit was fast-forwarded to `main` without a merge commit.
Exact-SHA Build & tests
[48239181713](https://github.com/thicking/kdockw/actions/runs/48239181713)
passed Release tooling 164 tests with one opt-in skip and CTest 342/342.
Exact-SHA Distro E2E
[48239186521](https://github.com/thicking/kdockw/actions/runs/48239186521)
passed on Debian 13, Ubuntu 26.04 and Fedora 45; Ubuntu and Fedora also passed
the two-output suites and the three-output selected-subset test. The public
[GitHub Pre-release](https://github.com/thicking/kdockw/releases/tag/kdockw-v0.8.0-beta.4)
contains the source archive, all three required packages, and `SHA256SUMS`;
every downloaded asset matched the manifest and stable v0.7.2 remained Latest at that time.

KDockW v0.8.0 was published as the stable release on 2026-12-16 from commit
`360179e05d271fda50cfcfca382eea7d8fcf9514` with signed tag `kdockw-v0.8.0`
(tag object `2b96d6856eb6cff4c4621cb43f76e073497dc92d`), verified with the
pinned signing key. Exact-SHA Build & tests
[49769238761](https://github.com/thicking/kdockw/actions/runs/49769238761)
passed Release tooling 164 tests with one opt-in skip and CTest 363/363;
Distro E2E [49769245103](https://github.com/thicking/kdockw/actions/runs/49769245103)
passed on Debian 13 (222 passed, 21 skipped), Ubuntu 26.04 (230 passed,
13 skipped, plus two-output 12 and three-output 1) and Fedora 45 (230 passed,
13 skipped, plus 12 and 1), **708 passed with zero failures**. Production and
Diagnostic CTest passed 363/363 and 369 with one opt-in skip. Install/upgrade
validation covered beta.3, beta.4, 0.7.2 and the `cb259b1` candidate to 0.8.0
on all three targets. The public
[GitHub Release](https://github.com/thicking/kdockw/releases/tag/kdockw-v0.8.0)
is Latest with `prerelease=false` and contains the source archive, both DEBs,
the Fedora RPM and `SHA256SUMS`; every downloaded asset matched the manifest
and published checksums. The Trash widget contribution by `@svan71` is credited
in the release notes. Issue #3 remains open/blocked and is not claimed fixed.

KDockW v0.8.1 was published as the stable release on 2026-12-25 from commit
`2dd5f7ed7a0c661eb17bcbbde44e66bf038f4bcf` with signed tag `kdockw-v0.8.1`
(tag object `c7551bb8b35d3b8f339422cc029f42a087f8bd07`), verified with the
pinned signing key. Exact-SHA Build & tests
[51730364994](https://github.com/thicking/kdockw/actions/runs/51730364994)
passed Release tooling 164 tests with one opt-in skip and CTest 367/367;
Distro E2E [51730380372](https://github.com/thicking/kdockw/actions/runs/51730380372)
passed on Debian 13 (222 passed, 21 skipped), Ubuntu 26.04 (230 passed,
13 skipped, plus two-output 12 and three-output 1) and Fedora 45 (230 passed,
13 skipped, plus 12 and 1), **708 passed with zero failures**. Package install
and real `0.8.0 -> 0.8.1` package-manager upgrades preserving `kdockwrc`
passed on all three targets. Pages
[51764941249](https://github.com/thicking/kdockw/actions/runs/51764941249)
deployed the site. The public
[GitHub Release](https://github.com/thicking/kdockw/releases/tag/kdockw-v0.8.1)
is Latest with `draft=false`, `prerelease=false` and contains the source
archive, both DEBs, the Fedora RPM and `SHA256SUMS`; every downloaded asset
matched the manifest and published checksums. Issue #9 remains open pending
reporter confirmation after the mitigation reply posted on the release
([comment](https://github.com/thicking/kdockw/issues/9#issuecomment-8062630580)).

Catalog note (2026-12-25): the existing KDockW KDE Store card is
[2382610](https://store.kde.org/p/2382610/) (owner `thicking`), verified via
OCS API at version `0.8.0`; its v0.8.1 update packet awaits owner
authentication. Krema record `2376676` is unrelated and must not be edited.
Release-tooling debt: `prepare_submission_kit.py` still requires legacy
`vX.Y.Z` tags and `release_stores.py` still pins Krema record `2376676`
instead of card `2382610`; see `docs/qa/kde-store-2382610-2026-12-25.md`.

AUR, OBS, COPR, and Launchpad/PPA are inactive. Optional adapter scripts may
remain in the repository, but the release CLI's `all` selection means GitHub
only. No release preflight or gate may require credentials, accounts, projects,
or publication in those services.

## Beta and RC releases

Public beta and RC releases follow the same source, package, tag and GitHub
gates as a stable release, with these differences:

- the tag is `kdockw-vX.Y.Z-beta.N` or `kdockw-vX.Y.Z-rc.N`, and
  `KDOCKW_VERSION` keeps that full application version;
- AppStream uses the full version with `type="development"`;
- Debian uses `X.Y.Z~beta.N`/`X.Y.Z~rc.N`, while RPM uses
  `Version: X.Y.Z` and `Release: 0.1.beta.N`/`0.1.rc.N`;
- the source archive remains `kdockw-X.Y.Z-beta.N.tar.gz`;
- the GitHub Release is created with `prerelease=true` and
  `make_latest=false`, so the previous stable release remains Latest.

Use `python3 scripts/release.py versions --tag ...` for a read-only mapping
check before editing metadata. Do not tag or publish a pre-release until the
owner explicitly authorizes the version bump, the update-channel feature is
accepted, and the exact tag commit passes the required Distro E2E matrix.
The publisher verifies the existing release's `prerelease` flag and never
rewrites an incompatible release. A later stable release is published with
`prerelease=false` and `make_latest=true`.

## Source release

1. Start from a clean, current `main` checkout. Audit and test the accepted
   source changes before making the release commit.
2. Bump `KDOCKW_VERSION` and synchronize AppStream and package metadata for the
   required targets, plus documentation. Move the new user-facing entries from
   `[Unreleased]` into a dated version section in `CHANGELOG.md`.
3. Build Release and run the complete Release CTest suite, localization,
   desktop-entry, documentation, release-tooling, and packaging checks. Verify
   the compiled KI18n catalog inside each package at the installed locale path,
   and check that the installed executable resolves catalogs from its own
   prefix rather than a potentially stale catalog in another prefix.
4. Commit and push the release source to `main` without rewriting history.
5. Dispatch the required Distro E2E matrix with `targets=all` for the exact
   candidate commit. Every target in `release-targets.txt` must pass; the
   matrix builds and installs each package in its corresponding test image.
6. Create `kdockw-vX.Y.Z` as an annotated tag signed by the pinned project key.
   Verify the tag signature locally, then push the tag.

## GitHub Release

Run `scripts/release.py prepare` for the signed tag. The generated context binds
the source archive, commit, hash, and release notes to the tag. The existing
KDockW release banner is embedded using this stable GitHub Attachments URL:

`https://github.com/user-attachments/assets/47fe4b06-8469-4b48-8fed-cb9d5872ec4e`

Check the generated GitHub publication plan, then run `scripts/release.py
publish --channel github --execute`. Publication is blocked until the exact
tagged commit has a fully green Distro E2E matrix. The publisher verifies and
attaches the source archive, every expected required-target package, and
`SHA256SUMS` before making the Release public.

After publication, verify the public release state, tag-to-commit identity,
asset set, package versions, and every checksum. Never report a queued or
partial upload as complete.

## Inactive adapters

The OBS, COPR, and Launchpad/PPA adapters are retained for reference but
are not selectable through the main release CLI and are never invoked by the
KDockW release process. Their missing credentials or projects do not block a
release. Do not create external projects or upload there under this process.
