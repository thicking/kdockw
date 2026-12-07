# v0.8.0 Stable & Beta Update Channels

Date: 2026-11-30

Branch: `feat/v080-update-channels`

Base: `a2169c7` (the v0.8.0 development branch containing the accepted
Application Launcher, Update Checker Scheduling, Panel Inherit Review state and
the other accepted tasks)

Status: **owner accepted 2026-12-02**, 6/6 PASS. Functional candidate: `feat/v080-update-channels` HEAD `9abafe0`.

## Existing architecture audited

Before this change, `ReleaseUpdateChecker` already:

- used `https://api.github.com/repos/thicking/kdockw/releases` (not
  `/releases/latest`);
- sent `Accept`, `User-Agent`, `X-GitHub-Api-Version`, `If-None-Match` and no
  GitHub token;
- handled HTTP 200/304, 403/429 rate limits, 404/5xx, timeouts, invalid JSON,
  empty catalogs and the 1 MiB response cap;
- selected the newest non-draft, non-prerelease `kdockw-vX.Y.Z` release;
- scheduled checks every three hours from `LastSuccessfulUpdateCheck`, retried
  transient failures after 15 minutes, handled logind resume, and deduplicated
  notifications with `LastNotifiedReleaseVersion`.

No second checker, notification subsystem or scheduling mechanism was added.

## Implemented behavior

### GitHub API

- Requests the list endpoint with `per_page=100`.
- Follows a same-endpoint GitHub `Link: rel="next"` for up to five pages and
  combines the arrays before selection.
- Keeps the first page's ETag. A 304 reuses the cached release, subject to the
  current channel.
- Applies the existing timeout, response-size, redirect, rate-limit, retry and
  error behavior to every page.
- Production still uses only the canonical GitHub endpoint. Loopback test
  endpoints remain restricted to diagnostic/test mode.

### Semantic Versioning

- Supports `X.Y.Z`, optional `v`, prerelease identifiers and build metadata.
- Uses SemVer 2.0.0 precedence: numeric identifiers compare numerically,
  numeric identifiers sort below alphanumeric ones, a shorter equal identifier
  list sorts lower, and a release without a prerelease sorts above its
  prereleases.
- Build metadata does not affect precedence.
- Internal `-dev` sorts below public prereleases, so `0.8.0-dev` does not
  outrank `0.8.0-beta.1`.
- `beta.01` and other leading-zero numeric identifiers are rejected.

Required ordering is covered by tests:

```text
0.8.0-beta.1 < 0.8.0-beta.2 < 0.8.0-beta.10 < 0.8.0-rc.1
0.8.0-rc.1 < 0.8.0-rc.2 < 0.8.0 < 0.8.1-beta.1 < 0.8.1
```

### Channel selection

Stable:

- only non-draft stable `kdockw-vX.Y.Z` releases;
- ignores every prerelease and every prerelease-flagged stable tag.

Beta:

- stable releases;
- public `beta.N` and `rc.N` prereleases;
- not drafts, alpha, nightly, dev, arbitrary suffixes or inconsistent
  `prerelease` flags.

The GitHub `prerelease` flag must agree with the tag. A beta published with
`prerelease=false`, or a stable tag published with `prerelease=true`, is
ignored rather than guessed. The newest allowed version is selected by
comparison, never by JSON order, publication date or tag string.

### Configuration

New `UpdateChannel` entry in the existing `[General]` KConfig group:

- `0` = Stable, `1` = Beta;
- default `0` in KConfig for old stable installations;
- absent key + installed public beta/RC -> Beta;
- absent key + stable or internal `-dev` -> Stable;
- explicit saved value wins;
- invalid values fall back to Stable without rewriting unrelated keys.

Changing the channel:

- saves through the existing KConfig/autosave lifecycle;
- clears an incompatible cached release and the catalog ETag;
- emits the UI change;
- performs one immediate check only when automatic checks are enabled and no
  request/rate-limit is active;
- does not show a notification merely because the configuration loaded.

### Settings UI

The existing **Update Checks** section in Settings → About now contains an
**Update channel** ComboBox with **Stable** and **Beta**, dynamic descriptions,
and a visible Beta warning. No modal confirmation was added. The available
release displays the full tag, for example `v0.8.0-beta.2`, and identifies a
pre-release. The installed version keeps its full suffix.

Russian catalog entries were added for the channel labels, descriptions,
warning, beta notification and pre-release status.

### Notifications

- Stable releases keep the existing “New KDockW version …” notification.
- Beta/RC releases use a pre-release title with the full `v…` tag.
- `LastNotifiedReleaseVersion` remains the only deduplication key.
- A channel change does not reset notification history.
- No update is downloaded or installed.

## Automated verification

- Production CTest: **317/317** (baseline 311; +6 new test cases)
- Diagnostic CTest: **324/324** (baseline 318; +6). The first full diagnostic
  run had one unrelated `kdockw_hittest_tests` pointer-timing failure; the
  isolated retry and the final full run passed.
- Existing Update Checker scheduling, rate-limit, ETag, timeout, notification
  and manual-check tests remain green.
