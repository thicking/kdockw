# MPRIS parallel-test failures — investigation

Status: **Done / Accepted** after owner acceptance (separate from HOVER-FREEZE-01)
Date: 2026-12-12
Base: `2e061b72c9f8d019da3073e79e79516cf2a8875b` + local HOVER changes
No product MPRIS code changed.

## Question

A previous candidate had one MPRIS SEGFAULT; a full parallel CTest run had six
MPRIS failures. Determine whether these are product MPRIS races, D-Bus test
fixture conflicts, or teardown instability.

## Sequential baseline

`ctest -j1` in `build/v080-production-release`:

```text
100% tests passed, 0 tests failed out of 351
```

Log: `.agent-work/sessions/hover-freeze-01-mpris-sequential.log`.

All 19 MPRIS tests pass sequentially. The failure requires parallel execution.

## Full parallel failure set

Full `ctest -j$(nproc)` (16 jobs):

```text
37  MPRIS pause, track changes and player switching keep the widget stable (SEGFAULT)
61  MPRIS volume remains the only target in Player Only and Automatic modes (SEGFAULT)
181 Delayed MPRIS Volume updates and rapid changes are generation-safe (SEGFAULT)
262 MPRIS short notification durations stay below the default show delay (Failed)
284 Writable MPRIS Volume is independent of the aggregate CanControl flag (SEGFAULT)
289 Automatic mode falls back only after successful but ignored MPRIS writes (SEGFAULT)
```

Log: `.agent-work/sessions/hover-freeze-01-ctest.log`.

## Targeted parallel matrix

`ctest -R MPRIS -j$(nproc)`, 19 tests:

| Run | Result |
|---|---|
| 1 | FAIL: short-durations (Failed), transient-Set-error (SEGFAULT), automatic-ignored (SEGFAULT) |
| 2 | FAIL: short-durations (Failed) |
| 3 | PASS |
| 4 | FAIL: short-durations (Failed), missing-volume (SEGFAULT), volume-supported (SEGFAULT) |
| 5 | FAIL: short-durations (Failed), volume-supported (SEGFAULT) |

At `-j1`: pass. At `-j4`: one run failed short-durations. At `-j8`: one run
passed. At `-j16`: 4 of 5 runs failed; a final run failed six tests
(short-durations plus five SEGFAULTs). The observed failures are
load/timing-dependent, not deterministic.

## Failure classification

### Timeout, then teardown SIGSEGV

The volume tests fail their first assertion:

```text
REQUIRE(waitUntil([&] {
    return controller.selectedService() == service
        && controller.activeVolumeSource() == QLatin1String("player");
}, 3000));
```

Captured state at failure:

```text
selectedService := ""
activeVolumeSource := "unavailable"
rowCount := 0
```

No MPRIS service was discovered within 3 s. The test process then exits via a
failed Catch2 assertion and CTest records `SEGFAULT`.

Two cores were captured (`core-run1`, `core-run2`, 28 MiB each):

- core 1: `SIGSEGV` in a QtDBus worker thread during process exit,
  `QObject::disconnect`, while the QtDBus exit handler was waiting for the
  thread;
- core 2: `SIGSEGV` in `QCoreApplicationPrivate::lockThreadPostEventList` from
  a QtDBus socket notification during `QApplication`/platform-plugin
  destruction.

Neither backtrace contains a KDockW/MPRIS frame. This is a **test-process
teardown race involving QtDBus**, entered after the test has already failed.
It is not evidence of a product `MediaPlayerController` crash.

### Short visibility durations

Before the fix, `MPRIS short notification durations stay below the default
show delay` used fixed waits of 100/500/1000 ms plus 120 ms after changing
PlaybackStatus. It failed at `CHECK_FALSE(harness.controller.available())`
under load, and passed in the sequential run. This was a timing-sensitive
visibility assertion, not a crash; the post-fix test uses a bounded
`QTRY_VERIFY_WITH_TIMEOUT` wait.

## Isolation audit

- Each CTest test runs in a separate process.
- Service names include `QCoreApplication::applicationPid()`, so service
  **names** do not collide between processes.
- Every MPRIS test registers its fake player at the same object path
  `/org/mpris/MediaPlayer2` on the **shared session bus**.
- `MprisRegistration` unregisters the object/service on destruction; no
  per-test private bus or socket is used.
- `MediaPlayerController` enumerates **all**
  `org.mpris.MediaPlayer2.*` services on the session bus. A parallel test's
  fake player is therefore visible to every other controller.
