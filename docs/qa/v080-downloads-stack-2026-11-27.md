# v0.8.0 Downloads Stack — verification — 2026-11-27

Status: **done**. The owner accepted the final Downloads Stack implementation and the label-position setting on 2026-11-28. No push, merge, tag, or release was performed.

## Third review round — Classic Curved and real Yandex progress

The owner's follow-up identified two remaining problems: Curved was still a
uniform row of cards rather than the macOS-style stack, and a real Yandex
Browser download did not show progress in the Downloads Stack even though the
browser's own dock icon did.

### Real progress root cause

The tracker, revision notifications, filtering and QML bindings were already
correct. The missing link was the activity gate in `DownloadsStackModel`:
Yandex writes its in-progress file as a hidden name such as
`.ru.yandex.desktop.browser.iVfz0z` in the Downloads directory and renames it
to the final name at completion. That name has no `.crdownload`/`.part`
suffix, so it was treated as an unrelated stable hidden file. The model kept
`activeDownload=false`, never queried `visibleProgressEntries()`, and never
showed the otherwise working tracker value. A second Chromium form,
`Не подтверждено <id>.~` (the localized “Unconfirmed” name), was also
unrecognized.

The fix:

- Recognizes hidden `.<known-browser-base>.<six alphanumeric characters>`
  names and the `.~` opaque form as activity.
- Ignores hidden/opaque activity older than one hour, so an interrupted file
  from May cannot leave the ring active forever. The owner's Downloads
  directory contains such an old `.ru.yandex.desktop.browser.KBZUqU` file.
- Treats a newly appeared stable file in the same scan as the completion when
  an opaque temporary disappears. A disappearance without a new file remains
  a cancellation.
- Accepts both `yandex-browser.desktop` and the dotted
  `ru.yandex.desktop.browser.desktop` identity.

### Real evidence

Using the normal, already-running Yandex Browser and a local HTTP download:

- D-Bus sender `:1.1492`, path
  `/com/canonical/unity/launcherentry/2204912499`, interface
  `com.canonical.Unity.LauncherEntry`, member `Update`.
- Desktop URI `application://yandex-browser.desktop`.
- `progress` was a `double` fraction updated every ~500 ms; a captured value
  was `0.59375`, and the Downloads badge showed `59%`.
- A later run showed `72%` on the final diagnostic build while
  `.ru.yandex.desktop.browser.ShxvJE` was being written.
- The final file `kdockw-real-test.zip` was detected and logged as
  `Detected completed download QList("kdockw-real-test.zip")`.
- Removing the active test temporary cleared the ring, while the stale
  `.ru.yandex.desktop.browser.KBZUqU` remained filtered.

This is a real browser download, not a synthetic Unity signal. The controlled
synthetic path remains in the earlier round as an additional API check.

### Curved appearances and direction

Curved now has two shared-style appearances:

- **Cards** preserves the accepted 224×52 rounded card.
- **Classic** shows a large standalone icon (52 px at the default dock size,
  clamped 44–64 px), a square thumbnail or theme icon, and a compact
  variable-width name pill measured from the text. Long names elide at 240 px
  and remain available in the tooltip. That round used a small per-row rotation; the fourth round below replaces it with the radial model.

The shared layout places the newest row nearest the dock icon and the “more
items” row at the far end. The bend is monotonic from the anchor, not a
symmetric bulge. Direction is Automatic/Left/Straight/Right; the saved value
is never changed by a temporary lack of space, and the effective curve or the
visible row count is reduced instead. Side docks keep a vertical column next
to the dock, with icons toward the dock and labels into the free area.

The real-progress screenshot is
`v080-downloads-real-progress-2026-11-27.png`; the classic/cards captures are
listed below. Owner visual acceptance is still pending.

## Fourth review round — radial geometry and sharp rotated labels

The owner accepted the real Yandex Browser download progress, its hidden
temporary-file handling, the progress ring and the percentage badge. Those
parts are frozen; this round changes only Curved geometry and label
rendering.

