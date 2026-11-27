# Dock Row Models

## Scope

The dock keeps three model layers between TaskManager and the QML delegates:

- `DockPresentationModel` merges pinned entries and live TaskManager rows into
  a stable, presentation-ready sequence.
- `DockVisibleRowsModel` exposes the visible prefix of that sequence plus the
  optional Overflow Stack row.
- `DockOverflowRowsModel` exposes the hidden rows for the overflow popup.

The split was added for Adaptive Dock Sizing and the Overflow Stack. It must
preserve the identity contract of the underlying presentation model.

## Visible-prefix contract

`DockVisibleRowsModel` does not own its rows. Its `data()` forwards the visible
index to the same index in `DockPresentationModel`. When a source row is
inserted or removed, every later visible row therefore changes identity even
though the proxy only needs to adjust its row count.

The proxy must notify the remaining rows with `dataChanged` after any
structural refresh. Adjusting `rowCount()` alone is insufficient: QML delegates
cache the role values previously supplied for their index, so an icon and item
type can survive a row shift. This was the cause of the stale Folder Stack icon
after unpinning a folder: the source model correctly exposed the neighboring
running application at row 0, but the delegate at row 0 kept the removed
folder's `entryType` and icon.

The current implementation emits one `dataChanged` for the whole remaining
prefix after `refreshBounds()` and after a visible-layout count change that
leaves rows in place. The notification is deliberately scoped to the visible
rows; it does not reset the model, recreate the dock, or refresh every icon.
Source data-only changes continue to forward only the roles reported by the
presentation model.

## Overflow

`DockOverflowRowsModel` rebuilds its compact row list on structural source
changes and on identity roles. Removing or moving a pinned entry can change
which rows are hidden, so a rebuild is the correct boundary there. The visible
prefix still needs the explicit notification described above.

## Adaptive sizing

`setVisibleLayout()` changes how many source rows are exposed. It does not
replace the presentation model and must not own item identity. When the
visible count shrinks, the prefix keeps the same first rows and only the tail
is removed; when a source row is removed, all remaining prefix rows must be
re-read as described above.

## Regression coverage

The C++ test `Removing a pinned folder notifies the remaining visible row
identity` fails without the `dataChanged` notification and passes with it. The
QML test `test_folderUnpinPreservesNeighborIcon` verifies that a reused dock
delegate switches from the folder menu/icon to the neighboring application's
own icon and display name.
