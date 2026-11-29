# v0.8.0 Update Checker Scheduling & Diagnostic Launcher Reliability

Date: 2026-11-29
Branch: `feat/v0.8.0-adaptive-dock-sizing`
Base HEAD: `0ad1f664f8fc7c198eb595bb87a7c6d303ee626d`
Status: **owner accepted 2026-11-29; task done**.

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
`07dbcc547e4ed4ba5f22b7234dc11a7c361c90e2`. Source, stage and running executable
Build IDs matched; the running executable was byte-identical to the stage. The mock listened only on loopback and the shortened diagnostic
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
- The scenario sequence above ran on an intermediate build from the feature
  commits. Commit `8985eb1` added diagnostic-environment cleanup and `4b01ebc`
  fixed HTTP-date `Retry-After` parsing. The final candidate was rebuilt as
  `07dbcc547e4ed4ba5f22b7234dc11a7c361c90e2`, restarted with
  `--fresh-update-state`, and its startup check repeated successfully.
- The literal `GMT` HTTP-date form is covered by a C++ regression test; a
  standalone Qt check confirmed the normalized form parses to the expected UTC
  instant.
- The final candidate is running profile `update-checker-review`, scenario
  `success`, GNU Build ID
  `07dbcc547e4ed4ba5f22b7234dc11a7c361c90e2`; production configuration remains
  `967e381669bc67e6ef89dc7830f1b7870594f7de574a448e637b271ca6258e54`.

## Diagnostic notification follow-up — 2026-11-29

The owner reported that Settings showed the three-hour interval and a
successful `0.8.1` check with `LastNotifiedReleaseVersion=0.8.1`, but no KDE
notification was seen, and neither diagnostic button produced one.

### Findings

- The notification path itself was working. The candidate log contains
  `Notify` records for KDockW from earlier starts, and a standalone
  `KNotification` probe with event `release-update` produced a real Plasma
  notification and a `org.freedesktop.Notifications.Notify` call.
- The diagnostic buttons were not capable of producing a new notification:
  they selected `0.3.1`/`0.3.2`, while the scenario mock ignored the selector
  and always returned `0.8.1`. Once `LastNotifiedReleaseVersion` was `0.8.1`,
  deduplication correctly suppressed another notification.
- The isolated profile's `XDG_DATA_HOME` did not contain `knotifications6` or
  the `com.thicking.kdockw` desktop entry. The event happened to resolve from
  `/usr/share`, but the diagnostic run depended on the stable installation and
  was not fully isolated.
- A regression from `8985eb1` cleared `KDOCKW_DIAGNOSTIC_UPDATE_*` before
  `ReleaseUpdateChecker` read them. The diagnostic profile therefore fell back
  to a three-hour interval: the candidate log showed a `3600000 ms` timer
  instead of 60 seconds. The values are now cached before the environment is
  cleared; the corrected log shows `59994 ms`.
- The exact reason the owner did not see the earlier startup popup cannot be
  established from the available history. The notification server did receive
  a KDockW notification; the reproducible defect was the stale diagnostic
  version/selector and the schedule regression, not a missing KNotification
  implementation.

### Fixes

- Diagnostic versions are computed from the installed candidate:
  `0.8.0-dev` → first `0.8.1`, next `0.8.2`; `up-to-date` uses `0.7.0`.
- The UI labels and object names use the computed first/next versions.
- In `success`, `next` and `etag` scenarios the mock honors the selected
  diagnostic version header, so the Settings buttons can request either
  computed version without editing the scenario file.
- The mock server has a `next` scenario for the second computed version.
- The review profile copies staged `knotifications6/kdockw.notifyrc` and
  `applications/com.thicking.kdockw.desktop` into the isolated runtime data
  home, prepends the staged `share` directory to `XDG_DATA_DIRS`, and enables
  `kf.notifications.debug`.
- Diagnostic interval/retry values are cached in `applicationconfig.h` before
  `clearDiagnosticLaunchEnvironment()` and consumed by the checker.

### Reproduced evidence

- `0.8.1` D-Bus `Notify`: `.agent-work/logs/update-checker-scheduling/notify-0.8.1-dbus.log`
  (summary «Доступна новая версия KDockW 0.8.1», actions `default` /
  «Открыть выпуск», hints `desktop-entry=com.thicking.kdockw`,
  `x-kde-eventId=release-update`).
- `0.8.2` D-Bus `Notify`: `notify-0.8.2-dbus.log`.
- Actual visible Plasma notification for `0.8.1`:
  `notify-0.8.1-visible.png` and `notify-0.8.1-visible-crop.png`; the capture
  loop and contact sheet are under `notify-0.8.1-frames/`.
- Actual visible Plasma notification for `0.8.2`:
  `notify-0.8.2-visible.png` and `notify-0.8.2-visible-crop.png`; the capture
  loop and contact sheet are under `notify-0.8.2-frames/`.