The previous offset-column Curved implementation was rejected visually: it
still read as a list with horizontal shifts, and its per-row rotation was
derived from the **variable-width row origin**. That made labels tilt in
inconsistent directions, including in Straight, where the unit origin still
moved with the label width. The new model removes that class of error.

### Radial model

Complete icon+label entries are placed on one circular arc. For an upward
stack:

```
thetaMaxDeg = 24
thetaMax    = thetaMaxDeg * PI / 180
step        = entry height + gap
radius      = step * (rows - 1) / thetaMax
theta_i     = i * thetaMax / (rows - 1)
x_i         = x0 + direction * radius * (1 - cos(theta_i))
y_i         = y0 - directionY * radius * sin(theta_i)
rotation_i  = direction * theta_i * 180 / PI
```

A separate direction sign mirrors Left/Right; top docks flip the vertical
direction and rotation sign. Straight is the zero-angle case: constant
cross-axis coordinate, equal longitudinal spacing, rotation exactly zero.
The virtual radius is derived from the current slot count and entry size, so
the 24° maximum angle stays visually meaningful instead of a fixed 38 px
offset. The complete rotated visual bounds (icon, label, border, margin) are
fitted to the screen; if needed the visible count is reduced or the angle is
limited. The saved direction is never rewritten.

Classic entries use an explicit pivot at the **icon center**, not the
variable-width row center. The label keeps a constant local offset from its
icon, and different name lengths cannot move the icon off the arc. Cards use
the same arc centers with a 0.45 rotation factor for readability. The QML
reveal animates the complete unit from the dock anchor to its final arc
position while its rotation grows from 0 to the final tangent angle.

### Rotated text quality

A controlled QML prototype compared the same font, weight, background and
angles 0°, 5°, 10°, 15°, 20°, 25° and 30° across QtRendering normal,
QtRendering High, QtRendering VeryHigh, CurveRendering and NativeRendering.
NativeRendering produced visibly torn, subpixel-fringed glyphs under
rotation. A `layer.enabled` variant pre-rasterized the rotated unit and
blurred it. QtRendering VeryHigh produced the cleanest consistent result;
CurveRendering was close but slightly heavier. The app's default was
verified as QtRendering (render type 0) with default quality (-1), not Native.
The production Classic and Cards labels now set locally:

```
renderType: Text.QtRendering
renderTypeQuality: Text.VeryHighRenderTypeQuality
```

No label is inside a layer, ShaderEffectSource or grabToImage; the
`MultiEffect` shadow belongs only to the icon and does not rasterize the
text. The change is local to Downloads Stack labels, not global KDockW text
rendering. The screenshots include English and Russian names. The candidate screen is
DPR 1.0; the same prototype was also rendered with `QT_SCALE_FACTOR=1.25`
and inspected at 1:1, where VeryHigh stayed crisp at 0–30°. Live fractional
scaling of the full dock remains a manual check.

## Fifth review round — selectable Classic label position

The owner accepted the radial geometry, bend amplitude, coupled icon/label
rotation, rotated-text quality and the overall Classic appearance. The only
requested follow-up is an explicit label side for Classic.

### Setting and UI

- New key `DownloadsStackLabelPosition`: `0` Automatic (default), `1` Left,
  `2` Right.
- Settings → Downloads Stack → Label position is shown only for Curved +
  Classic; Cards is unchanged because its label is part of the card.
- The bend direction and label side are independent saved values. Changing
  either one does not rewrite the other.
- Existing configurations without the key keep Automatic through the KConfig
  default.

### Geometry

- The label is mirrored locally around the icon-center pivot. Left places the
  icon at the right edge of the row; Right places it at the left edge.
- Icon centers stay on the accepted arc. Radius, angular step, the 24° limit,
  pivot identity, rotation, icon size, gaps, reveal animation and
  `Text.QtRendering`/`VeryHighRenderTypeQuality` are unchanged.
