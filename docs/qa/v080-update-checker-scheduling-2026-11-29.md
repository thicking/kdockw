# v0.8.0 Update Checker Scheduling & Diagnostic Launcher Reliability

Date: 2026-11-29
Branch: `feat/v0.8.0-adaptive-dock-sizing`
Base HEAD: `0ad1f664f8fc7c198eb595bb87a7c6d303ee626d`
Status: implementation and automated verification; owner acceptance pending.

## Scope

This work implements the approved Update Checker Scheduling task
(`ed91719d1a48071d`) and the related diagnostic-launcher reliability and
flaky-test work. It does not integrate Trash PR #8, start Issues #3–#5, change
the stable v0.7.2 installation, push, tag or publish anything.

## Update Checker behaviour

### Before

- `checkAutomaticallyIfDue()` ran only once during application startup.
- The interval was 24 hours and was measured from
  `LastAutomaticUpdateAttempt`.
- There was no timer, no wake handling, and no automatic retry after a network
  failure; a failed attempt waited for the next startup.
- Any HTTP 403 was treated as a rate limit, even without rate-limit headers.
- Settings and the Russian catalog said “24 hours”.

### After

- One single-shot `QTimer` runs a check when the computed deadline arrives.
- The interval is three hours, measured from `LastSuccessfulUpdateCheck`.
- With no successful history the first check runs at startup.
- A successful manual check updates the same successful timestamp and restarts
  the automatic interval.
- A failed attempt is retried after 15 minutes, but not before the remaining
  three-hour interval and not before a GitHub server deadline.
- The later of the local retry and the server deadline wins.
- `PrepareForSleep(false)` on the system bus re-evaluates the schedule once.
  An in-flight request is not duplicated and missed intervals are not queued.
- The timer is bounded to one hour so wall-clock changes are noticed without a
  network polling loop. Future timestamps and server deadlines beyond seven
  days are handled as recoverable clock skew.
- Only HTTP 429, or HTTP 403 with a rate-limit signal, creates a rate-limit
  deadline. Ordinary 403 remains an ordinary failure.
- `Retry-After` accepts seconds and HTTP-date; `X-RateLimit-Reset` is also
  parsed, and the later usable deadline is stored.
- `X-RateLimit-Remaining: 0` on a successful response also stores the reset
  deadline.
- Manual checks are refused while a server rate limit is active, and Settings
  shows a localized reason and retry time. A failure does not create a user
  notification.

### Timestamp semantics

| Key | Meaning |
| --- | --- |
| `LastSuccessfulUpdateCheck` | UTC time of the last HTTP 200/304 result that was processed correctly. Sole source of the three-hour interval. |
| `LastAutomaticUpdateAttempt` | UTC time of the last check attempt (automatic or manual). Used for diagnostics and the persisted 15-minute transient backoff, not for the three-hour interval. |
| `ReleaseApiRetryAfter` | UTC server rate-limit deadline from `Retry-After` or `X-RateLimit-Reset`; cleared by a successful check. |
| `LastNotifiedReleaseVersion` | Last version announced to the user; preserves notification deduplication. |

The keys and their stored format are unchanged, so existing valid timestamps,
ETag, cached release and notification history survive the update. No new
user-visible interval setting was added.

### ETag and 304

The existing conditional request is retained. A 304 with a valid cached release
or an existing successful-check timestamp is successful, refreshes
`LastSuccessfulUpdateCheck`, leaves the ETag and cache intact, and does not
repeat a notification. A 304 without a usable cache state is a failure and does
not advance the timestamp. Network errors never clear the ETag or cache.

### Deduplication

`LastNotifiedReleaseVersion` is still written immediately before emitting
`newReleaseAvailable`. Repeated 200 responses, 304 responses, restarts, resume
events, temporary errors, re-enabling notifications and a later check for the
same version do not repeat the announcement. A genuinely newer stable version
is announced once.

## Diagnostic launcher

### Confirmed root causes