- Action: invoking notification id 64 with
  `org.kde.NotificationManager.InvokeAction 64 default` wrote
  `https://github.com/thicking/kdockw/releases/tag/kdockw-v0.8.2` to the
  diagnostic release-action log.
- No repeat: the KDockW `Notify` count stayed at 12 across a later automatic
  check of the same `0.8.2`.
- The corrected diagnostic schedule logged `59994 ms` and performed checks at
  60-second intervals.
- Final owner-ready state: profile `update-checker-review`, scenario
  `rate-limit`; `LastNotifiedReleaseVersion=0.8.1`, so `0.8.2` remains unmarked.
  The rate-limit detail is populated with the full next allowed time; changing
  the scenario to `success` or `next` resumes normal checks.
- Final HEAD: the current branch HEAD; the implementation/verification commits
  are listed below. Candidate GNU Build ID:
  `07dbcc547e4ed4ba5f22b7234dc11a7c361c90e2`.

## Diagnostic environment isolation follow-up — 2026-11-29

### Defect 1 — inherited diagnostic XDG/KDOCKW environment

The diagnostic launcher intentionally sets `XDG_CONFIG_HOME`, `XDG_DATA_HOME`,
`XDG_CACHE_HOME`, `XDG_DATA_DIRS` and several `KDOCKW_*` variables in the
candidate process so its config, cache, mock releases and KIO trash are
isolated.

The previous investigation missed the actual pinned-app path. A click on a
pinned icon enters `DockActions::activate()`, which called
`TaskManager::TasksModel::requestNewInstance()`. LibTaskManager's `runApp()`
constructs and starts its own `KIO::ApplicationLauncherJob` **after**
`DockActions` returns. The short `ScopedProduction` guard had already been
destroyed, so Konsole inherited the diagnostic environment. The isolated
`ApplicationLauncherJob` probe passed because it started the job inside the
same synchronous guard; it did not exercise the real pinned-app handler.

The launcher then failed with
`production KDockW config is unavailable` because the user systemd manager has
no `XDG_CONFIG_HOME`; the old fallback used the inherited
`XDG_CONFIG_HOME=<profile>/xdg-config`, where no production `kdockwrc` exists.
The owner's manual `unset` removed the wrong path and confirmed the cause.

Measured candidate environment before the fix included:

```text
XDG_CONFIG_HOME=.../profiles/update-checker-review/xdg-config
XDG_DATA_HOME=.../launcher-state/runtime-data
XDG_CACHE_HOME=.../launcher-state/runtime-cache
XDG_DATA_DIRS=.../build/v080-diagnostic-release/stage/share:...
KDOCKW_GEOMETRY_TRACE=1
KDOCKW_PLASMA_CONFIG_HOME=/home/stout/.config
KDOCKW_PREVIEW_CAPTURE_MODE=cpu-only
```

### Architecture

- The launcher writes `launcher-state/production-environment` from the user
  system manager, with explicit `NAME=VALUE` or `unset:NAME` records. It covers
  XDG config/data/cache/state/runtime and the diagnostic `QT_*`, `WAYLAND_DEBUG`
  and `LD_PRELOAD` overrides.
- `LaunchEnvironment` reads this record once before the diagnostic variables are
  cleared. For user launches it applies the production values, removes the
  original absence, and removes all `KDOCKW_*` variables.
- `DockActions` now resolves the pinned launcher to a `KService` and starts the
  `KIO::ApplicationLauncherJob` itself under the production guard, instead of
  delegating to LibTaskManager's delayed job. Existing-window activation still
  uses `requestActivate`; drag/open requests use the same guarded job with URLs.
- `KIO::OpenUrlJob` also continues asynchronously after `start()` and leaked the
  diagnostic environment for Downloads Stack files and folder opens. Those paths
  now launch the installed `kdockw-open-url-helper` through a `QProcess` with the
  production environment. The helper performs `OpenUrlJob` in its own process;
  internal Trash/KIO jobs remain in the candidate process and keep the diagnostic
  environment.
- A reference-counted `ScopedProduction` guard is held around the synchronous
  `KIO::ApplicationLauncherJob`/`KIO::OpenUrlJob` start calls and around
  `QDesktopServices::openUrl`. `QProcess`-based `pactl` helpers use the same
  filtered environment.
- `XDG_RUNTIME_DIR` is preserved from the user manager and never changed.
- Internal diagnostic KIO operations, including Trash, are not wrapped: they
  continue to use the candidate's isolated XDG environment and test trash.
- The launcher resolves the production config home from the user manager, then a
  verified `KDOCKW_PLASMA_CONFIG_HOME`, then a non-diagnostic inherited value,
  then `$HOME/.config`. Any path under the diagnostic root/build directory is
  rejected. No manual unset is required.
- Stable restore runs `/usr/bin/env` with the recorded production environment:
  `-u` options are emitted before assignments, so the restored v0.7.2 process
  has the same normal user XDG identity.

