# Diagnostic Launcher and Session Lifecycle

The v0.8.0 diagnostic launcher runs the staged KDockW candidate in the normal
Plasma Wayland session. It does **not** replace the process-wide XDG paths.
Only KDockW-owned diagnostic data and KDockW bootstrap switches are explicit;
KService, icons, KNotification, KIO, Flatpak and every user application keep
the installed desktop environment.

`tools/kdockw-v080-dev-start` and
`tools/kdockw-v080-dev-stop-and-restore` set the v0.8.0 version, build, service
and profile names, then delegate to the shared v0.7 launcher implementation.

## Paths and diagnostic storage

| Purpose | Path / mechanism |
| --- | --- |
| Isolated build and stage | `build/v080-diagnostic-release/` |
| Diagnostic root | `diagnostics/v080-dev/` |
| Explicit KDockW config | `diagnostics/v080-dev/profiles/<profile>/kdockwrc` via `KDOCKW_DIAGNOSTIC_CONFIG` |
| Diagnostic log | `diagnostics/v080-dev/logs/kdockw.log` |
| Release-open action log | `diagnostics/v080-dev/profiles/<profile>/opened-release-urls.log` |
| Diagnostic Trash fixtures | `diagnostics/v080-dev/profiles/<profile>/trash-fixtures/` |
| Diagnostic Trash store | `diagnostics/v080-dev/profiles/<profile>/trash-store/` |
| Production backup | `diagnostics/v080-dev/backups/kdockwrc.production[.<profile>]` |
| Profile config refresh backup | `diagnostics/v080-dev/backups/profile-config/` |
| Worktree-local restore record | `diagnostics/v080-dev/launcher-state/restore-state` |
| Shared active-session record | `${XDG_STATE_HOME:-$HOME/.local/state}/kdockw-diagnostic-session/active-session` |
| Shared lock and archive | same directory: `lock`, `archive/` |
| KWin authorization entry | `<normal user data home>/applications/kdockw-v080-diagnostic-release.desktop` |
| Diagnostic KGlobalAccel group | `kdockw-diagnostic` in the normal `kglobalshortcutsrc` |
| Qt QML/shader/pipeline cache | normal `~/.cache/kdockw`, managed by Qt and disposable |

There is no separate diagnostic `XDG_CONFIG_HOME`, `XDG_DATA_HOME`,
`XDG_CACHE_HOME` or `XDG_DATA_DIRS`. KDockW keeps no application-owned cache
or state directory in v0.8.0: the config file is the only persistent KDockW
state, and preview frames/caches are process-local. Qt may write its normal
QML, shader and pipeline caches under `~/.cache/kdockw`; those are disposable
Qt caches and contain no KDockW settings or diagnostic state. Shared KDE
resources such as KService, the icon theme, the notification catalog and KWin's
sycoca are read from the normal installed locations.

The shared record is outside every Git worktree. Two launcher copies therefore
see the same desktop-wide diagnostic session instead of believing that they
each own it. Build, profile and diagnostic logs remain worktree-local.

`KDOCKW_DIAGNOSTIC_SESSION_ROOT` redirects the shared record for tests.
`KDOCKW_TEST_DIAGNOSTIC_ROOT` redirects the worktree-local diagnostic root.

## Start

`--profile NAME` selects an explicit diagnostic config. Without it, the
default `diagnostics/v080-dev/config/kdockwrc` is used. The v0.8 wrappers detect
the installed `kdockw` version when `KDOCKW_STABLE_VERSION` is unset; the
shared launcher still verifies the installed binary path, exact version and
restore ownership. An explicit `KDOCKW_STABLE_VERSION` remains available for a
known baseline. The launcher:

1. Takes the lock, validates the candidate build and the installed stable
   binary, and verifies the Plasma session through the user systemd manager.
   Terminal XDG values are ignored for this check; the user manager is the
   source of truth.
2. Reads the shared active-session record. An active service or a running
   recorded candidate refuses the launch. A record whose service and candidate
   are both gone is recovered as a crashed/rebooted session: only the exact
   recorded Desktop Entry is removed after its SHA-256 is checked, the user
   Sycoca is refreshed, and the stale record is archived.
3. Preserves the exact production `kdockwrc`. A matching backup is reused. A
   differing backup is archived with a unique timestamped name and replaced
   only when no active session owns it. The copy is verified byte-for-byte and
   keeps mode and ownership before any runtime state changes.
