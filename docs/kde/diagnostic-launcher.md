# Diagnostic Launcher and Session Lifecycle

The v0.8.0 diagnostic launcher runs an isolated KDockW candidate against the
real Plasma Wayland session without touching the installed stable dock or the
production configuration. `tools/kdockw-v080-dev-start` and
`tools/kdockw-v080-dev-stop-and-restore` set the v0.8.0 version, build, service
and profile names, then delegate to the shared v0.7 launcher implementation.

## Paths

| Purpose | Path |
| --- | --- |
| Isolated build and stage | `build/v080-diagnostic-release/` |
| Diagnostic root | `diagnostics/v080-dev/` |
| Per-profile config | `diagnostics/v080-dev/profiles/<profile>/kdockwrc` |
| Per-profile XDG config | `diagnostics/v080-dev/profiles/<profile>/xdg-config/` |
| Production backup | `diagnostics/v080-dev/backups/kdockwrc.production[.<profile>]` |
| Worktree-local restore record | `diagnostics/v080-dev/launcher-state/restore-state` |
| Shared active-session record | `${XDG_STATE_HOME:-$HOME/.local/state}/kdockw-diagnostic-session/active-session` |
| Shared lock and archive | same directory: `lock`, `archive/` |

The shared record is outside every Git worktree. Two launcher copies therefore
see the same desktop-wide diagnostic session instead of believing that they
each own it. Build, profile and runtime data remain worktree-local.

`KDOCKW_DIAGNOSTIC_SESSION_ROOT` redirects the shared record for tests.
`KDOCKW_TEST_DIAGNOSTIC_ROOT` redirects the worktree-local diagnostic root.

## Start

`--profile NAME` selects an isolated config and XDG config directory. Without
it, the default `diagnostics/v080-dev/config/kdockwrc` is used. The launcher:

1. Takes the lock, validates the candidate build and the installed stable
   binary, and verifies the Plasma session through the user systemd manager.
2. Reads the shared active-session record. An active service or a running
   recorded candidate refuses the launch. A record whose service and candidate
   are both gone is recovered as a crashed/rebooted session: only the exact
   recorded Desktop Entry is removed after its SHA-256 is checked, the user
   Sycoca is refreshed, and the stale record is archived.
3. Preserves the exact production `kdockwrc`. A matching backup is reused. A
   differing backup is archived with a unique timestamped name and replaced
   only when no active session owns it. The copy is verified byte-for-byte and
   keeps mode and ownership before any runtime state changes.
4. Refreshes the isolated install tree, checks the ELF GNU Build ID, the
   Russian catalog and the generated KWin authorization Desktop Entry.
5. Writes the versioned local and shared session records atomically, installs
   the Desktop Entry, and starts a transient systemd user unit with the
   isolated config, data, cache and profile environment.

The record contains the candidate and stable executables, Desktop Entry path
and hash, runtime/data directories, service names, diagnostic root, backup
path, profile, worktree, start time, and Git commit/branch/upstream metadata.
Missing upstream is recorded as empty and is a normal local-branch state;
detached HEAD is recorded as `DETACHED`. The launcher never creates an upstream
or runs `push`.

## Restore

`tools/kdockw-v080-dev-stop-and-restore` also takes the lock. It uses the shared
record when present and falls back to the worktree-local record. A repeated
restore with no record prints `No active KDockW diagnostic session is recorded;
nothing to restore.` and succeeds.

Restore validates every recorded path and service name before acting. It:

1. Verifies that an active service runs the recorded candidate, then stops it.
2. Refuses to continue if a candidate process remains outside the service, if
   another KDockW executable is running, or if the recorded Desktop Entry hash
   no longer matches. In those cases the record is preserved for manual
   inspection.
3. Removes only the owned Desktop Entry, refreshes the same user Sycoca, and
   archives the completed session and local records.
4. Starts the installed stable binary unless it is already running. The stable
   dock is never started on top of an existing instance.

The production configuration is never overwritten by restore; the backup is a
safety copy, not a rollback source. This avoids restoring an old configuration
over a newer one.

## Update-checker review profile

`--profile update-checker-review` enables a loopback-only Releases API mock (no
request reaches GitHub) and runs a compact diagnostic schedule of 60 seconds
between successful checks and 15 seconds for a transient retry. The candidate
logs the shortened schedule; production builds ignore both environment
variables and still use three hours and 15 minutes. Mock versions are computed
from the candidate version, not hard-coded: `0.8.0` produces `0.8.1` and
`0.8.2`, and `up-to-date` uses `0.7.0`.

The launcher copies the staged `kdockw.notifyrc` and
`com.thicking.kdockw.desktop` into the isolated runtime `XDG_DATA_HOME` and
prepends the staged `share` directory to `XDG_DATA_DIRS`. The KNotification
event ID is `release-update`; the Desktop Entry identity is
`com.thicking.kdockw`. The profile also enables `kf.notifications.debug` so the
actual `Calling notify on "Popup"` path is recorded in the candidate log.