### Verified environment

Standalone `KIO::ApplicationLauncherJob` probe using the real
`LaunchEnvironment` and a temporary desktop entry:

```text
XDG_CONFIG_HOME= (absent)
XDG_DATA_HOME=   (absent)
XDG_CACHE_HOME=  (absent)
XDG_DATA_DIRS=/home/stout/.local/share/flatpak/exports/share:...:/usr/share
KDOCKW_GEOMETRY_TRACE= (absent)
KDOCKW_PREVIEW_CAPTURE_MODE= (absent)
```

The direct KIO probe output is recorded in
`.agent-work/logs/update-checker-scheduling/kio-app-env-probe.log`.

The real pinned-app handler was reproduced with a temporary
`kdockw-dock-probe.desktop` launcher added to a `DockModel` and activated
through `DockActions::activate()`, not through a direct job:

- child PID: `1288829`;
- executable: `.agent-work/tmp/dock-launch-probe/build/dock-probe`;
- time: `2026-11-29 18:53:34 +0500`;
- environment: `XDG_CONFIG_HOME`, `XDG_DATA_HOME`, `XDG_CACHE_HOME` absent;
  production `XDG_DATA_DIRS`; `KDOCKW_*` absent; `XDG_RUNTIME_DIR=/run/user/1000`.
- log: `.agent-work/logs/update-checker-scheduling/dock-actions-env-probe.log`.

OpenUrl helper probe (temporary default app, production XDG paths in the test
fixture):

```text
XDG_CONFIG_HOME=.../prod/prod-config
XDG_DATA_HOME=.../prod/prod-data
XDG_CACHE_HOME=.../prod/prod-cache
XDG_DATA_DIRS=/usr/share
KDOCKW_GEOMETRY_TRACE= (absent)
KDOCKW_PREVIEW_CAPTURE_MODE= (absent)
```

Log: `.agent-work/logs/update-checker-scheduling/openurl-helper-env-probe.log`.

The same handler is used by a real pinned icon click; the remaining difference
is that a real pointer click was not injected. The probe executable is
temporary and is not installed or pinned in the owner profile.

Restored stable `/usr/bin/kdockw` (`/proc/<pid>/environ`) contained only the
production `XDG_DATA_DIRS`; `XDG_CONFIG_HOME`, `XDG_DATA_HOME`,
`XDG_CACHE_HOME` and all `KDOCKW_*` variables were absent. The capture is
`.agent-work/logs/update-checker-scheduling/final-stable-env.txt`.

### Defect 2 — rate-limit message clipped

`FormCard.FormTextDelegate` uses `elide: Text.ElideRight` for its primary
`text` label. The rate-limit detail was therefore shown as one ellipsized line.
The detail now sets:

```qml
textItem.wrapMode: Text.Wrap
textItem.elide: Text.ElideNone
```

The delegate computes its height from the wrapped label. The rendered Russian
Settings page at 1008 px and the narrow-width check show the complete message
including the retry time. Evidence:
`rate-limit-settings-ru.png`, `rate-limit-settings-ru-tall.png`,
`rate-limit-message-ru.png`.

### Profile switching

The live sequence was executed from a terminal carrying the owner's diagnostic
variables:

1. `update-checker-review` started without manual unset.
2. Stop/restore started stable v0.7.2 with a clean `/proc` environment.
3. `downloads-stack-review` started without manual unset.
4. Stop/restore reached stable again.
5. `update-checker-review` was started for the final candidate.

Production config SHA-256 remained unchanged:
`967e381669bc67e6ef89dc7830f1b7870594f7de574a448e637b271ca6258e54`.

## Commits

- `c1ff550` — `feat(update): schedule checks every three hours`
- `4ec471a` — `test(update): stabilize launcher verification and add mock scenarios`
- `3a7c2e9` — `fix(tools): harden diagnostic launcher session lifecycle`
- `2c96bd3` — `docs: document update checker scheduling and launcher reliability`
- `8985eb1` — `fix(update): clear diagnostic schedule overrides`
- `4b01ebc` — `fix(update): parse GMT Retry-After dates`
- `41a52fa` — `fix(update): make diagnostic notifications reproducible`
- `89626b2` — `fix(tools): restore production environment for launched apps`
- `dfe04f3` — `fix(tools): launch pinned applications with production environment`
- `f214966` — `fix(tools): open URLs through a production-environment helper`
- `5080fd0` — `docs: record pinned launch environment root cause`
- `6897aeb` — `fix(settings): wrap the rate-limit status message`
- `70022f7` — `docs: record diagnostic environment and rate-limit fixes`
- `8dc9d51` — `docs: finalize environment and rate-limit verification`
- `6dd8b82` — `fix(update): honor diagnostic version selection`
- `19d2eb2` — `i18n(update): localize dynamic mock release buttons`
- final docs/QA commit — `docs: record final update checker verification`

