# Downloads Stack: verified KDE and Qt APIs

Verified against the installed headers on 2026-11-26 (KF6 KIO 6.24,
Qt 6.10.2) before implementation.

## XDG download location

Use `QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)`.
It follows the XDG user-directories configuration and must not be replaced by
a hard-coded `~/Downloads` or localized directory name. If the result is
empty, present an unavailable state rather than guessing a path.

A diagnostic-only absolute override
(`KDOCKW_DIAGNOSTIC_DOWNLOADS_DIR`) is compiled into candidate builds so the
owner's real files are not used for automated Fan/Grid/Curved review.
Production builds ignore it.

## Directory observation

`QFileSystemWatcher` watches the download directory. When it is missing, the
watcher is moved to its parent so creation is noticed without polling.
Directory and file notifications are coalesced through a 250 ms single-shot
timer. A low-frequency fallback timer exists only when the platform cannot
watch the path or while the directory is missing; the normal path is
event-driven.

A scan is split into batches with a small time budget and a bounded item
limit (800 visible items, 20,000 inspected entries). Hidden non-temporary
files are not shown. Temporary browser files are retained only as activity
signals.

## Opening and revealing files

- `KIO::OpenUrlJob` opens the selected file or folder with the default
  application. `setRunExecutables(false)` and
  `setShowOpenOrExecuteDialog(false)` are set explicitly so downloading an
  executable never runs it implicitly. No `Exec` line or shell string is
  parsed.
- `KIO::highlightInFileManager({url})` (convenience function returning
  `KIO::OpenFileManagerWindowJob`) reveals a file in the user's file manager
  through `org.freedesktop.FileManager1`, with a default-file-manager fallback.
- Opening the Downloads directory itself uses `KIO::OpenUrlJob` with
  `inode/directory`.

## Thumbnails

`KIO::PreviewJob` is created through `KIO::filePreview(items, size)`. The
constructor schedules its own `startPreview()` on the next event-loop turn, so
the caller must not call `start()` again. Connect to
`gotPreview(const KFileItem &, const QPixmap &)` and `failed(const KFileItem &)`.
The job applies the user's `[PreviewSettings] Plugins` configuration and
scales/caches the result.

KDockW exposes previews through a per-engine
`QQuickAsyncImageProvider` named `downloadsthumb`. Requests are queued with at
most three active `PreviewJob`s. Completed images are kept in a bounded
32 MiB in-memory cache; KIO also uses its normal on-disk thumbnail cache.

## Themed folder icons

`KIO::iconNameForUrl(const QUrl &)` (KIOCore `kio/global.h`) returns the
icon name configured for a directory URL, so a Downloads subfolder uses the
active icon theme instead of a fixed `folder` string. The model falls back to
`inode-directory` when the returned name is empty; the UI falls back to
`folder` when the icon cannot be loaded. Folder and Custom icons are rendered
through KDockW's existing `image://icon/` provider, which keeps theme changes,
cache invalidation, and high-DPI source sizes consistent with other dock
icons.

## Unity LauncherEntry

The existing `LauncherEntryTracker` listens to
`com.canonical.Unity.LauncherEntry.Update` signals on the session bus and
stores `appId`, progress, visibility, count and urgency. The Downloads Stack
reads the aggregate `visibleProgressEntries()` list through the
`DownloadProgressSource` interface.

Unity LauncherEntry does **not** identify a file, destination, or operation.
Therefore a percentage is accepted only when all of the following hold:

1. a temporary download marker is present in the Downloads directory;
2. exactly one known browser application publishes visible progress;
3. the Downloads Stack progress display is enabled.

The UI labels the result as aggregate browser progress, not as progress for a
specific file. Discover updates, Dolphin copies, and other application
progress are excluded. Multiple browsers make the percentage indeterminate.
`libunity` remains an optional runtime aid for the browser; KDockW does not
link to it.

## JobViewServer research

The session bus exposes `org.kde.JobViewServer.requestView` and
`org.kde.JobViewV2` (`setPercent`, `setInfoMessage`, `setDestUrl`, …). A
JobView has an application name, description, destination URL, and optional
percentage, but no operation class that proves an internet download rather
than an arbitrary copy. Browsers are not required to create KIO JobViews.
Using this source would therefore either miss real downloads or mislabel
Dolphin copies as Downloads progress, so it is not used for the Downloads
Stack percentage in v0.8.0. It remains a possible future source for a
separate, explicitly scoped file-operation indicator.

## Temporary-file conventions

The model recognises common incomplete-download suffixes:
`.crdownload`, `.part`, `.partial`, `.download`, `.opdownload`, `.aria2`,
and `.!ut`. These markers only prove activity. A completion is reported when
a previously observed marker disappears and the matching final file exists
and changed, unless that final name was already announced. A missing marker
without a changed final file is treated as a cancellation/failure.