4. An absent or empty diagnostic profile is seeded once from the current
   production `kdockwrc`. A non-empty profile is never replaced implicitly.
   Pass `--refresh-config` with `--profile` to replace an existing profile with
   a current copy of the installed user's configuration, including
   `DockEntries`, `PinnedLaunchers`, widgets, folders, icon layout, sizes,
   animations and appearance. The previous profile config is archived under
   `diagnostics/v080-dev/backups/profile-config/`; the production file is only
   read. `--refresh-config` is refused with `--preflight-only`.
5. Refreshes the isolated install tree, checks the ELF GNU Build ID, the
   Russian catalog and the generated KWin authorization Desktop Entry.
6. Writes the versioned local and shared session records atomically, installs
   the uniquely named Desktop Entry into the normal user data home, refreshes
   sycoca, and starts a transient systemd user unit. The unit inherits the
   user manager's normal KDE environment and receives only the explicit
   diagnostic config path and KDockW bootstrap switches.

The record contains the candidate and stable executables, Desktop Entry path
and hash, normal data home and data dirs, service names, diagnostic root,
backup path, profile, worktree, start time, and Git commit/branch/upstream
metadata. Missing upstream is recorded as empty and is a normal local-branch
state; detached HEAD is recorded as `DETACHED`. The launcher never creates an
upstream or runs `push`.

The launcher refuses to start while any KDockW process is running. Stop the
installed stable first. A stable restored by the diagnostic restore script may
run under the transient `kdockw-v080-restored.service` in addition to Plasma's
`app-com.thicking.kdockw@*.service`; stop both before a candidate launch.

`KDOCKW_GEOMETRY_TRACE`, `KDOCKW_PREVIEW_CAPTURE_MODE`, task/media
diagnostics, mock endpoints, scheduler intervals and trace destinations are
bootstrap switches. KDockW reads and caches them during startup and removes
every `KDOCKW_*` variable before entering the event loop. Standard XDG values
and user variables are never changed.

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
4. Starts the installed stable binary through the user manager unless it is
   already running. No recorded environment is replayed: stable receives the
   manager's normal KDE environment. The stable dock is never started on top of
   an existing instance.

The production configuration is never overwritten by restore; the backup is a
safety copy, not a rollback source. This avoids restoring an old configuration
over a newer one.

## Update-checker review profile

`--profile update-checker-review` enables a loopback-only Releases API mock (no
request reaches GitHub) and runs a compact diagnostic schedule of 60 seconds
between successful checks and 15 seconds for a transient retry. Production
builds ignore both interval variables and still use three hours and 15 minutes.
Mock versions are computed from the candidate version, not hard-coded: `0.8.0`
produces `0.8.1` and `0.8.2`, and `up-to-date` uses `0.7.0`.

KNotification uses the normal installed
`/usr/share/knotifications6/kdockw.notifyrc` and component name `kdockw`. The
event ID is `release-update`. Plasma therefore displays the same component,
icon and action semantics as the installed release without copying a private
notification catalog or replacing the production one. The profile enables
`kf.notifications.debug` so the actual `Calling notify on "Popup"` path is
recorded in the candidate log.

The unique Desktop Entry
`kdockw-v080-diagnostic-release.desktop` grants the staged executable the KWin
interfaces `org_kde_plasma_window_management`,
`org_kde_plasma_activation_feedback` and `zkde_screencast_unstable_v1`. KWin's
path-based lookup resolves it to the candidate executable, while the runtime
desktop file name remains `com.thicking.kdockw` so the window identity, icon
and grouping match the installed dock. The entry lives only for the diagnostic
session and is removed after a SHA-256 ownership check.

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
| `network-error` | Every request `503` |
| `rate-limit` | `429` with `Retry-After: 60` and `X-RateLimit-Reset` |
| `invalid-json` | HTTP 200 with malformed JSON |
| `no-release` | HTTP 200 with an empty release list |

For `success`, `next` and `etag`, the diagnostic
`X-KDockW-Diagnostic-Release` header selects either the first or the second
computed version. The two Settings buttons therefore work without editing the
scenario file; `next` remains the default second-version scenario.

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

## Diagnostic Trash backend

Every diagnostic session receives `KDOCKW_DIAGNOSTIC_TRASH=1`, an absolute
fixture root and an absolute store path under its profile. The Trash widget
therefore never uses the production KIO trash, `trashrc`, home Trash or
mounted-volume `.Trash-$uid` stores while the diagnostic candidate runs. The
production build ignores these variables and keeps the standard KIO backend.