The scenario file
`diagnostics/v080-dev/profiles/update-checker-review/scenario` is read for every
mock request:

| Value | Mock response |
| --- | --- |
| `success` | First computed release (for `0.8.0-dev`: `0.8.1`) |
| `next` | Second computed release (for `0.8.0-dev`: `0.8.2`) |
| `up-to-date` | Previous release (`0.7.0` for a `0.8.0-dev` candidate) |
| `etag` | Serves the selected computed release, then `304 Not Modified` after the ETag is cached |
| `temporary-error` | First request `503`, later requests the first computed release (recovery) |

For `success`, `next` and `etag`, the diagnostic `X-KDockW-Diagnostic-Release`
header selects either the first or the second computed version. The two
Settings buttons therefore work without editing the scenario file; `next`
remains the default second-version scenario.
| `network-error` | Every request `503` |
| `rate-limit` | `429` with `Retry-After: 60` and `X-RateLimit-Reset` |
| `invalid-json` | HTTP 200 with malformed JSON |
| `no-release` | HTTP 200 with an empty release list |

Start a fresh scenario with:

```sh
tools/kdockw-v080-dev-start --profile update-checker-review --fresh-update-state
```

Edit the scenario file while the candidate runs. `success` and `etag` exercise
the automatic timer; `next` produces a second newer release and a second
notification; `rate-limit` shows the localized manual-check reason and the
delayed automatic retry; `temporary-error` exercises the 15-second diagnostic
retry and recovery. The release-action log is
`diagnostics/v080-dev/profiles/update-checker-review/opened-release-urls.log`.
To exercise the notification action without a pointer, ask the Plasma
notification server to invoke the recorded notification ID:

```sh
qdbus6 org.freedesktop.Notifications /org/freedesktop/Notifications \
  org.kde.NotificationManager.InvokeAction <notification-id> default
```

The diagnostic log then records the canonical release URL.

## User application environment

The candidate's own process keeps the isolated XDG paths and diagnostic
switches. User applications launched from the dock must not inherit them. The
launcher records the production values from the user systemd manager in
`launcher-state/production-environment`, including explicit `unset:` records
for variables that were originally absent. `LaunchEnvironment` applies that
snapshot around KIO application/URL launches and removes all `KDOCKW_*`
variables. Pinned and new-instance actions resolve their `KService` in
`DockActions` and start the KIO job there; delegating to LibTaskManager
`requestNewInstance` would create the job after the guard returns. Existing
window activation does not launch a process. Downloads Stack file opens and
Folder Stack directory opens use the installed `kdockw-open-url-helper`
started with the production environment, because `KIO::OpenUrlJob` also forks
asynchronously after `start()`. Internal Trash/KIO operations stay in the
candidate process with the diagnostic environment. `XDG_RUNTIME_DIR` is preserved.

The launcher determines the production config home from the user manager, a
verified `KDOCKW_PLASMA_CONFIG_HOME`, a non-diagnostic inherited value, or
`$HOME/.config`. Diagnostic paths are ignored, so a terminal contaminated by a
previous candidate can start another profile without manual `unset`. Stable
restore applies the same production environment with `/usr/bin/env`, including
`-u` for variables that should be absent.

## Failure recovery

- **Interrupted start:** the shared record may exist without an active service.
  The next start or restore sees that both the service and candidate are gone,
  removes only the recorded Desktop Entry after hash verification, and
  archives the record.
- **Interrupted restore:** the record is archived only after the candidate is
  stopped and the owned Desktop Entry is removed. A repeated restore is a
  no-op.
- **Reboot or systemd manager restart:** transient units disappear, but the
  filesystem record remains; recovery uses the recorded executable, service
  and hash, not a PID alone.
- **Stale PID reuse:** process identity is checked through
  `/proc/<pid>/exe`, the service `MainPID`, and the recorded executable. A
  reused PID with a different executable is not stopped.
- **Changed or missing stage executable:** restore does not require the
  candidate binary to exist; it removes the recorded authorization entry and
  starts stable. A running candidate whose executable cannot be verified is
  left alone with the record preserved.
- **Unwritable state or backup:** the launcher stops before installing the
  Desktop Entry or starting the candidate. Existing files are not removed.

## Tests

`tests/unit/test_kdockw_v080_launcher_reliability.sh` covers state
round-tripping, legacy seven-line records, malformed/incomplete records,
backup reuse and rotation, active-backup protection, hash-checked Desktop Entry
removal, missing upstream and detached HEAD, linked worktrees, lock contention,
unique archive names, repeated no-op restores and corrupt-record preservation.
It uses only temporary fixtures and never touches the owner's production
configuration.

The live switching procedure is:

```sh
cd /home/stout/Documents/vibecoding/kdockw
tools/kdockw-v080-dev-start --profile update-checker-review
tools/kdockw-v080-dev-stop-and-restore
tools/kdockw-v080-dev-start --profile downloads-stack-review
tools/kdockw-v080-dev-stop-and-restore
```

Only one diagnostic candidate can be active at a time because the candidate
service and KWin authorization Desktop ID are desktop-wide.
