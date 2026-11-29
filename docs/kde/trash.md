# Trash (KIO)

Verified against the KF6 headers in `/usr/include/KF6/` (KIO 6.x) and used by
the built-in Trash widget (`src/models/trashstate.{h,cpp}`).

## Full or empty state

KIO's trash worker keeps the state in `trashrc`, a `KConfig::SimpleConfig`
file in `QStandardPaths::GenericConfigLocation`:

```ini
[Status]
Empty=true
```

The worker rewrites this file whenever the trash changes between empty and
non-empty. Dolphin reads the same key. The file does not exist until the first
item is trashed; a missing file means empty.

`KDirWatch::addFile()` on the path reports `created`, `dirty`, and `deleted`,
so the widget re-reads the key on each signal instead of listing `trash:/`.

## Moving files to the trash

```cpp
#include <KIO/DeleteOrTrashJob> // KIOWidgets
auto *job = new KIO::DeleteOrTrashJob(urls, KIO::AskUserActionInterface::Trash,
                                      KIO::AskUserActionInterface::DefaultConfirmation, parent);
job->start();
```

- `DeleteOrTrashJob` (since KF 5.100) asks for confirmation through
  `KIO::WidgetAskUserActionHandler` unless the job's UI delegate implements
  `AskUserActionInterface`. The dock is a `QApplication`, so the widget dialog
  is available.
- `DefaultConfirmation` skips the dialog when the user ticked "Do not ask
  again"; KDE's default for trashing is not to ask.
- For `Trash` the job records the move with `KIO::FileUndoManager`, so Undo
  in Dolphin restores the items.
- `trash:/` URLs cannot be trashed again; the widget filters them out.
- The widget accepts only absolute local `file:` paths. It rejects relative
  `file:` URLs, remote or virtual URLs, missing paths (except broken symlinks),
  installed `.desktop` entries under `QStandardPaths::ApplicationsLocation`, and
  paths inside the home Trash directory. A multi-file drop is all-or-nothing.
  See [drag-and-drop.md](drag-and-drop.md#trash-drop-contract-v080).

## Error reporting

`KIO::DeleteOrTrashJob` creates a plain `KJobUiDelegate` when none is supplied;
in KCoreAddons 6.24 its `showErrorMessage()` only logs the error. The widget
therefore connects the job's `result` signal and shows the standard KDE
`KMessageBox` for a real failure (not for `ERR_USER_CANCELED` or
`KilledJobError`). The KIO confirmation, `DefaultConfirmation` policy and Undo
record remain in `DeleteOrTrashJob`.

The success `Trash: emptied` notification is sent only when the job reports
`KJob::NoError` and the refreshed `trashrc` state is actually empty. An error
or cancellation never produces a success notification. The job remains
asynchronous; no operation waits synchronously for KIO.

## Concurrent operations

KIO's trash protocol permits two worker instances (`maxInstances: 2`), and its
trash implementation has no global move/empty lock. The widget tracks active
move jobs and refuses to start Empty Trash while any move is still running;
a move request is likewise refused while an empty job is active. A transient
standard KDE information dialog explains the wait. Independent move jobs are not
serialized with each other.

## Emptying the trash

```cpp
auto *job = new KIO::DeleteOrTrashJob({}, KIO::AskUserActionInterface::EmptyTrash,
                                      KIO::AskUserActionInterface::DefaultConfirmation, parent);
job->start();
```

The URL list is ignored for `EmptyTrash`. On success the widget sends
Plasma's standard `Trash: emptied` event (`plasma_workspace.notifyrc`) with
`KNotification::DefaultEvent`, as Dolphin does, which plays the system sound.
Success is not sent when the operation was cancelled, failed, or the refreshed
trash state is still non-empty.

## Opening the trash

`KIO::OpenUrlJob(QUrl("trash:/"))` with
`KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, nullptr)`
opens the trash in the default file manager and reports errors itself.

## Icons

`user-trash` and `user-trash-full` are freedesktop icon names provided by
Breeze and other KDE themes.