## Flaky-test evidence

Before the fix, the original single-read verification failed 4 times in 400
32-way parallel unittest runs and 20 times per 800-run raw-spawn worker (12
workers). Every captured failure had an empty first `/proc/<pid>/environ` read
and a complete read about 2 ms later for the same PID.

After the fix: 400/400 in the same 32-way stress run, 30/30 sequential target
runs, 3/3 full launcher-test group runs, and the final CTest results below.
Assertions and the failure contract were not weakened.

## Automated verification

| Check | Result | Log |
| --- | --- | --- |
| Production Release build | PASS | `build-prod-helper-final.log` |
| Diagnostic Release build and install | PASS | `build-diag-helper-final.log` |
| Production CTest | **286/286 passed** | `ctest-prod-helper-final.log` |
| Diagnostic CTest | **291/291 passed** | `ctest-diag-helper-final.log` |
| Update-checker unit tests, diagnostic | 159 assertions / 27 cases pass | terminal run |
| Update-checker unit tests, production | 139 assertions / 27 cases pass | terminal run |
| Launcher Python suite | 18/18 pass | `launcher-group-3.log` |
| Launch environment test | PASS (diagnostic) | `kdockw_launch_environment_tests` |
| Launcher reliability suite | PASS (2 scenarios) | `kdockw_v080_launcher_reliability` |
| 30 sequential target runs | 30/30 pass | `launcher-target-30.log` |
| 3 full launcher group runs | 3/3 pass | `launcher-group-3.log` |
| 400-run 32-way stress | 400/400 pass | stress harness log |
| `msgfmt --check --check-format` | PASS | terminal |
| `git diff --check` | PASS | terminal |
| `scripts/check_docs_seo.py` | PASS | terminal |
| PM Compass validator | critical=0, warning=0, info=2 | terminal |
| Obsidian schema lint | 0 violations | tool result |
| `clang-format` | **NOT VERIFIED** — executable unavailable | — |

The final full-suite counts are 286/286 Production and 291/291 Diagnostic,
against the pre-task baseline of 286/286 and 291/291; the earlier v0.8.0
scheduling baseline was 274/274 and 278/278. The increase is the new
update-checker scheduling cases, the launcher reliability test and the
diagnostic-only cases.

## Final candidate

- Version: `0.8.0-dev`
- GNU Build ID: `07dbcc547e4ed4ba5f22b7234dc11a7c361c90e2`
- Source/stage Build IDs match; stage and running executable are byte-identical.
- Profile: `update-checker-review`
- Scenario: `rate-limit`, loopback mock only, ready for the owner's visual
  rate-limit-message check
- Final notification state: `LastNotifiedReleaseVersion=0.8.1`, so `0.8.2`
  remains unannounced for the owner's manual check
- The active rate-limit deadline and `LastSuccessfulUpdateCheck` are recorded;
  the Settings detail shows the full retry time
- Service: `kdockw-v080-diagnostic-release.service` active
- Mock service active; production config SHA-256
  `967e381669bc67e6ef89dc7830f1b7870594f7de574a448e637b271ca6258e54`
- Stop/restore:
  `tools/kdockw-v080-dev-stop-and-restore`

## Manual acceptance checklist

The diagnostic profile uses a loopback-only mock and a 60-second success
interval / 15-second retry, so the checks do not wait three hours or contact
GitHub.

```sh
cd /home/stout/Documents/vibecoding/kdockw
tools/kdockw-v080-dev-start --profile update-checker-review --fresh-update-state
# scenario file:
# diagnostics/v080-dev/profiles/update-checker-review/scenario
```

1. Settings → About shows the three-hour description and no new interval
   setting.
2. With `success`, the first automatic check runs at startup, “Last check”
   updates, and a second check appears after about 60 seconds without a second
   notification for `0.8.1`.
3. Press “Check for updates” once: it must not create a second parallel
   request; a successful manual check refreshes the same timestamp.
4. Set the scenario to `etag`: the next request returns a cached 304 and “Last
   check” still updates.
5. Set the scenario to `rate-limit`: the next automatic attempt waits for the
   server deadline; pressing “Check for updates” while limited shows the
   localized reason and retry time.
6. Set the scenario to `network-error`: attempts repeat after about 15 seconds
   and “Last check” does not move. Switch to `success`: recovery happens on the
   next retry.
7. Set `up-to-date` and `no-release`: the UI reports the latest version without
   offering a release.
8. Sleep/resume before the deadline sends no request; resume after the deadline
   sends exactly one (requires a real suspend and is NOT VERIFIED in this run).
9. Stop the candidate, then start `downloads-stack-review`: a differing backup
   is archived automatically and the current production config is preserved.
10. Simulate a crash by stopping only `kdockw-v080-diagnostic-release.service`;
    the next start recovers the stale record and launches normally.