- Automatic keeps the previous side-dock and horizontal-room logic.
- An explicit side is used when the rotated visual bounds fit. If it still
  does not fit after the existing visible-count and angle adaptation, the
  popup may use the opposite side for the current display only; the saved
  value is untouched. If neither side fits, the existing Grid fallback is
  used. Vertical docks reject labels toward the dock.

### Verification

- New layout tests cover mirrored icon centers and pivots, independence from
  bend direction, unchanged Cards geometry, all four dock edges, screen
  bounds, variable label widths and vertical-dock rejection.
- New popup test covers the display-only side fallback and confirms that the
  saved position and direction remain unchanged.
- Settings test covers the default, visibility for Curved + Classic, and
  persistence; the generic autosave test now includes the new key.
- Production CTest: **274/274**.
- Diagnostic CTest: **278/278**.
- New layout tests: `test_curvedClassicLabelSideMirrorsIconCenters`,
  `test_curvedLabelSideIsIndependentOfBendDirection`,
  `test_curvedCardsIgnoreLabelSide`,
  `test_curvedExplicitLabelSidesStayOnScreen`,
  `test_curvedVerticalDockRejectsTowardDockLabels`, and the variable-width
  test now runs for both label sides.
- Popup test: `test_popupClassicLabelPositionAndFallback` verifies display-only
  fallback, unchanged saved value, pivot and all-direction independence.
- Settings/config: default Automatic, Curved+Classic visibility, persistence
  across restart, and the generic autosave test includes the new key.
- Russian translation: `msgfmt --check --check-format` passed.

### Live evidence

- `.agent-work/screenshots/downloads-stack-label/automatic.png` — Automatic labels, real XDG Downloads, red test icon.
- `.agent-work/screenshots/downloads-stack-label/left.png` — explicit Left labels.
- `.agent-work/screenshots/downloads-stack-label/right.png` — explicit Right labels.
- Popup crops: `automatic-popup.png`, `left-popup.png`, `right-popup.png`.

### Candidate

`downloads-stack-review`, real XDG Downloads, Classic, direction Right,
Automatic label position by default. Source/stage GNU Build ID:
`9fd3086bfe664ed93bf286021f826d905a523cf8`; version `0.8.0-dev`. Owner acceptance completed on 2026-11-28.

## Scope

The Downloads Stack is a built-in KDockW widget for the XDG Downloads
directory. It implements:

- Folder, thumbnail-Stack, and Custom icon appearances. Custom accepts a
  theme icon or a local image and falls back to the active theme folder icon.
- Automatic, Fan, Grid, and Curved popup modes, with the mode and appearance
  saved in the existing widget configuration.
- Added/name/modified/type sorting with a documented creation-time fallback.
- Full-name tooltips, two-line grid labels, scrolling, keyboard navigation,
  context menus, opening files, reveal-in-file-manager, and file drag-out.
- In-popup navigation into nested folders through the existing
  `FolderStackModel`, with a back button and an “open this folder” action.
- Screen-bounded Fan and Curved geometry on all four dock edges and Grid
  geometry clamped to the assigned screen.
- A visible progress ring and percentage badge on the dock icon, plus the
  matching Fan/Grid popup state and a one-shot completion bounce.
- Theme-aware folder icons from `KIO::iconNameForUrl`, with dock-size
  matching for Folder and Custom artwork.
- One shared popup instance so the widget remains usable from Overflow Stack.

Architecture and API notes:

- [`docs/architecture/downloads-stack.md`](../architecture/downloads-stack.md)
- [`docs/kde/downloads-stack.md`](../kde/downloads-stack.md)

## Progress behavior and limits