`tools/kdockw-v080-trash-fixtures reset --profile trash-widget-review` creates
safe files (plain, spaces, Unicode, nested folder, user `.desktop`, safe
symlinks and a broken symlink), an empty store and a target outside the fixture
root for escape testing. `status` prints both trees; `paths` prints the values
for scripts; `lock-store` / `unlock-store` make the store read-only for a safe
move/empty error test. The reset command refuses to remove the diagnostic root itself.

If the paths are missing, relative, symlinked or overlap a production Trash or
user data location, the diagnostic backend is unavailable. Move, Empty and Open
then fail closed with a diagnostic message; they never fall back to production
Trash. The backend opens `<store>/files/`, not `trash:/`. A diagnostic session
without both paths is refused rather than silently using production storage.

## User application environment

The candidate and every application it launches share the normal user-manager
KDE environment. There is no `ScopedProduction`, no temporary environment
mutation around KIO jobs, and no `kdockw-open-url-helper`.

Pinned applications, middle-click, New Instance, Desktop Actions, Application
Catalog, Open With and drag/open-file requests use the upstream
`TaskManager::TasksModel::requestActivate`, `requestNewInstance` and
`requestOpenUrls` semantics. This preserves KActivities
`ResourceInstance::notifyAccessed`, `preferred:` launcher URLs, startup
feedback, the asynchronous Wayland activation token, window grouping, Flatpak
and accessibility. Existing-window activation never launches a process.

Downloads Stack opens files with `KIO::OpenUrlJob` and keeps
`setRunExecutables(false)` and `setShowOpenOrExecuteDialog(false)`, so a
downloaded executable or desktop file is never run implicitly. Folder Stack
uses the same standard `OpenUrlJob` for directories and files. Release URL
opening uses `QDesktopServices::openUrl`.

### Destructive Trash safety

The v0.8.0 diagnostic candidate has no Trash widget, no `trash:` URL and no
`DeleteOrTrashJob`, `KIO::trash` or `emptyTrash` call. With normal XDG paths
active, a diagnostic profile therefore has no path to the user's home trash or
to mounted-volume `.Trash-$uid` stores. The launcher must stay fail-closed: do
not add a Trash backend to a diagnostic profile until the separate Trash review
implements its own isolated backend. The unmodified `review/v080-trash-pr8`
branch is not run by this launcher.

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
- **Contaminated terminal:** terminal XDG and KDOCKW values are not used for
  the candidate. The transient unit inherits the user manager's environment,
  and the launcher resolves the production config home from the manager, a
  verified Plasma config home, or the non-diagnostic default.

## Tests

`tests/unit/test_kdockw_v080_launcher_reliability.sh` covers state
round-tripping, legacy seven-line records, malformed/incomplete records,
backup reuse and rotation, active-backup protection, hash-checked Desktop Entry
removal, missing upstream and detached HEAD, linked worktrees, lock contention,
unique archive names, repeated no-op restores and corrupt-record preservation.
It also asserts that the candidate systemd unit contains no XDG override, that
the obsolete production-environment replay and OpenUrl helper are gone, that
Downloads Stack keeps the no-executable guard, and that this branch has no
destructive Trash path. It uses only temporary fixtures and never touches the
owner's production configuration.

`tests/unit/test_diagnostic_environment.cpp` proves that the explicit
diagnostic config is used, that the bootstrap switches are cached, and that
`clearDiagnosticLaunchEnvironment()` removes only `KDOCKW_*` while preserving
custom XDG and user variables.

`tests/unit/test_trash_state.cpp` covers the production/diagnostic backend
split, fixture-root escape, symlink targets, fail-closed invalid paths,
`file://localhost` normalization, duplicate-free error presentation and
reentrant result accounting. `tests/unit/test_kdockw_v080_launcher_reliability.sh`
checks that the diagnostic unit receives the fixture/store paths and that the
diagnostic backend contains no KIO trash operation.

`tests/integration/test_wayland_launch_environment.cpp` is the live async
regression. It opens a real Wayland surface, obtains a real KWin activation
token and launches a fixture through KIO. The fixture reports its actual
environment; the test rejects any `KDOCKW_*` leak and requires the normal XDG
values to match. It is opt-in because it opens a window:

```sh
KDOCKW_WAYLAND_INTEGRATION=1 ctest --test-dir build/v080-diagnostic-release \
  -R kdockw_wayland_launch_environment
```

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