11. Run `tools/kdockw-v080-dev-stop-and-restore` twice: the second call prints
    the no-op message and leaves the stable dock alone.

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

---

# 2026-11-29 — Diagnostic architecture refactor after independent review

The candidate documented above did **not** pass the owner's manual
acceptance. An independent architecture review (Codex Sol) reproduced the
failure and identified the architectural cause. The notes below supersede that
candidate; the earlier report remains as historical evidence.

## Why the two previous fixes failed

Both fixes treated the symptom as a synchronous environment-guard problem.

| Attempt | Commit | What it did | Why it still failed |
| --- | --- | --- | --- |
| 1 | `89626b2` | Recorded the production environment and applied `ScopedProduction` around KIO launches | The guard ends when `start()` returns. With a real Wayland window, KIO waits for an activation token and forks later. |
| 2 | `dfe04f3` | Resolved the pinned `KService` in `DockActions` and started `ApplicationLauncherJob` directly under the guard | Still synchronous around `start()`; the asynchronous KProcess/SystemdProcessRunner fork happens after the guard is destroyed. |
| 2 | `033fc9b` | Moved `OpenUrlJob` into a separate helper process | Added a second architecture with its own lost UI delegate, activation context and exit-status handling, and was installed in production. |

The confirmed path is:

```text
DockActions (or LibTaskManager)
  -> KIO::ApplicationLauncherJob::start()
  -> KIO registers an activation-token continuation and returns
  -> guard/Scope exits and the diagnostic environment is restored
  -> KWin returns the activation token
  -> KProcess::setEnv() snapshots the now-diagnostic environment
  -> SystemdProcessRunner puts those values into StartTransientUnit
  -> the normal application receives diagnostic XDG and KDOCKW variables
```

Sol's probe reproduced the clean child without a window, the diagnostic child
with a window and asynchronous token, and the clean child with a pre-supplied
startup ID. The previous isolated probes were valid for their own code paths
but did not exercise the real dock launch path.

## New architecture

The diagnostic instance now runs in the normal user-manager KDE environment.
KDockW isolates only its own data explicitly:

- The candidate receives `KDOCKW_DIAGNOSTIC_CONFIG` with an absolute profile
  path and uses the existing `KSharedConfig::openConfig(path, SimpleConfig)`.
- `KDOCKW_GEOMETRY_TRACE`, `KDOCKW_PREVIEW_CAPTURE_MODE`, mock endpoints,
  scheduler intervals and trace destinations remain bootstrap switches. They
  are read and cached during startup, then every `KDOCKW_*` variable is
  removed before `exec()`.
- `XDG_CONFIG_HOME`, `XDG_DATA_HOME`, `XDG_CACHE_HOME`, `XDG_DATA_DIRS` and
  `XDG_RUNTIME_DIR` are not replaced. The candidate uses the same installed
  KService, icon theme, notification catalog and Flatpak exports as stable.
- The unique KWin authorization Desktop Entry is installed in the normal user
  data home for the session only and removed after a SHA-256 ownership check.
- KNotification uses the normal installed
  `/usr/share/knotifications6/kdockw.notifyrc` and component `kdockw`.
- Diagnostic global shortcuts use the `kdockw-diagnostic` KGlobalAccel group,
  so a manual test cannot overwrite the installed release's user shortcuts.
- `ScopedProduction`, `LaunchEnvironment`, the pinned direct-KService launch
  and `kdockw-open-url-helper` were removed.
- Pinned, new-instance, Desktop Action, Application Catalog and open-URL
  requests use the upstream `TaskManager::TasksModel` methods again. This
  restores KActivities `ResourceInstance::notifyAccessed`, `preferred:`
  launcher URLs, startup feedback, activation tokens, grouping and Flatpak
  semantics.
- Downloads Stack/ Folder Stack use standard `KIO::OpenUrlJob`. Downloads keeps
  `setRunExecutables(false)` and `setShowOpenOrExecuteDialog(false)`.
- Stable restore starts `/usr/bin/kdockw` through the user manager with the
  normal manager environment; no recorded environment is replayed.

### Diagnostic storage inventory

| Data | Location / isolation | Access |
| --- | --- | --- |
| KDockW config | `diagnostics/v080-dev/profiles/<profile>/kdockwrc` via explicit `KSharedConfig` path | read/write |
| Diagnostic log | `diagnostics/v080-dev/logs/kdockw.log` via systemd stdout/stderr | write |
| Release action log | profile `opened-release-urls.log` | append |
| Session record and archive | shared state root, locked with `flock` | read/write |
| Production backup | `diagnostics/v080-dev/backups/` | read/write |
| KWin Desktop Entry | normal `<user data>/applications/kdockw-v080-diagnostic-release.desktop`, unique ID, hash-checked lifecycle | install/remove |
| KGlobalAccel | normal `kglobalshortcutsrc`, separate `kdockw-diagnostic` group | KDE-managed |
| KService / icons / notifyrc / sycoca | normal installed KDE locations | read-only |
| Preview frames and model caches | process-local memory | no disk |
| Qt QML/shader/pipeline cache | normal `~/.cache/kdockw`, managed by Qt | disposable, no KDockW settings |
| Diagnostic cache/state | none; KDockW has no application-owned cache or state directory | — |

