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

- Production CTest: **348/348 PASS**.
- Diagnostic CTest: **355 tests, 0 failed, 1 opt-in skip**.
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
  - provider destruction with a pending request is safe.
- `raster cache` is bounded to 16 MiB. The worker path performs cache lookups
  only; no per-frame QIcon loading was introduced.

### Evidence

`.agent-work/sessions/ci-crash-01-2026-12-09/` contains the raw core, exact
binary, Qt debuginfo, GDB backtraces, artifacts and reports.

## CI-ACRYLIC-01 — attempt 2 Debian failure

The rerun of the failed Debian job (`148452697227`) did not reproduce
CI-CRASH-01: PREV-011 passed. It failed a different test:

`test_set004_acrylic_background_applies_live`

```text
acrylic tint should stay close to the panel colour:
(68.0, 59.0, 61.0) -> (200.025, 201.75, 203.525)
```

### Root cause

The test fixture set only `TintColor=#4b4144`; it did not set
`AcrylicUseCustomColor` or `AcrylicTintColor`. AP-03 intentionally gives
Acrylic its own source with priority accent → Acrylic custom colour → Plasma
Header colour. With `AcrylicUseCustomColor=false`, the light Header colour
(200/201/203) is the expected product result. The test expectation still
assumed the old pre-AP-03 behavior where Acrylic followed Tinted.

This is a test setup/expectation defect, not an Acrylic rendering regression
and not an AP-01/AP-03 regression. The accepted Acrylic rendering code was not
changed.

### Fix

The E2E fixture now explicitly opts into the custom Acrylic color with the same
`#4b4144` used by Tinted:

```python
"AcrylicUseCustomColor": True,
"AcrylicTintColor": "#4b4144",
```

The tolerance and timeouts were not changed. The test still verifies live style
switching, Acrylic grain, and the open Settings window.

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

## Pending

- Exact-SHA targeted Debian E2E with at least 20 PREV-011[right] repeats
  (remote CI requires separate owner permission).
- Exact-SHA Distro E2E on Debian 13, Ubuntu 26.04 and Fedora 45.
- Owner visual acceptance of the diagnostic candidate.
- `clang-format`: NOT VERIFIED (not installed).
- CI-ACRYLIC-01 E2E rerun is not claimed fixed until the changed test passes
  remotely.