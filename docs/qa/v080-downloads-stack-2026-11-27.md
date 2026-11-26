# v0.8.0 Downloads Stack — verification — 2026-11-27

Status: **review**. Owner visual and functional acceptance is pending; this task
is not `done`. No push, merge, tag, or release was performed.

## Scope

The Downloads Stack is a built-in KDockW widget for the XDG Downloads
directory. It implements:

- Folder and thumbnail-Stack icon appearances.
- Automatic, Fan, and Grid popup modes, with the mode and appearance saved in
  the existing widget configuration.
- Added/name/modified/type sorting with a documented creation-time fallback.
- Full-name tooltips, two-line grid labels, scrolling, keyboard navigation,
  context menus, opening files, reveal-in-file-manager, and file drag-out.
- In-popup navigation into nested folders through the existing
  `FolderStackModel`, with a back button and an “open this folder” action.
- Screen-bounded Fan geometry on all four dock edges and Grid geometry clamped
  to the assigned screen.
- A vertical indeterminate or reported progress indicator and a one-shot
  completion bounce.
- One shared popup instance so the widget remains usable from Overflow Stack.

Architecture and API notes:

- [`docs/architecture/downloads-stack.md`](../architecture/downloads-stack.md)
- [`docs/kde/downloads-stack.md`](../kde/downloads-stack.md)

## Progress behavior and limits

| Source | Used | Scope |
| --- | --- | --- |
| Temporary browser files (`.crdownload`, `.part`, `.partial`, `.download`, `.opdownload`, `.aria2`, `.!ut`) | Activity signal only | Shows an indeterminate indicator; never a percentage |
| Unity LauncherEntry `progress` from a known browser | Yes, while a temporary marker exists | Aggregate browser download activity; labelled with the browser name |
| Unity LauncherEntry from Discover, Dolphin, or another app | No | Not a browser download |
| KIO JobViewServer | No | Reviewed; exposes percent/destination but no operation class that distinguishes a browser download from an arbitrary copy |
| File size or browser history | No | Never used to synthesize a percentage |

Multiple browsers with visible progress make the result indeterminate. A
percentage is never assigned to a specific file. `libunity` remains an
optional browser-side runtime package; KDockW does not link to it.

Completion is emitted only when a previously observed temporary file
disappears and the matching final file exists and changed. A missing marker
with no final file is a cancellation; an unchanged pre-existing final file is
also not treated as success. Announced names are deduplicated, the initial scan
never animates, and a placeholder final file (Firefox-style) is accepted when
it changes.

## Settings

Stored in `kdockwrc` under `[DownloadsStack]`:

- `DownloadsStackMode` — Automatic / Fan / Grid.
- `DownloadsStackIconStyle` — Folder / Stack.
- `DownloadsStackSortMode` — Added / Name / Modified / Type.
- `DownloadsStackShowProgress` — show/hide the vertical progress indicator.
- `DownloadsStackCompletionAnimation` — enable/disable the completion bounce.
- `DownloadsStackWidgetConfigured` — one-time seed marker, equivalent to the
  existing Media Player marker.

The Settings → Downloads Stack page is localized in English and Russian.
All new user-visible strings added by this task have Russian translations in
`src/po/ru/kdockw.po`; `msgfmt --check` passes.

## Automated tests

### Production Release

- Build: `build/v080-production-release`, Release, `KDOCKW_DIAGNOSTIC_BUILD=OFF`.
- Full CTest: **271/271 passed** on 2026-11-27.
- New targeted tests:
  - `[downloads-stack]` 7 cases: listing/empty/live changes, sorting,
    completion/cancellation/dedup, progress filtering, missing/recreated
    directory.
  - `Downloads Stack widget is a unique persisted entry and remains
    magnifiable`.
  - `Downloads Stack settings use the existing widget configuration`.
  - `qml_tst_downloads_stack`: Fan/Grid/Automatic selection, four-edge fan and
    grid geometry, visible-count capping, icon styles, completion animation
    trigger, folder navigation.
  - `qml_tst_downloads_stack_dock`: real `main.qml` delegate, shared popup,
    Fan/Grid switch, and activation routing.
  - `Every settings page loads without QML warnings` (now 14 pages) and
    `Changing any single setting persists it across a restart`.

### Diagnostic Release

- Build: `build/v080-diagnostic-release`, Release, `KDOCKW_DIAGNOSTIC_BUILD=ON`.
- Full CTest: **275/275 passed** on 2026-11-27 after the final source edits.
- Diagnostic-only downloads directory override:
  `KDOCKW_DIAGNOSTIC_DOWNLOADS_DIR` (ignored by production builds). It is
  consumed and cached before child processes are launched.

### Not run

- Distro E2E is not required for this development candidate; it remains a
  release gate.
- Multi-monitor hot-plug, fractional scaling, manual owner acceptance, and a
  real Yandex Browser download are manual checks below.