### Trash safety

The v0.8.0 candidate has no Trash widget, no `trash:` URL and no
`DeleteOrTrashJob`, `KIO::trash` or `emptyTrash` call. Removing the global
`XDG_DATA_HOME` override therefore does not expose a diagnostic destructive
Trash operation to the real home trash or to mounted-volume `.Trash-$uid`
stores. The launcher test enforces that this remains true. A future Trash
backend must land with its own isolated backend and must not rely on a
temporary `XDG_DATA_HOME`; the unmodified `review/v080-trash-pr8` branch is not
used by this launcher.

## Evidence

### Candidate process

The final candidate runs with the normal KDE environment. Selected
`/proc/<pid>/environ` values:

```text
XDG_DATA_DIRS=/home/stout/.local/share/flatpak/exports/share:/var/lib/flatpak/exports/share:/usr/local/share:/usr/share
XDG_RUNTIME_DIR=/run/user/1000
XDG_CONFIG_HOME=(absent)
XDG_DATA_HOME=(absent)
XDG_CACHE_HOME=(absent)
KDOCKW_DIAGNOSTIC_CONFIG=.../profiles/update-checker-review/kdockwrc
KDOCKW_GEOMETRY_TRACE=1
KDOCKW_PREVIEW_CAPTURE_MODE=cpu-only
```

### Actual pinned handler with a real activation token

A probe used `DockModel` + `DockActions::activate()` on a pinned
`applications:kdockw-env-probe-fixture.desktop` entry, with a real Wayland
surface and an installed KWin authorization entry. The actual child process
reported:

```text
XDG_CONFIG_HOME=(absent)
XDG_DATA_HOME=(absent)
XDG_CACHE_HOME=(absent)
XDG_DATA_DIRS=/home/stout/.local/share/flatpak/exports/share:/var/lib/flatpak/exports/share:/usr/local/share:/usr/share
XDG_RUNTIME_DIR=/run/user/1000
KDOCKW_GEOMETRY_TRACE=(absent)
KDOCKW_PREVIEW_CAPTURE_MODE=(absent)
XDG_ACTIVATION_TOKEN=kwin-341
```

Log: `.agent-work/logs/update-checker-scheduling/dock-actions-normal-env-probe.log`.

This is the `DockActions -> TasksModel::requestNewInstance -> LibTaskManager`
path, not an isolated `ApplicationLauncherJob` probe. The real token proves the
asynchronous continuation was exercised.

### Committed live async regression

`tests/integration/test_wayland_launch_environment.cpp` opens a real Wayland
surface, installs a temporary KWin authorization entry, launches a fixture
through KIO and rejects any `KDOCKW_*` leak or XDG mismatch. It requires a real
`kwin-*` activation token. Result:

```text
PASS: asynchronous Wayland launch preserved the normal XDG environment and no KDOCKW_* leaked
```

Log: `.agent-work/logs/update-checker-scheduling/wayland-launch-environment-integration.log`.

### Stable restore

`tools/kdockw-v080-dev-stop-and-restore` stopped the old candidate and started
`/usr/bin/kdockw` v0.7.2 through the user manager. Its environment contained the
normal Flatpak/XDG data dirs, `XDG_RUNTIME_DIR=/run/user/1000`, and no diagnostic
`XDG_*` or `KDOCKW_*` values. Log:
`.agent-work/logs/update-checker-scheduling/normal-env-restore-before-launch.log`.

### Production configuration

The production config changed between the previous report and this run because
the owner's stable v0.7.2 performed its normal automatic update check on
startup:

```text
before this refactor: 967e381669bc67e6ef89dc7830f1b7870594f7de574a448e637b271ca6258e54
stable after restore: 48d3d333052880d8726e091fe38821f4e070e27bcccba5f6955c8fa0e05d8416
```

The diff contains only `LastAutomaticUpdateAttempt`, `LastSuccessfulUpdateCheck`
and `ReleasesApiETag`; no diagnostic path, profile or `KDOCKW_*` value is
present. The new hash is the baseline for this refactor. Starting the
diagnostic candidate did not change it again.

## Regression tests

- `tests/unit/test_diagnostic_environment.cpp` — explicit config, cached
  bootstrap switches, `KDOCKW_*` removal, XDG and user-variable preservation.
- `tests/unit/test_kdockw_v080_launcher_reliability.sh` — no XDG override in
  the candidate unit, no production-environment replay, no OpenUrl helper,
  Downloads no-executable guard, no destructive Trash path, plus the retained
  state/backup/restore/lock coverage.
