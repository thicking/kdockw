# KDockW v0.8.0 stable blockers — CI-CRASH-01, CI-ACRYLIC-01

Date: 2026-12-09

Feature-freeze work on `fix/v080-stable-blockers`. No version bump, merge, tag or
release was performed.

## CI-CRASH-01 — Debian 13 PREV-011 SIGSEGV

### Failure

- Scheduled Distro E2E run `48336711032`, job `148419784408`, attempt 1.
- SHA `e0f4c6e55cdd6a59544e6cb64ac91c34d00a4014`.
- `test_prev011_grouped_preview_surface_tracks_two_three_and_single_layouts[right]`
- KDockW exited with signal 11 during `wait_for_item()`, before the preview
  opened.
- JUnit: 221 passed, 21 skipped, 1 failed, 1 teardown error.
- Core: `core.QQuickPixmapRea.47271.1796831634`, `/usr/bin/kdockw`.
- Crashing thread: QQuickPixmapReader, LWP 47297.

### Root cause

The core was symbolized with the exact Debian 13 Qt 6.8.2 debuginfo:

```text
QIcon::~QIcon()                         qicon.cpp:802
QIcon::operator=                        qicon.h:192
ScalableEntry::pixmap                   qiconloader.cpp:943
QIconLoaderEngine::scaledPixmap         qiconloader.cpp:973
QIconLoaderEngine::pixmap               qiconloader.cpp:951
QProxyIconEngine::pixmap
QIcon::pixmap                           qicon.cpp:922
kdockw::TaskIconProvider::requestPixmap
```

The faulting instruction dereferences an already-invalid `QIconPrivate`.
At the same time the GUI thread was inside `QIconLoader::loadIcon()` /
`findIconHelper()` through Kirigami.

`QIcon`/`QIconLoader` are GUI-thread API. Qt documents that
`QQuickImageProvider::requestPixmap()` may be called by multiple threads and
requires a reentrant implementation. KDockW's provider called `QIcon::pixmap()`
from QQuickPixmapReader while the GUI thread also used the icon loader. In Qt
6.8.2, `ScalableEntry::svgIcon` is lazily assigned without synchronization and
`QIconLoader`'s global theme state has no mutex. `QIcon` copies share
`QIconPrivate` through implicit sharing, so copying an icon is not isolation.

### Fix architecture

- `TaskIconProvider` is now a `QQuickImageProvider::Image` provider.
- `requestImage()` — the worker-safe path — never resolves or rasterizes an
  icon. It only:
  - reads a bounded, mutex-protected `QImage` cache (16 MiB cost limit);
  - deduplicates concurrent requests for the same raster key;
  - queues one GUI-thread render and returns a transparent placeholder;
  - emits `iconReady()` after the GUI render is cached.
- All `QIcon::fromTheme`, `QIcon::pixmap`, normalization and fallback work is
  in `renderPixmapOnGui()` / `renderImageOnGui()`, guarded to the GUI thread.
- `requestPixmap()` remains a synchronous GUI-only helper for tests and
  non-QML callers; off-GUI calls are refused.
- QML refreshes once per batch via `DockView::bumpIconCacheVersion()`; the
  version query is excluded from the raster cache key, so a refresh does not
  re-render an already cached icon.
- The cache key includes icon identity, requested size, DPR and a cache
  generation. Theme/settings invalidation clears the cache and increments the
  generation; stale queued renders are discarded.
- Raw icon registrations only replace the QIcon cache when the artwork's
  `cacheKey` changes. No global revision changes existing icon cache keys.

### Verification

- Production CTest: **350/350 PASS**.
- Diagnostic CTest: **357/357 PASS** (plus the opt-in skips of the diagnostic
  build).
- Python release suite: **164 passed, 1 opt-in skip**.
- QML suites: passed as part of the full CTest runs.
- TaskIconProvider stress: **100 repeats of all 13 provider tests = 1300
  passes**, 149.29 s, maximum test-process RSS 107,276 KiB.
- New regression tests:
  - GUI-thread queued rendering returns a placeholder to the worker and a
    correct cached QImage after `iconReady`;
  - concurrent requests for the same icon at multiple sizes;
  - concurrent SVG theme requests at 32/48/96 px;
  - off-GUI `requestPixmap()` is refused;
  - provider destruction with a pending request is safe;
  - a burst of 600 distinct sources queues at most 256 GUI renders per pass,
    converges in three passes and then quiesces (no refresh loop);
  - a cache-generation change (the `KIconLoader::iconChanged` path) discards
    worker-cached rasters instead of serving stale pixels;
  - QML `DockItemZoom::test_iconSourceIsStableWhileZooming` shows that zoom
    transforms the raster and never changes `source` or `sourceSize`.
- `raster cache` is bounded to 16 MiB and the pending-render queue to 256
  entries. The worker path performs cache lookups only; no per-frame QIcon
  loading was introduced.