| Source | Used | Scope |
| --- | --- | --- |
| Temporary browser files (`.crdownload`, `.part`, `.partial`, `.download`, `.opdownload`, `.aria2`, `.!ut`, `.~`, and hidden `.<browser>.<6 chars>`) | Activity signal only | Animated progress ring and “…” badge; never a percentage |
| Unity LauncherEntry `progress` from a known browser | Yes, while a temporary marker exists | Filled progress ring, percentage badge, and aggregate browser label |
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
it changes. For opaque temporary names that do not contain the final filename,
a newly appeared stable file in the same scan is the completion; an overwrite
of an existing final file is not claimed.

## Settings

Stored in `kdockwrc` under `[DownloadsStack]`:

- `DownloadsStackMode` — Automatic / Fan / Grid / Curved.
- `DownloadsStackIconStyle` — Folder / Stack / Custom.
- `DownloadsStackCurvedStyle` — Cards / Classic.
- `DownloadsStackCurvedDirection` — Automatic / Left / Straight / Right.
- `DownloadsStackLabelPosition` — Automatic / Left / Right for Classic labels; independent of the bend direction.
- `DownloadsStackCustomIconName` — selected theme icon for Custom.
- `DownloadsStackCustomIconPath` — selected local image for Custom.
- `DownloadsStackSortMode` — Added / Name / Modified / Type.
- `DownloadsStackShowProgress` — show the icon progress ring, percentage badge, and the Fan/Grid popup progress.
- `DownloadsStackCompletionAnimation` — enable/disable the completion bounce.
- `DownloadsStackWidgetConfigured` — one-time seed marker, equivalent to the
  existing Media Player marker.

The Settings → Downloads Stack page is localized in English and Russian.
All new user-visible strings added by this task have Russian translations in
`src/po/ru/kdockw.po`; `msgfmt --check` passes.

## Automated tests

### Production Release

- Build: `build/v080-production-release`, Release, `KDOCKW_DIAGNOSTIC_BUILD=OFF`.
- Full CTest: **274/274 passed** on 2026-11-28 after the label-position
  changes, including the previous Classic, direction and real-progress
  coverage.
- New targeted tests:
  - `[downloads-stack]` 8 cases: listing/empty/live changes, sorting,
    completion/cancellation/dedup, progress filtering, missing/recreated
    directory, themed folder icon names, and Yandex hidden/`.~` temporary
    recognition with its completion.
  - `Downloads Stack widget is a unique persisted entry and remains
    magnifiable`.
  - `Downloads Stack settings use the existing widget configuration`,
    including Curved mode and both Custom icon fields.
  - `qml_tst_downloads_stack`: Fan/Grid/Curved/Automatic selection, four-edge
    Fan/Grid/Curved geometry, Classic variable widths and rotation,
    Automatic/Left/Straight/Right monotonic geometry, anchor order, visible
    capping, icon styles, Custom icon sources, ring/badge text, completion
    trigger, folder navigation.
  - `qml_tst_downloads_stack_dock`: real `main.qml` delegate, shared popup,
    Fan/Grid/Curved switch, Classic/Cards and direction routing, activation.
  - `qml_tst_downloads_stack_settings`: four modes, three icon styles,
    Cards/Classic, four directions, Automatic/Left/Right label position,
    Custom theme/image/reset controls.
  - `qml_tst_downloads_stack` label-position cases: mirrored centers/pivots,
    direction independence, unchanged Cards geometry, four-edge bounds,
    vertical-dock rejection, display-only fallback, and both label widths.
  - `Downloads Stack settings use the existing widget configuration`: default
    Automatic and persistence of Left/Right across restart.
  - `Changing any single setting persists it across a restart` includes
    `DownloadsStackLabelPosition`.
  - `Downloads stack recognizes Yandex hidden temporary files and their
    completion`: hidden six-character temp, dotted desktop identity,
    recognized progress, completion via the new final file, `.~`
    completion, stale-temp rejection, cancellation.
  - `Every settings page loads without QML warnings` (14 pages) and
    `Changing any single setting persists it across a restart`.

### Diagnostic Release

