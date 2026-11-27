# Downloads Stack

## Scope

The Downloads Stack is a built-in KDockW widget for the XDG Downloads
directory. It is not a Folder Stack pinned to a known path: its content,
sorting, progress state, completion feedback, Fan/Grid/Curved presentation,
and settings lifecycle are owned by a dedicated model and popup.

The widget never deletes, moves, or changes files in the download directory.

## Components

- `DownloadsStackModel` (`src/models/downloadsstackmodel.h`) resolves
  `QStandardPaths::DownloadLocation`, watches the directory, scans it in
  event-loop batches, owns sorting and completion detection, and exposes
  open/reveal actions through KIO.
- `DownloadsThumbnailProvider` is a per-`DockView` asynchronous image
  provider (`image://downloadsthumb/…`) backed by `KIO::PreviewJob`. It limits
  active jobs to three and keeps a 32 MiB in-memory cache.
- `DownloadsStackPopup` is one shared popup owned by `main.qml`. Fan, Grid,
  and Curved are presentations of the same model, so opening the widget from
  the Overflow Stack cannot create a second watcher or progress source.
- `DownloadsStackItem` is the dock icon. Folder style uses the active theme's
  `folder-download` icon. Custom style uses a selected theme icon or a local
  image and falls back to the theme folder icon. Stack style layers up to three
  real thumbnails or MIME icons with the newest item in front. An empty stack
  falls back to the folder icon.
- `DownloadsStackLayout.js` contains the screen-bounded Fan arc, Grid, and
  Curved-column placement math. It is pure JavaScript and is covered without a
  compositor.

## Persistence

The entry is a normal `builtInWidget` descriptor with
`widgetKind=downloadsStack`, stable `widget:downloads-stack:<uuid>` ID, and a
start/center/end slot. It follows the existing add/remove/reorder/visibility
lifecycle and the existing `DockEntries` JSON save path. One descriptor is
seeded once on the first run of a configuration; the
`DownloadsStackWidgetConfigured` marker prevents re-adding it after the user
removes it.

Widget preferences are stored in the existing KConfig file under
`[DownloadsStack]`:

| Key | Meaning |
| --- | --- |
| `DownloadsStackMode` | 0 Automatic, 1 Fan, 2 Grid, 3 Curved |
| `DownloadsStackIconStyle` | 0 Folder, 1 Stack, 2 Custom |
| `DownloadsStackCurvedStyle` | 0 Cards, 1 Classic |
| `DownloadsStackCurvedDirection` | 0 Automatic, 1 Left, 2 Straight, 3 Right |
| `DownloadsStackCustomIconName` | Theme icon name for Custom style |
| `DownloadsStackCustomIconPath` | Local image URL for Custom style |
| `DownloadsStackSortMode` | 0 added, 1 name, 2 modified, 3 type |
| `DownloadsStackShowProgress` | Show the progress ring, percentage badge, and popup progress |
| `DownloadsStackCompletionAnimation` | Bounce after a reliable completion |

Automatic uses Fan only for a small item count when the whole arc fits on
screen without overlap; otherwise it uses Grid. Explicit Fan still reduces
the visible count when the screen is tight, and falls back to Grid only when
no readable Fan can be placed. Curved is explicit: it arranges a column of
file rows next to the dock, limits itself to the available screen space, and
offers the remaining items through its final “more items” row.

## Curved column

Curved is one layout engine with two visual styles. It is not a separate copy
of the popup:

- **Cards** keeps the accepted card design: a 224×52 rounded card with a
  36 px thumbnail/MIME icon and the file name inside it.
- **Classic** is close to the macOS Downloads Stack: a large standalone icon
  (1.45× the dock icon, clamped to 44–64 px), real thumbnails cropped to a
  square, and a compact name pill whose width follows the measured text
  width. The pill is capped at 240 px and elides long names; the full name is
  available as a tooltip. Classic rows receive a small rotation (up to 3°)
  along the curve.

The column is vertical on every dock edge. Row 0 is nearest the dock icon:
newest first for the default Added sort, then older items, with the final
“more items” row at the far end. It opens upward for a bottom dock, downward
for a top dock, and up or down for a side dock depending on the larger free
space. For side docks the column sits beside the dock, with the icon column
next to the dock and the labels extending into the free area.

Direction is a monotonic offset from the anchor row:

```
offset(i) = sign * curve * (i / (rows - 1))^1.35
```

`Left` and `Right` choose the sign; `Straight` uses zero. Automatic chooses
the side with more room for the base row and labels. The saved direction is
never rewritten; when space is tight the effective curve is reduced, or the
visible row count is reduced, rather than changing the user's setting. The
layout never uses the old symmetric sine bulge that returned the last row to
the starting coordinate.

The layout computes each row's width from the actual label measurement, so
Classic rows have different widths. It includes the widest row plus a margin
in the popup window, clamps the window to the screen, and returns per-row
rotation. Hit testing follows the rotated QML item, so hover, opening,
context menus, and drag-out match the visible position. Both styles share the
same model, open/context/drag actions, and sequential reveal from the dock
anchor.

## Directory model

- The path is never hard-coded. An empty `QStandardPaths` result is presented
  as unavailable.
- The directory is watched with `QFileSystemWatcher`; a missing directory is
  detected through its parent. Notifications are debounced for 250 ms. A
  low-frequency fallback runs only when the watch cannot be installed or the
  directory is missing.
