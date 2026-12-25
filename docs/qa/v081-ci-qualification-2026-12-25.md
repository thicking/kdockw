# KDockW v0.8.1 — CI qualification — 2026-12-25

Branch: `fix/v081-post-release` (baseline `main@9c12ef9`, v0.8.0).
No merge to `main`, no version bump, no release/tag, no GitHub Issue or KDE
Bugzilla reply. The accepted product tree is `baea416`; the final tested
candidate is `5c9a315c6471a0a7c766683a366a2de9552f91e9` (test-only CI setup fix
after `2a8edb8`; see below).

## Owner acceptance (completed 2026-12-25)

Candidate `baea416`, GNU Build ID `613f505985d667522df4794cad466605f347a118`:

- **DND-ICON-REG-01 — OWNER ACCEPTED / CI QUALIFIED:** 12/12 PASS in a real
  Plasma/Wayland session (running pinned reorder left/right/return/repeated,
  non-running pinned, Folder Stack/widgets, grouped windows, no duplicates,
  foreign icons, placeholders, flicker or delay; stable without Task Manager
  refresh).
- **ISSUE-09 — MITIGATION OWNER ACCEPTED / CI QUALIFIED / REPORTER
  CONFIRMATION PENDING:** 7/7 PASS (Application Launcher and Downloads Stack
  repeated open/close, fast switching, close by desktop click and another
  application click, transparency/blur correctness, no crash/hang).
- Combined owner result: **19/19 PASS**.

`git diff baea416..5c9a315 -- src tools .github CMakeLists.txt packaging CHANGELOG.md`
is empty; only `tests/kwin/test_dock_entry_reorder.cpp` differs after the
accepted commit (plus QA documentation). No production binary was rebuilt or
installed on the host; the installed production `/usr/bin/kdockw`, user
`kdockwrc`, and `branding/kdockw3.png` were untouched.

## Final tested candidate

- **Exact SHA:** `5c9a315c6471a0a7c766683a366a2de9552f91e9`
- **Product commit:** `baea416` (unchanged product code).
- **Commits after acceptance:**
  - `2a8edb8` — QA record for 19/19 owner acceptance (docs only);
  - `5c9a315` — test-only CI portability fix for
    `tests/kwin/test_dock_entry_reorder.cpp` (see initial CI failure below).

## CI images — run 51714094862 (SUCCESS)

https://github.com/thicking/kdockw/actions/runs/51714094862

Dispatched on `fix/v081-post-release` at `2a8edb8` with `targets=all`,
`force=true`. Since the only later change is a test source file and image
input files are unchanged, the resulting refs were used by the final exact-SHA
runs:

- ctest image: `ghcr.io/thicking/kdockw-ci:ctest-fedora-43-a90e5089daa2`
  (built and pushed in 2m15s);
- required runtime/builder images for `debian-13`, `ubuntu-26.04`, `fedora-45`
  built and pushed (debian 147s/108s, fedora 141s/111s, ubuntu 160s/125s);
- `vgem` module and prune jobs succeeded.

**CI-IMAGES-403 verification (from run logs):** all three distro runtime
builds attempted `https://invent.kde.org/sdk/selenium-webdriver-at-spi.git`
and received HTTP 403:

```
fatal: unable to access 'https://invent.kde.org/sdk/selenium-webdriver-at-spi.git/': The requested URL returned error: 403
```

Each build fell back to `https://github.com/KDE/selenium-webdriver-at-spi.git`,
fetched branch/commit `d45a21e8f1b3591dc921f0be85f1ecd834cbe413` into
`FETCH_HEAD`, passed the Dockerfile guard
`test "$(git rev-parse FETCH_HEAD)" = "${SWAS_COMMIT}"`, and completed the
image build. This proves both the fallback path and the pinned SWAS commit
identity; logs are retained in
`.agent-work/sessions/v081-ci-qualification-2026-12-25/logs/ci-images.log`.

## Build & tests — exact SHA 5c9a315 (SUCCESS)

https://github.com/thicking/kdockw/actions/runs/51716043818

- `Build & tests`: **367/367 CTest passed**, including all nested-KWin tests
  and the new `kdockw_dock_entry_reorder_tests` (**Passed 8.39s**); total CTest
  time 214.46s, job 5m31s.
- `Release tooling tests`: **164 tests OK, 1 skipped** (opt-in real-LFS test).