- Measured GUI-thread cost of the worst supported burst (600 unique
  icon/size renders, normalization off): 2.01 s wall time including 1.4 s of
  deliberate idle waits; test-process maximum RSS 103 MiB. That is roughly
  1 ms per icon on the GUI thread, spread over event-loop turns by the queue
  bound.

### Evidence

`.agent-work/sessions/ci-crash-01-2026-12-09/` contains the raw core, exact
binary, Qt debuginfo, GDB backtraces, artifacts and reports.

## CI-ACRYLIC-01 — Acrylic E2E expectation

The rerun of the failed Debian job (`148452697227`) did not reproduce
CI-CRASH-01: PREV-011 passed. It failed a different test:

`test_set004_acrylic_background_applies_live`

```text
acrylic tint should stay close to the panel colour:
(68.0, 59.0, 61.0) -> (200.025, 201.75, 203.525)
```

### Root cause

The comparison itself is correct: Acrylic must stay visually close to the
Panel Inherit surface. The capture was wrong. `inherited_panel()` treated any
flat band as proof that Panel Inherit had painted, but the previous Tinted
background is flat as well, so it could return the stale `#4b4144` sample
immediately after the style switch. The test then compared that stale Tinted
colour with the new Acrylic colour (the Plasma Header colour on the CI Light
scheme).

An intermediate attempt forced `AcrylicUseCustomColor=True` with
`AcrylicTintColor=#4b4144`. The full matrix disproved it: on all three
targets the CI panel is Light (`183,183,183`) while the forced Acrylic tint is
`#4b4144` (`67,59,61`), so the two surfaces genuinely differ and the
assertion correctly failed.

### Fix

- Reverted the fixture override; Acrylic keeps its documented AP-03 colour
  source (accent → custom Acrylic colour → Plasma Header colour).
- `inherited_panel()` now waits until the flat band has actually moved away
  from the Tinted colour (≥ 8 per channel) before it is used as the Panel
  Inherit sample. The tolerance and timeouts were not changed.

### Verification

Targeted Debian 13 run `48468954142` on `fac33f5`:
`test_06_settings.py::test_set004_acrylic_background_applies_live` —
**1 passed**.

## Crash diagnostics

The automatic collector previously searched manifests by the core filename's
process-name/PID fields. `%e` is the crashing thread's comm, so
`core.QQuickPixmapRea.<pid>` produced `matching_process_metadata=none` and
`gdb_status=executable-not-found`.

`tests/appium/core_metadata.py` now reads the authoritative PID, `fname` and
`psargs` from ELF `NT_PRPSINFO` and matches the PID against
`*.process.json`. The entrypoint uses it before falling back to the filename;
the executable path from the matching manifest/core notes is passed to GDB.
`tests/unit/test_core_metadata.py` covers a thread-named core with a manifest,
a core-note fallback, and non-ELF input.

## Remote exact-SHA verification

The remote gates ran on `fd53b4de93ec04fa7385228c685b7a349140a0bc` first.
`fac33f5922250e434d9e0ee95b212e54e8a70731` adds only the corrected Acrylic E2E
test; no product source changed after `a345208`. Every run below used
`expected_sha` equal to its branch commit on `fix/v080-stable-blockers`.

### PREV-011 stress

- Targeted Debian 13 run `48454491260`: **success**, `3 passed`.
- 19 further sequential Debian 13 runs (`48455047864`, `48455517397`,
  `48455539295`, `48456604747`, `48457153373`, `48457711554`, `48458245829`,
  `48458717624`, `48459276276`, `48459802708`, `48460341682`, `48460852097`,
  `48461383396`, `48461829872`, `48462355927`, `48462882533`, `48463433621`,
  `48463966036`, `48464483268`): **20/20 success**, each `3 passed`.
- The selector covers `[left]`, `[right]` and `[horizontal]`; every one of the
  20 artifacts contains exactly one `[right]` test case with zero
  `<failure>`/`<error>` elements, and none of the runs produced a core-dump
  artifact. This satisfies 20 completed `PREV-011[right]` repetitions.
- Reconciled table: `.agent-work/sessions/v080-stable-blockers-2026-12-09/ci/prev011-final.tsv`.

### Build & tests

- `fac33f5` (tests only, Acrylic fix): run `48469311029` failed on the same
  pre-existing language-selector layout assertion; fixed in `a9e5c18`.
- `a9e5c18`: run `48470356825`, **success**.
- Run `48455214287`, attempt 1: **failure**, 349/350. The only failure was
  `tests/unit/test_language_setting.cpp:605`
  (`updateStatusDetail height 24.0 > 40.0`). This test is untouched by the
  branch and passed on `main` (`e0f4c6e5`, run `48384660936`) in the same CI
  image. It asserts a wrapped-text height after a single
  `QCoreApplication::processEvents()`, which is timing sensitive.
- Attempt 2 on the same SHA: **success**. Both attempts are recorded in
  `.agent-work/sessions/v080-stable-blockers-2026-12-09/ci/build-tests-fd53b4d/`.

### Distro E2E matrix