- `tests/integration/test_wayland_launch_environment.cpp` — live real-window
  async KWin token and child environment.
- The previous launch-environment unit test was removed together with
  `LaunchEnvironment`; it tested the discarded contract.
- The Python update-checker launcher tests now assert that the normal XDG
  values are preserved and only the explicit diagnostic config/mock paths are
  added.

## Remaining limitations

- A physical owner pointer click on Konsole is still required for final manual
  acceptance. The agent reproduced the same `DockActions::activate()` handler
  with a real Wayland token, but that is not a pointer click.
- A live Settings screenshot and the full rate-limit text still require the
  owner's visual check.
- `clang-format` is unavailable: **NOT VERIFIED**.
- The live async integration test opens a small window and is opt-in; it is not
  part of a default headless CTest run.

## Final verification of the refactor

| Check | Result | Evidence |
| --- | --- | --- |
| Production Release build | PASS | `.agent-work/logs/update-checker-scheduling/build-prod-final-arch.log` |
| Diagnostic Release build | PASS | `.agent-work/logs/update-checker-scheduling/build-diag-final-arch.log` |
| Production CTest | 286/286 passed | `.agent-work/logs/update-checker-scheduling/ctest-prod-final-arch.log` |
| Diagnostic CTest | 292/293 passed; the opt-in live Wayland test was skipped in the default run and passed separately | `.agent-work/logs/update-checker-scheduling/ctest-diag-final-arch.log` |
| Launcher Python suite | 18/18 passed | `kdockw_update_checker_launcher_tests` |
| Live async Wayland regression | PASS, real `kwin-*` token | `.agent-work/logs/update-checker-scheduling/wayland-launch-ctest-final.log` |
| Pinned `DockActions` probe | PASS, real `kwin-341` token | `.agent-work/logs/update-checker-scheduling/dock-actions-normal-env-probe.log` |
| Diagnostic explicit-config test | PASS | `kdockw_diagnostic_environment_tests` |
| Diagnostic fail-closed test | PASS (`WILL_FAIL`) | `kdockw_diagnostic_config_required` |
| Stable restore environment | PASS | `.agent-work/logs/update-checker-scheduling/normal-env-restore-before-launch.log` |
| `msgfmt --check` | PASS | terminal |
| `git diff --check` | PASS | terminal |
| Docs SEO | PASS | terminal |
| PM Compass | critical=0, warning=0 | terminal |
| Obsidian schema | 0 violations | tool result |
| DEB/RPM package builds | **NOT VERIFIED** — not built in this stage | — |
| `clang-format` | **NOT VERIFIED** — executable unavailable | — |

The diagnostic test count changed from 291 to 293:
`kdockw_launch_environment_tests` was removed with `LaunchEnvironment` (-1);
`kdockw_diagnostic_environment_tests` (+1), the live
`kdockw_wayland_launch_environment` (+1) and the fail-closed
`kdockw_diagnostic_config_required` (+1) were added. Production stays at 286
because the new tests are diagnostic-only.

## Owner acceptance checklist for the refactored candidate

The candidate must be running in `update-checker-review`; the safe fixtures are
under `.agent-work/tmp/downloads-fixture/`. Do not run destructive Trash tests.

```sh
cd /home/stout/Documents/vibecoding/kdockw

# Final candidate is started by the agent. After testing:
tools/kdockw-v080-dev-stop-and-restore

# To start again:
tools/kdockw-v080-dev-start --profile update-checker-review --fresh-update-state
```

1. Close the old Konsole windows. Start a new Konsole from the pinned dock
   icon. Record its PID and start time, then inspect the environment:

   ```sh
   pid=<new-konsole-pid>
   tr '\0' '\n' < /proc/$pid/environ | \
     grep -E '^(XDG_|KDOCKW_)' | sort
   ```

   Expected: the normal user `XDG_DATA_DIRS` and
   `XDG_RUNTIME_DIR=/run/user/1000`; no diagnostic `XDG_CONFIG_HOME`,
   `XDG_DATA_HOME`, `XDG_CACHE_HOME`, `KDOCKW_GEOMETRY_TRACE` or
   `KDOCKW_PREVIEW_CAPTURE_MODE`.

2. Start Dolphin, the browser and one Flatpak application from the dock.
   Check the same environment in each child process.
3. Open a file and a folder from the Downloads Stack. The file must open in
   the default application, not execute. The folder must open in Dolphin. The
   final update-checker candidate uses the normal Downloads folder; the safe
   fixture is exercised by the `downloads-stack-review` profile in step 8.
4. Check startup feedback, window focus and task grouping for pinned apps,
   new instances and middle-click.
5. Set the scenario to `next` and wait for the next check (or press “Check for
   updates”). Confirm one Plasma notification for `0.8.2` and that the same
   version is not announced twice. Invoke its Open action and confirm the
   release URL is logged in
   `diagnostics/v080-dev/profiles/update-checker-review/opened-release-urls.log`.