Initial run on `2a8edb8` (https://github.com/thicking/kdockw/actions/runs/51714537808)
failed only `kdockw_dock_entry_reorder_tests` (366/367 passed). The failure was
test setup, not a product regression:

1. `text-editor` icon is absent from Breeze/hicolor in the CI image; the test
   now uses `accessories-text-editor` (present in Breeze/hicolor; product icon
   resolution code unchanged).
2. The grouped application's expected launcher position was hardcoded to 0;
   it now follows the expected pinned task order after a reorder.
3. `settleAndCheck` checked presentation before queued non-Task rebuilds
   finished; it now waits/processes events and checks the settled state twice.

Assertions were not weakened or removed. The fixed test produced the second
successful run above.

## Negative control — isolated CI environment

Old product code `51eb2c7` (`baea416^`) plus only the test changes from
`5c9a315` (`tests/kwin/test_dock_entry_reorder.cpp` and the target
registration in `tests/kwin/CMakeLists.txt`) was tested in a temporary branch.
Temporary branch commit: `9d290f7f4451c7354504ff00b05813c62530d2e3`;
run: https://github.com/thicking/kdockw/actions/runs/51716073412
(the remote temporary branch was deleted after collecting the evidence).

- Build succeeded; 366 tests were built/executed.
- **Only `kdockw_dock_entry_reorder_tests` failed:** both test cases failed
  with 20 failed assertions, all on the DND invariant:
  - `taskPositions() == expectedPositions` — 14 failures;
  - `pinnedRowIds == expectedPinnedIds` — 6 failures.
- The other 365 tests passed; there were no build, compositor, icon or
  environment failures. This is a valid negative control: old code FAILS on
  the DND invariant, fixed code PASSES.

## Required Distro E2E — exact SHA 5c9a315 (SUCCESS)

https://github.com/thicking/kdockw/actions/runs/51716875314
(`targets=all`, `expected_sha=5c9a315c6471a0a7c766683a366a2de9552f91e9`).

| Target | Job | Main suite (2 shards) | 2-output | 3-output | Total passed |
| --- | ---: | --- | ---: | ---: | ---: |
| Debian 13 | 24m37s | 222 passed, 21 skipped | n/a | n/a | 222 |
| Ubuntu 26.04 | 31m39s | 230 passed, 13 skipped | 12 passed | 1 passed | 243 |
| Fedora 45 | 30m11s | 230 passed, 13 skipped | 12 passed | 1 passed | 243 |
| **Total** | | | | | **708 passed, 0 failed** |

Expected skips are multi-output cases run in their dedicated legs and Debian's
Qt < 6.9 native AT-SPI hit-rectangle cases (21 on Debian); no skip was caused by
QPainter/render-node failure (JUnit summary enforces this). Each target
verified 12 Russian settings translations in the built package. Package
artifacts uploaded by the run:

- `kdockw-package-debian-13`: `kdockw_0.8.0-1_amd64.deb`,
  SHA-256 `02f28bcf081fe2fd30bffa79ffc7fd394ee1babf96169da64c03d893413f28d2`;
- `kdockw-package-ubuntu-26.04`: `kdockw_0.8.0-1_amd64.deb`,
  SHA-256 `d76037d61cb3ba831a8c7b45453b9d7e251fefea14b8763a2cfb2df64e242595`;
- `kdockw-package-fedora-45`: `kdockw-0.8.0-1.fc45.x86_64.rpm`,
  SHA-256 `bd3083f3f2a289b33d43154843f44cf59e7a4a9991864078933f33bef4bd24e9`.

Each manifest records commit `5c9a315c6471a0a7c766683a366a2de9552f91e9`.
Distro E2E installs the package through the distro package manager into a
clean runtime image (`packages.sh kdockw`), so clean install and dependency
resolution were exercised on all three required targets.

## Local install and v0.8.0 configuration-preservation checks

Ephemeral rootless Podman containers, never installed on the host, using the
exact-SHA CI packages and released v0.8.0 packages in
`/home/stout/Downloads`. A synthetic `/root/.config/kdockwrc` was used; its
SHA-256 `4a3737fc67b92b81eb1e4e7e1a8eec65b7ac6c8a764a427f48de659bdf5f1c92`
was unchanged before and after in every path.

- **Debian 13:** clean install -> `kdockw --version` = `0.8.0`, candidate
  `/usr/bin/kdockw` SHA-256
  `ff34fe08759b69dadede9b252dcfb2c4a560843955bedea43a0d816478a5ee4e`;
  purge leaves no binary. Release v0.8.0 (`2050d5c...`) -> candidate overwrite
  updates binary hash, leaves `kdockwrc` unchanged.
- **Ubuntu 26.04:** clean install/remove PASS; candidate binary SHA-256
  `fa73a3a5b577064f658484f02770bfb1ac92f2b25bf0057b74ca577dd349b89b`;
  release v0.8.0 (`c3f0820...`) -> candidate overwrite preserves config hash.
- **Fedora 45:** clean install/remove PASS; package
  `kdockw-0.8.0-1.fc45.x86_64`, binary SHA-256
  `3ed2350070559be1c9b9742bc9180c3acdb1745103b7acd583ab039795557119`,
  Build ID `db87adb217a34306203798acf7d5118954c1b139`; v0.8.0 (`c5d80dd...`) ->
  candidate overwrite (`rpm -Uvh --replacepkgs --nosignature`, test package is
  unsigned) preserves config hash.

**Limitation:** by explicit instruction the version was not bumped; package
version remains `0.8.0-1` (`0.8.0-1.fc45.x86_64`). The v0.8.0 -> candidate path
therefore verifies same-version package replacement/overwrite and
configuration preservation, not a semver-ordered upgrade. The normal
version-bumped release package upgrade remains a release-preparation check.

## Residual risks / remaining pre-release steps

1. `fix/v081-post-release` is not merged into `main`; no version bump, release
   notes, tag, or GitHub Release was created. Release requires separate owner
   permission and the release skill.
2. A version-bumped package upgrade (e.g. `0.8.0-1` -> future `0.8.1-1`) should
   be included in release preparation; current validation covers same-version
   overwrite and config preservation.
3. ISSUE-09 is a KDockW-side mitigation; KDE bug 522547 reporter confirmation
   is pending (reply draft not posted). On KWindowSystem < 6.32 the upstream
   limitation for disabling blur on a still-visible popup remains.
4. CI image rebuild/publish and CI runs were performed on the GitHub-hosted
   infrastructure; local nested-KWin execution remains prohibited on the work
   host and was not attempted.
5. Temporary local CI runtime images/containers were removed after checks; the
   diagnostic candidate service was not stopped or restarted.

## Verdict

**READY** for v0.8.1 release preparation (CI-qualified): owner acceptance
19/19 PASS; exact-SHA Build & tests 367/367; release tooling 164 OK / 1 opt-in
skip; required Distro E2E 708 passed / 0 failed; negative control valid;
CI-IMAGES-403 fallback and pinned SWAS commit verified; package install and
v0.8.0 configuration preservation verified. Publication, merge, version bump
and tag remain intentionally pending separate owner authorization.
