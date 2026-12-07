# Release Update Checker

KDockW checks the public GitHub Releases API asynchronously through Qt Network.
The singleton is owned by `Application`, so dock surfaces and the independent
settings QML engine share one request and one result.

## Automatic schedule

Automatic checks use one single-shot `QTimer`; there is no network polling.
The next deadline is computed from persisted UTC timestamps:

- The three-hour interval starts at `LastSuccessfulUpdateCheck`.
- With no successful history, a check runs at startup.
- A successful check restarts the three-hour interval.
- A failed attempt is retried after 15 minutes, but never before the remaining
  three-hour interval and never before a GitHub rate-limit deadline.
- The later of the local retry deadline and the server deadline wins.
- A successful manual check also updates `LastSuccessfulUpdateCheck` and
  restarts the automatic interval.
- Disabling automatic checks stops the timer; enabling them re-evaluates the
  schedule immediately.

A restart never grants a fresh interval because the success timestamp is read
from `kdockwrc`. `LastAutomaticUpdateAttempt` is written for every check attempt
(automatic or manual) and is kept for diagnostics and the persisted 15-minute
backoff. It is not the source of the three-hour interval.

The timer is bounded to one hour so a wall-clock jump is noticed without a
request loop. Timestamps in the future, or server deadlines further than seven
days ahead, are treated as recoverable clock skew rather than an indefinite
block. In that case at most one check runs, after which normal scheduling
resumes.

## Wake and resume

The checker subscribes to the system D-Bus signal
`org.freedesktop.login1.Manager.PrepareForSleep(bool)` and re-evaluates the
schedule on wake (`false`). A due check runs once; a check that is not due waits
for the remaining time. Missed intervals are not queued, and an in-flight
request is never duplicated. If logind or the system bus is unavailable, the
timer and the startup evaluation remain the fallback.

## HTTP and cache rules

- Production requests use only
  `https://api.github.com/repos/thicking/kdockw/releases?per_page=100` and
  never attach an authentication token.
- A GitHub `Link: rel="next"` catalog page is followed (up to five pages) and
  the pages are combined before selection. The first page's ETag is retained;
  a 304 reuses the validated cached release.
- Qt's transfer timeout is 15 seconds. The decoded response is capped at
  1 MiB, and only HTTP 200 or a cache-backed HTTP 304 is considered successful.
- Requests include `If-None-Match` when a GitHub ETag is stored. A 304 reuses
  the previously validated release result and refreshes the successful-check
  timestamp.
- A temporary network or API error leaves the cached release, ETag and
  successful-check timestamp intact.
- Redirects are limited to the same origin. The API response's `html_url` is
  accepted only when it exactly matches the canonical KDockW release URL for
  its `kdockw-vX.Y.Z` tag.

## Rate limits

HTTP 429 is always a rate limit. HTTP 403 is treated as one only when GitHub
signals it with `Retry-After`, `X-RateLimit-Remaining: 0`, a future
`X-RateLimit-Reset`, or a rate-limit/abuse-detection message. An ordinary 403 is
a failure, not a server deadline.

`Retry-After` accepts both delta-seconds and an HTTP-date. The parser also reads
`X-RateLimit-Reset` and keeps the later usable deadline. Without usable headers,
the existing one-hour fallback applies. `X-RateLimit-Remaining: 0` on an
otherwise successful response also stores the reset deadline.

The deadline is persisted in `ReleaseApiRetryAfter`, so restarting the dock does
not bypass it. Automatic checks wait for it. Manual checks are also refused
while it is active, and Settings shows the reason and the earliest retry time
instead of silently doing nothing. The detail label wraps to the available
width and the FormCard height grows with it, so the retry time is not clipped.

## Update channels and version selection

The accepted **Stable** channel offers only non-draft stable tags matching
`kdockw-vX.Y.Z`. The **Beta** channel offers stable tags plus public
`beta.N`/`rc.N` prereleases. Drafts, alpha/nightly/development tags, arbitrary
test tags, and releases whose GitHub `prerelease` flag disagrees with the tag
are ignored. A stable tag incorrectly flagged prerelease is never offered.

Selection uses SemVer 2.0.0 precedence, not GitHub order:

- `0.8.0-beta.2 < 0.8.0-beta.10 < 0.8.0-rc.1 < 0.8.0`;
- `0.8.0 < 0.8.1-beta.1 < 0.8.1`;
- build metadata is ignored and the optional `v` prefix is accepted;
- the internal `-dev` suffix sorts below all public prereleases.

Equal or older versions are never offered, including after a Beta -> Stable
channel switch. Stable is the effective default when `UpdateChannel` is absent
for a stable or internal-dev build; a public beta/RC build defaults to Beta.
An explicitly saved channel is preserved. An invalid stored value safely falls
back to Stable. Changing the channel clears an incompatible cached release and
the catalog ETag, and performs one immediate check when automatic checks are
enabled. It never overrides disabled automatic checks.

## KDE notifications

Notifications use KF6 KNotifications. The `kdockw.notifyrc` file defines the
low-urgency popup event and is installed under `knotifications6/` using ECM's
`${KDE_INSTALL_KNOTIFYRCDIR}`. The notification action opens only the canonical
release URL. KDockW does not change Plasma's Do Not Disturb setting.