1. **Missing restore state and cross-worktree confusion.** The old restore
   record lived under the worktree-local
   `diagnostics/v080-dev/launcher-state/restore-state`. A stop/restore started
   from another worktree looked at a different path and reported “no restore
   state”, even though a candidate had been launched. The exact owner
   invocation history was not recorded; the path construction and the Trash
   candidate's record under its own worktree confirm the defect.
2. **Restore deleted its record before proving a successful restore.** The old
   stop script removed `restore-state` and the candidate Desktop Entry before
   starting the stable binary. If the stable start then failed, a repeated stop
   could only report “no restore state”. The new order archives the record only
   after the candidate is stopped and the owned Desktop Entry is removed;
   repeated restore is an explicit no-op.
3. **Stale backup refusal.** A completing diagnostic session left
   `kdockwrc.production[.<profile>]` behind. If production configuration changed
   between sessions, the old equality check refused the next launch and
   required manual renaming. The new launcher archives a differing backup with
   a unique timestamped name, creates and verifies a fresh copy, and never
   overwrites a backup referenced by an active session.
4. **Misleading Git fatal message.** ECM's `KDECMakeSettings` probes
   `git rev-parse @{u}` while defining its optional translations helper. The
   branch intentionally has no upstream, so Git printed a fatal-looking message
   during every configure, while the build continued. KDockW keeps catalogs in
   `src/po`; the CMake change defines the target ECM looks for and skips the
   unused probe. No upstream is created, no Git configuration is changed, and
   real Git errors are not suppressed.
5. **Worktree-local ownership.** The shared active-session record now lives in
   `${XDG_STATE_HOME:-$HOME/.local/state}/kdockw-diagnostic-session/`, outside
   any worktree. Local build/profile data stays in the diagnostic root. A lock
   serializes start and restore across launcher copies.

### Lifecycle

- Start and restore validate the recorded executable, service, Desktop Entry
  hash and paths; a wrong executable or changed Desktop Entry is preserved for
  manual inspection.
- A stale session whose service and candidate are both gone is recovered by
  removing only the hash-verified Desktop Entry and refreshing the user
  Sycoca.
- Restore uses the service `MainPID` and `/proc/<pid>/exe` rather than a bare
  PID, so a reused PID with another executable is not stopped.
- The production configuration is backed up byte-for-byte with mode and
  ownership verification before runtime state changes. Restore never rolls a
  backup over current production configuration.
- Profiles remain isolated under `diagnostics/v080-dev/profiles/<profile>/`.
  The shared record and desktop-wide service ensure only one candidate runs at
  a time.
- `--preflight-only` stays read-only when a session record exists.

## Flaky launcher test

### Reproduction and root cause

The test `test_launched_process_executable_and_environment_are_verified` read
`/proc/<pid>/environ` once immediately after `Popen`. A targeted stress harness
reproduced the failure with the exact four-variable mismatch:

- 4 failures in 400 runs at 32-way parallelism through the original unittest.
- 20 failures per 800-run worker in 12 parallel workers with the raw spawn
  pattern.

On every captured failure the first read returned an empty environment; about
2 ms later the same PID returned the complete expected environment. The
executable and command line already belonged to the child. This is a transient
kernel `exec` window in `/proc/<pid>/environ`, not a launcher or Popen failure
and not PID reuse. The previous hypothesis of a pre-exec spawn race was close
but not exact: the child has exec'd, while the environment view is still
settling.

### Fix

`inspect_process()` now reads the executable and allowlisted environment, and
`verify_launched_process()` polls with a bounded deadline until the observation
is stable and fully populated. A persistent mismatch is still an error; no
assertion was removed or relaxed. The negative test with a wrong
`KDOCKW_DIAGNOSTIC_RELEASE_MOCK` value still fails. Deterministic unit tests
cover a transient empty environment and a persistent mismatch.

## Live diagnostic verification — 2026-11-29