6. Set the scenario to `rate-limit`, wait for the retry deadline and open
   Settings → About. Confirm the full Russian rate-limit explanation and the
   next allowed check time are visible without clipping.
7. Run `tools/kdockw-v080-dev-stop-and-restore`. Confirm:
   `/usr/bin/kdockw` v0.7.2 is running, its environment is the normal KDE
   environment, the diagnostic Desktop Entry and mock service are gone, and
   `~/.config/kdockwrc` is unchanged.
8. Start `downloads-stack-review` with the safe fixture, confirm the candidate
   runs in the normal environment, then restore stable again.
9. Report the accepted result. Do not mark the task done before this check.

## Final candidate after live profile switching

The final candidate was installed from the refactor code and started from a
terminal deliberately carrying the old diagnostic `XDG_CONFIG_HOME`,
`XDG_DATA_HOME`, `XDG_CACHE_HOME`, `XDG_DATA_DIRS`, `KDOCKW_GEOMETRY_TRACE` and
`KDOCKW_PREVIEW_CAPTURE_MODE` values. The launcher used the user manager's
normal environment and printed:

```text
Ignoring inherited diagnostic XDG_CONFIG_HOME; production config home: /home/stout/.config
```

- Version: `0.8.0-dev`
- GNU Build ID: `58c17a9303152753287a997188340297235ff282`
- Stage binary SHA-256: `dcd6647f8afbd26d64d03b1a32c27055e8d0ff3fad71aed41a65adddf2a2011e`
- Source/stage Build ID match; no `kdockw-open-url-helper` is installed.
- Code HEAD for the binary: `15fdf457e0bf20c67a6b8c3db9b1103779982f5e`;
  later documentation-only commits do not change the binary.
- Profile: `update-checker-review`; scenario: `rate-limit`.
- Service `kdockw-v080-diagnostic-release.service` and the loopback mock are
  active.
- `LastSuccessfulUpdateCheck=2026-11-29T16:08:40.160Z`,
  `LastNotifiedReleaseVersion=0.8.1`,
  `ReleaseApiRetryAfter=2026-11-29T16:10:40.211Z`.
- `KNotification` delivered `appName=KDockW`, desktop-entry hint
  `com.thicking.kdockw`.
- KGlobalAccel contains the separate `[kdockw-diagnostic]` group.
- The KWin entry exists only for this session:
  `~/.local/share/applications/kdockw-v080-diagnostic-release.desktop`.

Profile switch sequence, all from the contaminated terminal:

1. `update-checker-review` candidate, normal environment.
2. Stop/restore: `/usr/bin/kdockw` v0.7.2, normal XDG, no `KDOCKW_*`, mock
   stopped, owned Desktop Entry removed, session archived.
3. `downloads-stack-review` with
   `--downloads-dir .agent-work/tmp/downloads-fixture`, normal environment.
4. Stop/restore: stable v0.7.2, normal environment, session archived.
5. Final `update-checker-review` candidate, normal environment.

Logs:

- `.agent-work/logs/update-checker-scheduling/final-switch-restore-1.log`
- `.agent-work/logs/update-checker-scheduling/final-switch-start-update-checker-1.log`
- `.agent-work/logs/update-checker-scheduling/final-switch-restore-2.log`
- `.agent-work/logs/update-checker-scheduling/final-switch-start-downloads.log`
- `.agent-work/logs/update-checker-scheduling/final-switch-restore-3.log`
- `.agent-work/logs/update-checker-scheduling/final-switch-start-update-checker-final.log`
- `.agent-work/logs/update-checker-scheduling/candidate-env-final.log`
- `.agent-work/logs/update-checker-scheduling/stable-env-after-restore-1.log`
- `.agent-work/logs/update-checker-scheduling/stable-env-after-restore-2.log`
- `.agent-work/logs/update-checker-scheduling/stable-env-after-restore-3.log`

The production config SHA-256 was
`48d3d333052880d8726e091fe38821f4e070e27bcccba5f6955c8fa0e05d8416` before the
switches and remains identical after the final candidate start. Its mtime is
still the stable v0.7.2 startup update-check time. The earlier historical
baseline `967e3816…` is retained only as pre-refactor evidence.

## Owner acceptance — 2026-11-29

The owner completed the manual acceptance and confirmed:

- clean Konsole environment;
- normal applications launched with the real user settings;
- Diagnostic Environment Leakage is absent;
- the complete Rate Limit message is visible, including the date and time of
  the next allowed check;
- recovery after Rate Limit;
- automatic schedule;
- a real Plasma system notification for version 0.8.2;
- notification deduplication.

The Update Checker Scheduling task is therefore `done`. The agent did not run
these pointer/visual scenarios itself; they are recorded from the owner's
confirmation. The previously recorded NOT VERIFIED items remain:
full DEB/RPM package builds, `clang-format`, and the real logind wake scenario.