- Scanning is split into small time-budgeted batches. At most 800 stable
  items are exposed, with at most 20,000 entries inspected per pass, so a
  pathological directory cannot stall the dock. `truncated` tells the UI to
  send users to the file manager for the rest.
- Hidden non-temporary files are ignored. Recognized partial-download forms
  (`.crdownload`, `.part`, `.partial`, `.download`, `.opdownload`, `.aria2`,
  `.!ut`, Chromium's opaque `.~`) only contribute activity state and
  completion matching; they are never shown as completed files. Chromium and
  Yandex also use hidden names such as
  `.ru.yandex.desktop.browser.iVfz0z`; those are treated as active only while
  their modification time is recent, so an interrupted file from months ago
  cannot leave the progress ring active forever.
- Sorting is stable. The default is newest first. A file that appears while
  the model is running is marked with the observation time (or its
  trustworthy filesystem creation time); existing files without a reliable
  creation time fall back to modification time and are marked
  `addedTimeReliable=false`, so the UI never claims that modification time is
  the download date. Name sorting compares digit runs numerically even in the
  C locale.

## Completion detection

Completion is emitted only when a previously observed temporary file
disappears and the matching final file exists and changed. If the final file
already existed unchanged, the temporary file is treated as a cancelled or
failed attempt over an existing file. A temporary file that disappears
without a final file is a cancellation. Announced final names are deduplicated
and cleared when the file disappears again. The initial scan never emits a
completion, so starting KDockW does not animate existing files.

Opaque browser temporaries (Yandex's hidden name and Chromium's `.~`) do not
encode the final filename. When one disappears and a newly appeared stable
file is present in the same scan, that new file is treated as the completed
download. A disappearance without a new file remains a cancellation. An
overwrite of an existing final file is not claimed as a completion because
the opaque name cannot prove which file was replaced.

## Progress

The icon shows a ring around the file or folder artwork while a temporary
download exists, with a compact percentage badge when the value is known and
an animated arc when it is not. The Fan and Grid headers report the same
state. A percentage is accepted only when exactly one known browser publishes
visible Unity LauncherEntry progress while a temporary download marker exists.
It is labelled as aggregate browser progress, never as the progress of one
file. Discover updates, Dolphin copies, and other application progress are
excluded. Multiple active browsers make the state indeterminate.

The temporary-file requirement was the cause of the reported Yandex Browser
gap. Yandex writes `.ru.yandex.desktop.browser.<id>` in the Downloads
directory and renames it on completion; that name has no recognized suffix,
so the model previously treated it as a stable hidden file and never queried
the tracker. Recognizing the hidden form (and Chromium's `.~`) restores the
existing tracker data flow without a second D-Bus tracker. The real signal
uses `application://yandex-browser.desktop`, a `double` progress fraction in
the range 0–1 and a separate `progress-visible` boolean.

`org.kde.JobViewServer` was reviewed as an alternative. It exposes a
percentage and a destination URL, but no operation class that distinguishes an
internet download from an arbitrary file operation, and browsers are not
required to create KIO JobViews. It is therefore not used for the Downloads
percentage. See `docs/kde/downloads-stack.md`.

## Interaction and integration

- The dock icon participates in the existing pinned entry order, adaptive
  sizing, magnification, hit testing, auto-hide/dodge, and Overflow Stack. A
  hidden widget opens the same shared popup anchored to the overflow stack.
- Grid support scrolling, two-line elided filenames, full-name tooltips,
  keyboard navigation, hover selection, context menus, opening files,
  revealing them in the file manager, and dragging files out with
  `text/uri-list`.
- Fan supports a staggered curved reveal, screen-bounded arcs on all four
  dock edges, two-line name pills, a “more items” card that switches to Grid,
  and the same open/context/drag actions.
- Curved uses one column of rows with a monotonic bend. Cards keeps the
  compact card; Classic uses a large icon and a variable-width name pill. The
  newest row is nearest the dock, the “more items” row is at the far end, and
  the reveal runs from the dock outward. Both styles share the screen-bounded
  layout, hit testing, open/context/drag actions, and the Grid switch.
- Opening uses `KIO::OpenUrlJob` with executable launching disabled.
  Revealing uses `KIO::highlightInFileManager`. No downloaded executable is
  run automatically and no shell interpolation is used.
- The popup state is shared with the overflow route and restores dock hover
  state on close, matching the existing Folder Stack/Wayland popup behavior.

## Known limits

- A percentage can only describe aggregate browser activity; Unity
  LauncherEntry does not identify a file or a download destination.
- Only browsers that publish the Unity API can provide percentages. The
  optional `libunity` runtime package is a browser-side prerequisite; KDockW
  does not link to it or claim support for every Chromium browser.
- Fan intentionally shows fewer items than a large directory; the remaining
  files are available through the “more items” Grid switch or the file
  manager.
- Curved is a quick-access view: it shows at most nine rows and sends any
  remaining files to the scrollable Grid through its final row.
- Classic caps the name pill at 240 px and elides longer names; the tooltip
  still exposes the full name. Very wide screens do not make the pill wider
  than that cap.
- Opaque temporary names can prove activity but not which existing final file
  was overwritten; that overwrite case does not trigger a completion bounce.
- Hidden temporary activity older than one hour is ignored so interrupted
  downloads do not leave the ring active.
- Nested folders are browsed inside the shared Grid with a back button, using
  the existing `FolderStackModel`; the header button opens the current folder
  in the user's file manager. The dock icon always represents the XDG
  Downloads directory, not the nested folder.