The Trash review candidate (profile `trash-pr8-review`, GNU Build ID
`e4960fb5d47e466e7924c1740b8703120c6ed519`) was stopped with its own worktree
restore script. The installed stable v0.7.2 was started by that restore and then
stopped for the switch.

The main v0.8.0 candidate was started as profile `update-checker-review` with
`--fresh-update-state`, GNU Build ID
`3310255aedfe3d3e37fabe9eb0fe55a4135162f8`. Source, stage and running executable
matched. The mock listened only on loopback and the shortened diagnostic
schedule (60 s interval, 15 s retry) was logged.

Observed:

- The first automatic check ran at startup, cached `0.8.1`, stored the ETag,
  set `LastSuccessfulUpdateCheck` and `LastNotifiedReleaseVersion=0.8.1`.
- A second automatic check ran exactly 60 s later, refreshed the successful
  timestamp, and did not announce the same release again.
- `etag` scenario: the first request returned 200 and stored the new ETag; the
  next request returned 304 and still advanced `LastSuccessfulUpdateCheck`.
- `rate-limit` scenario: 429 stored `ReleaseApiRetryAfter`; the next automatic
  attempt happened exactly at that deadline and received another 429; setting
  `success` made the retry at the next deadline succeed and cleared the
  rate-limit key.
- `network-error` scenario: 503 attempts occurred at 13:52:49, 13:53:04,
  13:53:19 and 13:53:34 (15-second spacing); `LastSuccessfulUpdateCheck` did
  not change. Switching to `success` produced a 200 at 13:54:04 and restored the
  successful timestamp.
- Restore stopped the candidate and the mock service, archived the shared and
  local records, started stable v0.7.2, and left
  `/home/stout/.config/kdockwrc` byte-identical (`967e3816…`).
- Starting `downloads-stack-review` archived its stale backup as
  `…/archive/kdockwrc.production.downloads-stack-review.20261129T085516.291284136.233817`
  (SHA-256 `66fd8ca0…`, the old bytes) and created a new backup matching the
  current production configuration (`967e3816…`). No manual rename was needed.
- A simulated crash (stopping only the candidate service, leaving both records
  and the Desktop Entry) was recovered by the next start: the exact Desktop
  Entry was removed, both stale records were archived, and the new candidate
  started.
- The final candidate is running profile `update-checker-review`, scenario
  `success`, GNU Build ID
  `3310255aedfe3d3e37fabe9eb0fe55a4135162f8`; production configuration remains
  `967e381669bc67e6ef89dc7830f1b7870594f7de574a448e637b271ca6258e54`.

## Automated verification

To be completed with the final logs.

## Manual acceptance checklist

1. Settings → About shows the three-hour description and no new interval
   setting.
2. With no successful history, starting the diagnostic candidate performs one
   check; a second automatic check does not happen immediately.
3. A successful manual check updates “Last check” and does not create a second
   parallel request.
4. With a mock rate-limit response, the next automatic check waits for the
   server deadline; pressing “Check for updates” shows the localized reason.
5. The same release produces only one notification after repeated checks and a
   restart.
6. Sleep/resume before the deadline sends no request; resume after the deadline
   sends exactly one.
7. Start profile A, stop it, start profile B without manually renaming a
   backup; production `kdockwrc` remains unchanged.
8. Simulate a crashed candidate (stop the service/process without restore),
   then start again: the stale session is recovered and the new candidate
   starts.
9. Repeated restore with no active session prints the no-op message and leaves
   the stable dock alone.

## Remaining risks and limitations

- The owner's exact historical sequence that produced “no restore state” was
  not logged. The code-level causes above are confirmed; the precise sequence
  remains unknown.
- Real logind wake was not exercised in an automated test; the D-Bus signal
  connection is thin and the scheduling decision is unit-tested.
- The launcher still requires the stable dock to be stopped before launching a
  candidate, preserving the existing safety rule instead of stopping arbitrary
  processes.
- `clang-format` availability must be checked separately.