- Build: `build/v080-diagnostic-release`, Release, `KDOCKW_DIAGNOSTIC_BUILD=ON`.
- Full CTest: **278/278 passed** on 2026-11-28 on the label-position source
  revision. An intermediate full run exposed a missing autosave connection
  for the new key; it was fixed in `src/app/application.cpp`, and the final
  full run passed all 278. The known
  `kdockw_update_checker_launcher_tests` process-environment race also
  appeared in one intermediate Production run; the final Production run
  passed 274/274. The stage was reinstalled from the final source; the
  Downloads Stack tests passed on that stage.
- Diagnostic-only downloads directory override:
  `KDOCKW_DIAGNOSTIC_DOWNLOADS_DIR` (ignored by production builds). It is
  consumed and cached before child processes are launched.

### Not run

- Distro E2E is not required for this development candidate; it remains a
  release gate.
- Multi-monitor hot-plug, live fractional scaling of the full dock, manual
  owner acceptance, and the Settings icon-picker dialogs remain manual
  checks. A real Yandex
  Browser download was verified in the owner's normal browser profile; the
  owner still has to accept the visible result and exercise the normal
  profile checklist below.

## Diagnostic candidate

- Implementation commits: `9d6ef5b` (`feat(dock): add Downloads Stack widget`),
  `48f7ab7` (`feat(dock): complete Downloads Stack modes and icons`),
  `facb003` (`feat(dock): add classic Downloads Stack and fix browser
  progress`), `1d6ab48` (`feat(dock): draw Downloads Stack on a radial arc`),
  `8d1a2c9` (`fix(dock): sharpen rotated Downloads Stack labels`), and
  `853dccb` (`feat(dock): add Downloads Stack label position`).
- Stage: `build/v080-diagnostic-release/stage/bin/kdockw`.
- Version: `0.8.0-dev`.
- GNU Build ID: `9fd3086bfe664ed93bf286021f826d905a523cf8`.
- The launcher verified source/stage Build ID equality and the staged Russian
  catalog against the current build before starting the candidate.
- Profile: `downloads-stack-review`.
- Settings: Curved mode, Classic style, Right direction, Automatic label
  position, newest-first sorting, progress and completion animation enabled. The visual fixture used
  a bright custom image so the widget could be located reliably in the dark
  and light screenshots; the final acceptance profile uses the saved
  `folder-download` theme icon. The label-position screenshots used the bright
  `folder-red` theme icon only to make the widget easy to locate.
- Screenshot fixture: `$PWD/.agent-work/fixtures/downloads-stack/demo` (created only for
  automated visual review; the owner's real Downloads directory was not
  modified except for removable test downloads). It contains images, a PDF
  icon, text files, a ZIP, SVG, a folder, short and long English/Russian
  names, and enough items for the “more items” row.
- A real Yandex Browser download used the normal browser profile and the real
  XDG Downloads directory. The ring showed `59%` while D-Bus progress was
  `0.59375`, later `72%` on the final build; completion logged
  `kdockw-real-test.zip`. The test files and active temporary were removed
  afterwards. The owner's stale hidden temp from May remained and was
  correctly ignored.

The candidate is currently running against the real XDG Downloads directory
with the review profile for owner acceptance. To repeat the visual fixture
review, relaunch it against the persistent fixture directory:

```bash
tools/kdockw-v080-dev-stop-and-restore
systemctl --user stop 'app-com.thicking.kdockw@*.service'
tools/kdockw-v080-dev-start --profile downloads-stack-review \
  --downloads-dir "$PWD/.agent-work/fixtures/downloads-stack/demo"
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
- `v080-downloads-curved-custom-2026-11-27.png` — Curved popup at the bottom
  edge with the custom image icon in the dock.
- `v080-downloads-curved-left-2026-11-27.png`,
  `v080-downloads-curved-right-2026-11-27.png`, and
  `v080-downloads-curved-top-2026-11-27.png` — the same curved column on the
  other three edges. The column stays vertical on side docks.
- `v080-downloads-progress-known-2026-11-27.png` — 64% progress ring and
  badge on the custom icon.
- `v080-downloads-progress-indeterminate-2026-11-27.png` — animated arc and
  “…” badge with a temporary marker and no trusted percentage.
- `v080-downloads-curved-reveal-2026-11-27.mp4` — slowed recording of the
  Curved reveal from the running candidate. It is cropped to the popup and
  dock; the full desktop is not published.
- `v080-downloads-progress-indeterminate-frames-2026-11-27.mp4` — 2 fps
  frame sampling of the real indeterminate ring, made after the screen
  recorder portal stopped accepting new sessions. It is illustrative, not a
  smooth animation capture; the animation was inspected live.
- `v080-downloads-cards-2026-11-27.png` — final Cards appearance.
- `v080-downloads-classic-2026-11-27.png` — final Classic appearance with
  large icons, variable-width labels, and the newest item nearest the dock.
- `v080-downloads-classic-left-2026-11-27.png`,
  `v080-downloads-classic-straight-2026-11-27.png`, and
  `v080-downloads-classic-right-2026-11-27.png` — the same Classic column
  with each explicit direction.
- `v080-downloads-classic-vertical-2026-11-27.png` — Classic on a left dock,
  proving the vertical-side behavior.
- `v080-downloads-real-progress-2026-11-27.png` — real Yandex Browser
  download ring and `72%` badge on the final diagnostic build.
- `v080-downloads-radial-classic-right-2026-11-27.png` — final radial
  Classic stack on the bottom dock, dark background.
- `v080-downloads-radial-classic-right-light-2026-11-27.png` — the same
  stack on a light background.
- `v080-downloads-radial-classic-left-2026-11-27.png`,
  `v080-downloads-radial-classic-straight-2026-11-27.png`, and
  `v080-downloads-radial-classic-auto-2026-11-27.png` — Left, Straight, and
  Automatic on the bottom dock.
- `v080-downloads-radial-cards-left-2026-11-27.png`,
  `v080-downloads-radial-cards-straight-2026-11-27.png`, and
  `v080-downloads-radial-cards-right-2026-11-27.png` — the Cards style with
  the same radial trajectory and its gentler card rotation.
- `v080-downloads-radial-classic-vertical-left-2026-11-27.png`,
  `v080-downloads-radial-classic-vertical-left-toward-2026-11-27.png`, and
  `v080-downloads-radial-classic-vertical-right-2026-11-27.png` — Classic on
  the left/right docks. The toward-dock bend is intentionally reduced so it
  cannot cross the dock.
- `v080-downloads-radial-classic-top-2026-11-27.png` — Classic on the top
  dock.
- `v080-text-render-comparison-2026-11-27.png` — the controlled 0–30° text
  comparison for QtRendering normal/High/VeryHigh and CurveRendering.
- `v080-text-render-dpr125-2026-11-27.png` — the same comparison rendered at
  `QT_SCALE_FACTOR=1.25`.
- `v080-downloads-radial-final-candidate-2026-11-27.png` — the running final
  diagnostic candidate with the real XDG Downloads directory, the saved
  `folder-download` theme icon, Classic style, and Right direction.
- `v080-downloads-label-automatic-2026-11-28.png` — Classic with Automatic
  label position on the real XDG Downloads.
- `v080-downloads-label-left-2026-11-28.png` — Classic with Left labels.
- `v080-downloads-label-right-2026-11-28.png` — Classic with Right labels.
- A left-edge corner Fan was also inspected live; its arc shifted into the
  available quadrant and stayed on screen.

## Manual acceptance checklist

- [ ] Add, remove, reorder, hide, and restore the widget from Manage Dock
      Widgets; verify the one-time seed does not return after removal.
- [ ] Verify Folder, thumbnail-Stack, and Custom appearances at rest, on
      hover, and during Classic and Spring magnification.
- [ ] Select a theme icon and a local image for Custom, reset both, and
      confirm the theme folder fallback for an invalid or removed image.
- [ ] Verify Automatic/Fan/Grid/Curved on all four edges, on a clean desktop
      and over windows; confirm the popup never leaves the screen.
- [ ] Verify Cards and Classic Curved styles with Automatic, Left, Straight,
      and Right directions on all four edges; confirm the column starts beside
      the dock icon, the newest item is nearest, the more-items action is at
      the far end, and the saved direction is unchanged when space is tight.
- [ ] Verify Classic with long Russian and English names, hover, context
      menu, drag-out, and hit testing on a rotated row; open a nested folder
      from Classic.
- [ ] Confirm the icon centers form one smooth arc, each label keeps a
      constant offset from its icon, and labels do not jump when their text
      length changes. Straight must have zero tilt.
- [ ] Inspect the rotated labels at normal and fractional scaling for torn
      glyphs, blur, color fringing, or a pre-rasterized look.
- [ ] Select Automatic, Left, and Right for Classic at each bend direction
      and confirm the labels mirror around the unchanged icon centers.
- [ ] Confirm Cards does not expose the label-position control and its card
      layout is unchanged.
- [ ] Near screen edges, confirm an explicit side is honored or safely
      mirrored for display only without rewriting the saved value.
- [ ] Verify Curved with 1, 5, 9, and many files: the column stays readable,
      screen-bounded, and its final row opens Grid.
- [ ] Verify Fan with 1, 5, 10, and many files: names, hover, “more items” to
      Grid, tooltips, keyboard, and scrolling.
- [ ] Open files, enter folders, go back, open the current folder in Dolphin,
      use item and widget context menus, copy a path, and drag a file out.
- [ ] Start a real Yandex Browser download; verify the animated indeterminate
      ring before aggregate progress arrives, then the filled ring, percentage
      badge, and source label; confirm completion updates the stack and
      bounces once.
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
- Curved shows at most nine rows and delegates the rest to the scrollable
  Grid through its final row.
- A Custom image keeps its aspect ratio inside the square dock slot, so a
  very wide or tall image leaves empty space rather than being cropped.
- Classic caps names at 240 px and elides longer text; the tooltip exposes the
  full name. The whole entry rotates around the icon center, so QML hit
  testing follows the visible rotated shape.
- An explicit Left/Right label side may be mirrored for the current display
  when the requested side cannot fit after the existing visible-count and
  angle adaptation. The saved value is not rewritten; if neither side fits,
  the existing Grid fallback is used. Cards never exposes or applies the
  setting.
- The radial maximum angle is 24° in the tested implementation. Raw
  CurveRendering and NativeRendering were not selected: VeryHigh QtRendering
  was the cleanest consistent result at 12–14 px labels.
- A bend toward a vertical dock is globally limited so the entry cannot cross
  the dock; the saved Left/Right setting remains unchanged. On a left dock,
  Left is therefore much flatter than Right.
- Cards deliberately use 0.45 × the Classic rotation; the arc centers are
  shared, but wide cards remain more horizontal for readability.
- Hidden/opaque temporary activity older than one hour is treated as stale.
  This prevents old interrupted downloads from pinning the ring, but a
  genuinely stalled download older than an hour also stops counting as
  active.
- An opaque temporary cannot identify an overwritten existing final file, so
  that overwrite case does not trigger a completion bounce.
- The aggregate percentage is only as trustworthy as the browser's Unity
  signal; a browser that reports unrelated progress while a temporary file
  exists can still produce a generic aggregate label. KDockW cannot identify
  the file or destination from that API.
- Nested folder browsing uses the existing Folder Stack model and therefore
  uses its KIO behavior; the root icon continues to represent Downloads.
- The final candidate Build ID and test counts are recorded above. Owner
  visual acceptance remains outstanding.