- New tests cover:
  - SemVer precedence and invalid tags;
  - Stable/Beta catalog selection from an unordered synthetic catalog;
  - the full installed/channel/available no-downgrade matrix;
  - channel defaults for stable, beta and internal dev installs;
  - explicit channel persistence and invalid configuration fallback;
  - channel switching and one immediate check;
  - GitHub pagination and ETag retention;
  - QML selector, warning, live setting and Russian labels.
- Python launcher tests: **19/19**, including the synthetic channel fixture.
- `msgfmt --check --check-format`: passed.
- `git diff --check`: passed.

Logs are under `.agent-work/logs/` in this worktree.

## Diagnostic fixture

`update-channel-review` uses the existing loopback-only diagnostic launcher.
The mock serves this synthetic catalog:

```text
0.7.2 stable
0.8.0-beta.1 prerelease
0.8.0-beta.2 prerelease
0.8.0-rc.1 prerelease
0.8.0 stable
0.8.1-beta.1 prerelease
0.9.0-dev ignored development tag
0.9.0 draft
```

Expected selections: Stable -> `0.8.0`, Beta -> `0.8.1-beta.1`.

The fixture is local HTTP only on `127.0.0.1`; it does not replace DNS/HTTPS,
publish GitHub releases, install updates or touch production configuration.

## Version metadata and packaging audit

- `CMakeLists.txt` derives the numeric CMake `project(VERSION)` from
  `KDOCKW_VERSION` and compiles the full string into
  `KDOCKW_VERSION_STRING`, so a future `0.8.0-beta.1` string reaches the
  application and checker.
- Diagnostic builds still require a numeric `KDOCKW_DIAGNOSTIC_VERSION`; the
  channel candidate keeps `0.8.0-dev`.
- Debian ordering was checked locally with `dpkg --compare-versions`:

```text
0.8.0~beta.1 < 0.8.0~beta.2
0.8.0~beta.2 < 0.8.0~beta.10
0.8.0~beta.10 < 0.8.0~rc.1
0.8.0~rc.1 < 0.8.0~rc.2
0.8.0~rc.2 < 0.8.0
```

- RPM ordering was checked in the prepared Fedora 45 image using
  `rpm.vercmp`:

```text
0.8.0-0.1.beta.1 < 0.8.0-0.1.beta.2
0.8.0-0.1.beta.2 < 0.8.0-0.1.beta.10
0.8.0-0.1.beta.10 < 0.8.0-0.1.rc.1
0.8.0-0.1.rc.1 < 0.8.0-1
```

**Release automation gap:** `scripts/release_common.py` still accepts only
stable tags, source/version checks compare one literal version across CMake,
metainfo, spec, DSC and changelog, and `scripts/release_github.py` creates a
release without the GitHub `prerelease` flag. The existing release tooling
therefore cannot publish `v0.8.0-beta.1` correctly yet. This is a release
readiness blocker, not a blocker for the channel feature or the diagnostic
candidate. The proposed package mapping is Debian `0.8.0~beta.1` and RPM
`Version: 0.8.0` / `Release: 0.1.beta.1`, with the GitHub release marked
pre-release while the latest stable release stays Latest.

## Candidate

- Staged ELF: `build/v080-diagnostic-release/stage/bin/kdockw`
- Version: `0.8.0-dev`
- GNU Build ID: `d7e810d3c1097e30ddf77597498b6454553936a1`
- SHA-256:
  `17c9602241d0f4e70ff2cd278d1f235c1b37fc1b6739eca9a241d1869bb429fe`
- Profile: `update-channel-review`
- Preflight passed with stable v0.7.2 left running and production
  configuration unchanged.
- Launch command:

```bash
cd /home/stout/Documents/vibecoding/kdockw/.agent-work/worktrees/update-channels
tools/kdockw-v080-dev-start --profile update-channel-review
```

Stop and restore with:

```bash
tools/kdockw-v080-dev-stop-and-restore
```

## Manual acceptance checklist

1. Open Settings → About; confirm **Update channel** shows Stable by default.
2. Select Beta; confirm the description changes and the warning is visible.
3. Confirm the synthetic available version is `v0.8.0` on Stable and
   `v0.8.1-beta.1` on Beta after the mock check.
4. Select Stable again; confirm no beta version and no downgrade.
5. Confirm automatic checks disabled still allow manual checks but do not start
   channel-switch checks.
6. Restart the candidate; confirm the selected channel persists.
7. Confirm the notification for the beta fixture clearly identifies a
   pre-release and opens only the canonical release URL.
8. Confirm the production candidate still uses the real GitHub API and never
   installs updates.

## Owner acceptance — 2026-12-02

The owner accepted the Stable/Beta Update Channels on the
`feat/v080-update-channels` candidate (HEAD `9abafe0`), **6/6 PASS**, no
remarks:

1. Full version display — PASS.
2. Default channel — PASS.
3. Beta switch and warning — PASS.
4. Beta update check — PASS.
5. Return to Stable and filtering — PASS.
6. Setting persistence — PASS.

The accepted functional SHA remains `9abafe0`; subsequent documentation-only
commits do not change the accepted implementation.

## Not verified

- A real published GitHub beta/RC release. No tag or release was created.
- The existing release tooling cannot publish prerelease tags yet (see gap).
- Full DEB/RPM package builds for a beta version.
- Distro E2E and release gates.
- Real Plasma notification rendering for a beta release (the synthetic mock
  only exercises the checker and action path).