- `catch_discover_tests` runs the auto-discovered unit tests directly. Only
  the separately declared `kdockw_mpris_backend_integration` test is wrapped
  in `dbus-run-session` (see `tests/unit/CMakeLists.txt`).

Two distinct risks follow:

1. Shared MPRIS namespace: parallel tests can see and auto-select each other's
   players. This matters when a test relies on automatic selection instead of
   an explicit `selectSession(service)`.
2. Parallel D-Bus/CPU load: `ListNames`/property discovery can exceed the
   tests' 3 s waits, as captured by `rowCount == 0`. On the failure path, the
   process exits with pending QtDBus work and crashes during teardown.

The observed volume failures show risk 2. Risk 1 remains real even when the
timing is generous, because the session bus is shared by design.

## Acceptance

Owner accepted the automatic acceptance results on 2026-12-12: MPRIS `-j1` 19/19, `-j16` 20/20 consecutive, full parallel Production 3/3 (351/351), Diagnostic 358/358, teardown probe exit 42 without SIGSEGV, and no leftover fake players, private buses, sockets or cores. MPRIS-PARALLEL-01 is **Accepted / Done**.

## Conclusions

- No evidence establishes a product MPRIS race or a product MPRIS crash.
- The SIGSEGVs are teardown crashes in the test process, in QtDBus/Qt core
  shutdown, after a failed MPRIS assertion. They are not MPRIS product frames.
- The primary trigger is parallel D-Bus discovery exceeding test timeouts;
  the shared session bus is an additional isolation weakness.
- Do not fix this by globally disabling CTest parallelism.

## Implemented test-only isolation and teardown

Implemented in the test harness only; product MPRIS code is unchanged.

- `tests/unit/main.cpp` re-executes an MPRIS test through
  `dbus-run-session -- <same binary> <test name>` before `QApplication` is
  created. The marker `KDOCKW_TEST_PRIVATE_DBUS` prevents recursion. Each CTest
  MPRIS test process therefore gets its own session bus and cannot see another
  test's fake players. The wrapper also tears the private bus down if the child
  crashes.
- `tests/unit/main.cpp` drains pending deferred events and explicitly
  disconnects the Qt session-bus connection named
  `qt_default_session_bus` before `QApplication`/QtDBus teardown. This is the
  teardown path that previously SIGSEGV'd after a failed `REQUIRE`.
- `tests/unit/test_mpris_backend.cpp` replaces the fixed 120 ms wait in the
  short-duration visibility test with
  `QTRY_VERIFY_WITH_TIMEOUT(!available(), 1000)`; discovery waits remain
  event-driven `waitUntil` polls with a bounded timeout. No timeout was
  increased blindly.

### Post-fix acceptance

- MPRIS `-j1`: **19/19 PASS** (`mpris-j1-after.log`).
- MPRIS `-j16`: **20/20 consecutive runs PASS** (`mpris-final-1..20.log`).
- Full parallel Production CTest: **3/3 independent runs 351/351 PASS**
  (`production-parallel-after-1..3.log`).
- Full Diagnostic CTest: **358/358 PASS** (`diagnostic-ctest-after-mpris.log`).
- Failed-assertion teardown probe: exit **42**, no SIGSEGV/core
  (`mpris-teardown-probe2.log`).
- After runs: no private `dbus-daemon`/`dbus-run-session` processes, no
  `dbus-*` temp sockets, no `org.mpris.MediaPlayer2.kdockw_*` names, no cores.
- HOVER staged candidate SHA-256 remained
  `9ac9c578ac9943b3400244acf0db8e243be9eed21282d721626da5350b44c18a`; it was
  not rebuilt or installed during this work.

### Remaining limitations

- The private-bus re-exec applies when CTest passes an individual MPRIS test
  name. Running the whole unit binary in one process without a name still uses
  the caller's bus; this is outside the CTest acceptance path and remains a
  test-harness limitation.
- No product-level MPRIS race has been proven or excluded. Do not change
  `MediaPlayerController` without a product reproduction.

## Evidence

- Original sequential: `.agent-work/sessions/hover-freeze-01-mpris-sequential.log`
- Original full parallel: `.agent-work/sessions/hover-freeze-01-ctest.log`
- Original targeted runs: `.agent-work/sessions/hover-freeze-01-2026-12-12/mpris-par-*.log`
- Original cores/backtraces: `core-run1-bt.txt`, `core-run2-bt.txt` in the
  same session directory.
- Post-fix: `mpris-j1-after.log`, `mpris-final-1..20.log`,
  `production-parallel-after-1..3.log`, `diagnostic-ctest-after-mpris.log`.
- Failed-assertion teardown: `mpris-teardown-probe2.log` (exit 42, no core).
