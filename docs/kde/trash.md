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
- For `Trash` the job records the move in KDockW's in-process
  `KIO::FileUndoManager`. This records the operation for code in the same
  process; it does **not** publish a cross-process undo command that Dolphin's
  Ctrl+Z can execute. Use the Trash folder to restore items moved from the
  dock. Cross-process Undo is not claimed as supported.
- `trash:/` URLs cannot be trashed again; the widget filters them out.
- The widget accepts only absolute local `file:` paths. It normalizes
  `file://localhost/...` to `file:///...` before decoding the path, and rejects
  remote-host `file:` URLs, relative `file:` URLs, remote or virtual URLs,
  missing paths (except broken symlinks), installed `.desktop` entries under
  `QStandardPaths::ApplicationsLocation`, and paths inside the home Trash
  directory. A multi-file drop is all-or-nothing.
  See [drag-and-drop.md](drag-and-drop.md#trash-drop-contract-v080).

## Error reporting

`KIO::DeleteOrTrashJob` creates a plain `KJobUiDelegate` when none is supplied;
in KCoreAddons 6.24 its `showErrorMessage()` only logs the error. The widget
therefore connects the job's `result` signal and shows the standard KDE
`KMessageBox` for a real failure (not for `ERR_USER_CANCELED` or
`KilledJobError`). The job is removed from the active-operation bookkeeping and
the state is refreshed before the message is queued, so a queued invocation or a
nested event loop cannot leave a finished job blocking the next operation. The
message is presented outside the `KJob::result` stack. The KIO confirmation,
`DefaultConfirmation` policy and in-process Undo record remain in
`DeleteOrTrashJob`.

Translated errors pass `%1` arguments directly to `i18n("... %1", value)`.
Using `.arg()` after `i18n()` leaves KI18n without an argument and appends the
technical `I18N_ARGUMENT_MISSING` marker. Move, rollback and delete failures all
use the direct-argument form, covered by RU and EN regression tests.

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


## Diagnostic backend

The diagnostic launcher selects a separate backend with
`KDOCKW_DIAGNOSTIC_TRASH=1`, an absolute
`KDOCKW_DIAGNOSTIC_TRASH_FIXTURE_ROOT` and an absolute
`KDOCKW_DIAGNOSTIC_TRASH_STORE`. Production builds ignore these variables.
Diagnostic builds never fall back to the production backend: if either path is
missing, relative, a symlink, outside the allowed diagnostic location, or
overlaps the home Trash/config/data/cache location, the backend is unavailable
and move/empty/open requests fail with a diagnostic error.

The diagnostic backend:

- moves only entries whose canonical parent is inside the fixture root;
- never follows a symlink target; a symlink is moved or deleted as the link
  object itself;
- rejects `..`, relative paths, remote-host `file:` URLs, duplicate sources and
  any source inside the diagnostic store;
- stores items under `<store>/files/`, keeps the store and fixture roots
  separate, and empties only the contents of `<store>/files/`;
- asks for confirmation with the standard KDE `KMessageBox::warningContinueCancel`
  before a diagnostic Empty Trash. Cancel leaves the store untouched; the
  production KIO `DeleteOrTrashJob` confirmation is unchanged and is not
  duplicated by the diagnostic dialog;
- opens `<store>/files/` instead of `trash:/`, so Dolphin never receives the
  real Trash URL for a diagnostic operation;
- does not read or write `trashrc`, does not call KIO trash workers, and has no
  global Empty Trash path.

`tools/kdockw-v080-trash-fixtures reset --profile trash-widget-review` creates
safe fixtures and an empty store; `status` shows both; `lock-store` /
`unlock-store` create a safe read-only failure case. The reset command refuses
to remove the diagnostic root itself. The diagnostic backend is intended for
trusted local acceptance data; a hostile same-UID writer could still race a
path between validation and a same-filesystem rename, but it cannot reach the
production Trash through this backend.