`LastNotifiedReleaseVersion` deduplicates announcements across successful 200
responses, 304 responses, restarts, wake-ups and temporary API errors. A truly
newer release in the selected channel produces one new notification. Beta and
RC releases use a pre-release title and the full `v0.8.0-beta.2` tag; stable
releases keep the existing notification text.

The UI preferences, `UpdateChannel`, latest validated release, ETag,
successful check time, attempt time, notification deduplication version, and
rate-limit backoff use the existing KConfigXT `General` group in `kdockwrc`.
`UpdateChannel=0` is Stable and `1` is Beta. No new user-visible interval
setting was added.

## Manual KDE notification test

The diagnostic build has an opt-in notification test panel in Settings → About.
It is enabled only when `KDOCKW_DIAGNOSTIC_BUILD=ON` and
`KDOCKW_DIAGNOSTIC_RELEASE_MOCK=1` are set. The endpoint must be an HTTP URL
bound to the literal loopback address `127.0.0.1` or `::1` and use the Releases
API path. An invalid or missing endpoint fails closed; it never falls back to
GitHub while mock mode is selected. Production builds ignore these variables
and always use the canonical GitHub API endpoint.

`tools/kdockw-update-checker-manual-test.py` starts a loopback-only HTTP mock
and a diagnostic binary together. Before launch, it registers a separate
KService desktop entry with the exact diagnostic executable and KWin Wayland
interfaces, then verifies that KService resolves it. It does not pass
`--desktopfile`, so KDockW keeps its runtime Desktop ID `com.thicking.kdockw`.
The candidate runs directly as a child process; it does not create a systemd
unit. Its two fixtures are stable releases `kdockw-v0.3.1` and `kdockw-v0.3.2`;
requests select one through a diagnostic header. The application uses a
separate `diagnostics/update-checker-notification-e2e/kdockwrc` file for all
settings and checker state, including ETag and notification deduplication. It
does not redirect `XDG_CONFIG_HOME` or `XDG_DATA_HOME`, and does not change the
user's `kdockwrc`.

The launcher takes session and XDG paths from the active `plasmashell` process,
using the user systemd manager as fallback; it never requires terminal XDG
values to match. The separate `update-channel-review` profile sets the mock
scenario to a synthetic catalog containing `0.7.2`, `0.8.0-beta.1`,
`0.8.0-beta.2`, `0.8.0-rc.1`, `0.8.0`, `0.8.1-beta.1`, an ignored
`0.9.0-dev`, and a draft `0.9.0`. Stable selects `0.8.0`; Beta selects
`0.8.1-beta.1`. No fixture is published as a GitHub release. Immediately after spawn, it verifies the diagnostic executable
and an allowlist of session/mock variables through `/proc/<pid>`. Because
`/proc/<pid>/environ` can be briefly empty while `exec` installs the new address
space, verification waits for a stable, fully populated observation with a
bounded timeout. It still fails on a persistent mismatch.

Diagnostic mock versions are computed from the installed candidate rather
than hard-coded: `0.8.0-dev` produces `0.8.1` and `0.8.2`. The `next` mock
scenario serves the second version, so a notification and its action can be
exercised again without weakening production version comparison or
deduplication.

In mock mode, the notification action is still a real KF6 KNotifications
action, but opening the release is intercepted after canonical URL validation
and appended to `opened-release-urls.log`. No browser is started. The
`update-checker-review` launcher installs the staged `kdockw.notifyrc` and
`com.thicking.kdockw.desktop` into the isolated `XDG_DATA_HOME` and adds the
staged `share` directory to `XDG_DATA_DIRS`, so the event catalog and desktop
identity do not depend on the installed stable version. The launcher
refuses to run if another `kdockw` process exists. Do not run the test against
a currently running dock; close it manually first, then run:

```sh
cmake -S . -B build/update-checker-notification-e2e \
  -DCMAKE_BUILD_TYPE=Release -DKDOCKW_DIAGNOSTIC_BUILD=ON -DBUILD_TESTING=ON
cmake --build build/update-checker-notification-e2e --parallel
ctest --test-dir build/update-checker-notification-e2e --output-on-failure
python3 tools/kdockw-update-checker-manual-test.py --reset-state
```

The reset option removes only this test's own config and action log. Exit the
candidate with Ctrl+C in the launching terminal. The next run without
`--reset-state` preserves the diagnostic deduplication history.

For a reproducible schedule without waiting three hours, the diagnostic build
and the unit tests use the loopback Releases API and controlled timestamps. The
`update-checker-review` profile runs a 60-second interval and 15-second retry;
those environment values are compiled into diagnostic builds only, require the
loopback mock as well, and are logged by the checker. Production builds ignore
them and always use three hours and 15 minutes. No hidden short-interval
production setting exists.


## Public beta release tooling

Update checking supports prerelease tags, but the existing release automation
still accepts only stable `vX.Y.Z` tags and creates releases without the GitHub
`prerelease` flag. Before publishing `v0.8.0-beta.1`, the release tooling must
add:

- prerelease tag parsing and asset/source-version mapping;
- Debian `0.8.0~beta.1` and RPM `Version: 0.8.0` / `Release: 0.1.beta.1`
  package versions;
- `prerelease=true` on publication while keeping the latest stable release
  marked Latest.

This document records the required changes; no beta tag or release was created.