- Run `48465320601` on `fd53b4d` (`targets=all`): **failure on all three
  targets**, always the same `test_set004_acrylic_background_applies_live`
  assertion. This exposed the incorrect CI-ACRYLIC-01 diagnosis; see that
  section.
- After the corrected E2E fix (`fac33f5`), the matrix was rerun as
  `48469298751` on `fac33f5922250e434d9e0ee95b212e54e8a70731`: **success on
  Debian 13, Ubuntu 26.04 LTS and Fedora 45**.
  - Debian 13: 222 passed, 21 skipped, 0 failed.
  - Ubuntu 26.04: 230 passed, 13 skipped; two-output suite 12 passed;
    three-output subset 1 passed.
  - Fedora 45: 230 passed, 13 skipped; two-output suite 12 passed;
    three-output subset 1 passed.
  These are the same pass/skip counts as the published beta.4 matrix, so the
  change added no failures and no new skips.
- `fac33f5` changes only `tests/appium/test_06_settings.py` over `fd53b4d`.
- The matrix was dispatched once more on the final head
  `a9e5c182da8ee06cd4321bd783055719d1992605` (run `48473129936`):
  **success on all three targets**, with the same counts as `fac33f5`
  (Debian 13 222/21, Ubuntu 26.04 230/13 + 12 + 1, Fedora 45 230/13 + 12 + 1,
  zero failures). No run produced a core-dump artifact.

## Candidate

- Production: `build/v080-production-release/bin/kdockw`,
  `0.8.0-beta.4`, Build ID `0777c47da8f6cd65d5fcc69b0aca4d523b2ff09f`,
  SHA-256 `4ab5deecc0ff2a7855a793c1b776f14fb2bc41b0b4f618c97a71f8c4d44b1f62`.
- Diagnostic stage: `build/v080-diagnostic-release/stage/bin/kdockw`,
  `0.8.0-dev`, Build ID `0ad95618415281e9b5f43088bd2408db77b4ff63`,
  SHA-256 `26a12efde19817fae2edb4d497c25772c68efb5fbebe3535fd13c3abed564cb8`.
  The source binary has the same Build ID.
- Diagnostic profile: `diagnostics/v080-dev/profiles/ci-blockers-review`,
  copied from the current production config (6877 bytes, SHA-256
  `f911bead81e21e7e539090afa147e28f97ed48587d21f5f4bf09d72cab046fa4`).
  The candidate was not launched.

## Commits

- `360af21` — keep QIcon resolution on the GUI thread
- `3f8e064` — align the Acrylic E2E setup with AP-03
- `537ba3e` — resolve core dumps from thread-named processes
- `7cf0e89` — QA record
- `8a4c9a8` — QA links
- `44900e8` — staged candidate hash
- `26f0ea7` — normalize raster cache identity
- `a345208` — bound queued image-provider requests
- `a8a5b17` — QA record for the bounded queue
- `fd53b4d` — queue, generation and zoom regression tests (product code
  unchanged since `a345208`)
- `fac33f5` — correct the Acrylic E2E capture (tests only; product code
  unchanged since `a345208`)
- `a9e5c18` — wait for the deferred wrapped height in the settings test
  (tests only)

## Status — 2026-12-10

Verified code SHA: `a9e5c182da8ee06cd4321bd783055719d1992605`.

- **PASS** — Production CTest 350/350, Diagnostic CTest 357/357.
- **PASS** — PREV-011: 20/20 completed `[right]` repetitions, no SIGSEGV, no
  core-dump artifacts.
- **PASS** — Build & tests `48470356825` on `a9e5c18`.
- **PASS** — Exact-SHA Distro E2E `48473129936` on Debian 13, Ubuntu 26.04
  and Fedora 45 (release-target counts unchanged from beta.4).
- **PASS** — Acrylic E2E (`48468954142`) after the corrected Panel Inherit
  capture.
- **NOT VERIFIED** — live-session startup/CPU/RSS comparison against beta.4.
- **PENDING OWNER** — visual acceptance in a real Plasma Wayland session of
  `build/v080-diagnostic-release/stage/bin/kdockw`
  (`ci-blockers-review` profile).
- **SKIPPED (by design)** — the opt-in/diagnostic-only tests listed by CTest;
  MPRIS session tests in the distro suites.

No merge, tag, version bump or release was performed. Stable v0.8.0 is
**NO-GO** until the owner records visual acceptance; the automated gates are
green.

## Pending

- Owner visual acceptance of the diagnostic candidate.
- Live-session startup/CPU/RSS comparison against beta.4: **NOT VERIFIED**;
  it needs the diagnostic runtime in the owner's Plasma session and is part
  of the same live acceptance.
- `clang-format`: NOT VERIFIED (not installed).
- `tests/unit/test_language_setting.cpp:605` (pre-existing) failed on two of
  three remote Build & tests attempts and never locally: it asserted the
  wrapped height after a single `processEvents()`, before the deferred QML
  layout pass. `a9e5c18` now waits up to 2 s for the wrapped height; the test
  passed 20/20 local repetitions afterwards.