## Diagnostic candidate

- Implementation commit: `9d6ef5b` (`feat(dock): add Downloads Stack widget`).
- Stage: `build/v080-diagnostic-release/stage/bin/kdockw`.
- Version: `0.8.0-dev`.
- GNU Build ID: `72738f433dff17383afd92082ce3bce594048764`.
- The launcher verified source/stage Build ID equality and the staged Russian
  catalog against the current build before starting the candidate.
- Profile: `downloads-stack-review`.
- Settings: Fan mode, Stack icon style, newest-first sorting, progress and
  completion animation enabled; the widget is placed in the start slot.
- Screenshot fixture: `/tmp/opencode/downloads-stack-demo` (created only for
  automated visual review; the owner's real Downloads directory was not
  modified).
- The fixture contains images, PDF, OGG, ZIP, SVG, text files, a nested folder,
  an active `.part` marker, and a generated completion file.
- A synthetic Unity LauncherEntry signal from a short-lived private bus name
  was used to verify the aggregate 42% / 37% header and icon state. This is an
  API-path check, not a claim that every browser reports correctly. Real
  Yandex Browser verification remains an owner step.

The candidate is currently running against the real XDG Downloads directory
with the review profile for owner acceptance. To repeat the visual fixture
review, relaunch it against the temporary directory:

```bash
tools/kdockw-v080-dev-stop-and-restore
systemctl --user stop 'app-com.thicking.kdockw@*.service'
tools/kdockw-v080-dev-start --profile downloads-stack-review \
  --downloads-dir /tmp/opencode/downloads-stack-demo
```

Relaunch the same profile against the real XDG Downloads directory for owner
acceptance:

```bash
tools/kdockw-v080-dev-stop-and-restore
systemctl --user stop 'app-com.thicking.kdockw@*.service'
tools/kdockw-v080-dev-start --profile downloads-stack-review
```

Restore installed stable v0.7.2:

```bash
tools/kdockw-v080-dev-stop-and-restore
```

The launcher refuses to run if stable is still active, if another KDockW
process is active, or if the staged ELF Build ID and Russian catalog checks
fail.

### Screenshots

Real candidate screenshots were captured in the isolated Plasma/Wayland
session. They are kept outside the public repository because the desktop
background contains the owner's windows. Copies and embeds are in the Obsidian
task card and `Projects/KDockW/attachments/` in the owner's vault:

- `v080-downloads-fan-2026-11-27.png` — Fan, screen-bounded subset plus the
  “more items” card.
- `v080-downloads-grid-progress-2026-11-27.png` — Grid with live thumbnails,
  scrolling, and the synthetic 37% aggregate browser state.
- `v080-downloads-folder-navigation-2026-11-27.png` — nested folder view with
  the back button and “Папка пуста”.
- `v080-downloads-completion-2026-11-27.png` — completion update; the generated
  completion file appears first and the log records
  `Detected completed download`.
- A left-edge corner Fan was also inspected live; its arc shifted into the
  available quadrant and stayed on screen.

## Manual acceptance checklist

- [ ] Add, remove, reorder, hide, and restore the widget from Manage Dock
      Widgets; verify the one-time seed does not return after removal.
- [ ] Verify Folder and Stack appearances at rest, on hover, and during Classic
      and Spring magnification.
- [ ] Verify Automatic/Fan/Grid on all four edges, on a clean desktop and over
      windows; confirm the popup never leaves the screen.
- [ ] Verify Fan with 1, 5, 10, and many files: names, hover, “more items” to
      Grid, tooltips, keyboard, and scrolling.
- [ ] Open files, enter folders, go back, open the current folder in Dolphin,
      use item and widget context menus, copy a path, and drag a file out.
- [ ] Start a real Yandex Browser download; verify indeterminate state before
      aggregate progress arrives, then percentage and source label; confirm
      completion updates the stack and bounces once.
- [ ] Cancel a browser download over an existing file and confirm no completion
      bounce or false success.
- [ ] Confirm Discover updates and Dolphin copies do not appear as Downloads
      progress.
- [ ] Move the widget into Overflow Stack and confirm the popup remains usable.
- [ ] Verify missing Downloads directory, recreation, and refresh behavior.
- [ ] Verify Russian and English strings in the popup and Settings.
- [ ] Restore stable v0.7.2 and confirm `/usr/bin/kdockw` was not modified.

## Remaining risks

- Fan is intentionally bounded; with a large directory it shows a subset and
  delegates the rest to Grid/file manager.
- The aggregate percentage is only as trustworthy as the browser's Unity
  signal; a browser that reports unrelated progress while a temporary file
  exists can still produce a generic aggregate label. KDockW cannot identify
  the file or destination from that API.
- Nested folder browsing uses the existing Folder Stack model and therefore
  uses its KIO behavior; the root icon continues to represent Downloads.
- The final candidate Build ID and exact test counts are recorded after the
  final rebuild below.
