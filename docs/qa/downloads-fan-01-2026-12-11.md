# DOWNLOADS-FAN-01 — Downloads Stack Fan background and input

Date: 2026-12-11
Branch: `fix/v080-stable-blockers`
Verified production candidate before this fix: `fe98bd8`
Fix commit: `f96e55b` (local only, not pushed)
Status: **ACCEPTED / Done** — owner manual acceptance 6/6 PASS on 2026-12-11.

## Owner acceptance

Manual acceptance of the diagnostic candidate: **6/6 PASS**. The owner
confirmed both defects fixed and Fan, Curved and Grid working correctly.

## Defect

Installed production candidate `0.8.0~beta.4-1` (`fe98bd8`, Build ID
`b3a7778fc4e6c391e072ab716087d28d5d068632`) showed, in the Downloads Stack
arc mode:

1. a large blurred/contrast rectangle over the whole popup AABB, including
   empty space between the curved column and the window edges;
2. empty space inside the AABB swallowed clicks and did not close the stack,
   and hovering it still behaved as if it were part of the widget.

## Root causes

### 1. Window-wide blur/contrast in arc modes

`DownloadsStackPopup.qml` already hides the rectangular background in Fan and
Curved (`background` rectangle `visible: currentMode === "grid"`), so the
visible rectangle was not the QML background.

The popup owns a `PopupGlass` object. `PopupGlass.apply()` calls
`DockView.setPopupGlass(window, ...)`, which enables KWindowEffects
`BlurBehind` and `BackgroundContrast` for the **whole native popup window**
whenever the window is visible. The Fan/Curved window is exactly the AABB
needed to host the transformed cards, so KWin blurred that entire rectangle.
The glass was mode-agnostic: nothing disabled it for the arc modes.

### 2. Rectangular native input region

`QQC2.Popup` with `popupType: Popup.Window` creates a native toplevel. Its input
region is the whole rectangular surface. `closePolicy` includes
`CloseOnPressOutside`, but that only handles presses **outside** the popup
window. Inside the window, only the per-card/label `MouseArea`s existed; there
was no handler for the empty AABB space, so the press was swallowed by the
popup window and nothing happened. Hover behaved the same way: the cards only
hover under their own MouseAreas, but the window still occupied the rectangle.

## Fix (`f96e55b`)

`src/qml/DownloadsStackPopup.qml`:

- `popupGlass` receives an `arcMode` (`fan` or `curved`) and disables blur and
  contrast for both arc modes. Grid keeps the existing glass and background.
  `PopupGlass` re-applies the KWindowEffects calls when the mode changes while
  the popup is visible, so no stale blur/contrast region survives a switch.
- The Fan and Curved layers gain a full-layer `MouseArea` **below** the cards
  (`downloadsStackFanBackdrop`, `downloadsStackCurvedBackdrop`). It consumes
  presses on empty space and calls `closeWithAnimation()`, i.e. the same close
  path as the existing click-outside. Card, label and "more" MouseAreas stay
  above it and keep their activation and drag paths.
- Fan cards get a stable `objectName` for regression tests.

No change to the popup window size, AABB, fan/curved geometry, curvature,
rotations, card sizes, text plates, reveal/close animations, grid mode, or
other popups.

### Why not a non-rectangular Wayland input region

A `QWindow::setMask()` input region would make empty-space clicks fall through
to the window below. That risks activating desktop files or dock items and the
existing `CloseOnPressOutside` path would not reliably see the press (popup
grab semantics vary). Local hit-testing keeps the press inside the popup,
closes deterministically and cannot leak synthetic clicks. The window remains
rectangular only for layout; it no longer defines the interactive widget area.

## Tests

`tests/qml/tst_downloads_stack.qml`, new cases:

- `test_popupArcModesDisableTheWindowGlass` — Fan disables blur/contrast,
  switching to Grid restores them and the background rectangle, switching back
  to Fan removes them again, Curved also has no glass; the recorded
  `DockView.setPopupGlass` calls match the QML state.
- `test_popupFanEmptyAreaClosesWithoutActivation` (top/bottom/left/right edges)
  — a press in the empty AABB corner closes the popup and does not call
  `DownloadsStack.openItem`.
- `test_popupFanCardClickStillActivates` — a click on the topmost card still
  opens the corresponding row.
- `test_popupFanEmptyHoverDoesNotHoverCards` — moving over empty space does not
  hover any fan card.
- `test_popupArcModeEmptyFolderFallsBackToGrid` — an empty folder keeps the
  grid fallback with its existing background and glass.

Existing Downloads Stack, dock, and preview popup suites were run as part of
the full suites below.

## Results

- `qml_tst_downloads_stack`: **37 passed, 0 failed**.
- Production CTest: **350/350 PASS**.
- Diagnostic CTest: **357/357 PASS**.
- `qml_tst_downloads_stack_dock`, `qml_tst_preview_popup`, and the full
  `qml_tst_dock_main` suite passed in the full runs.

## Not verified automatically

- Absence of the actual KWin compositor blur in a physical Wayland session
  (the QML test verifies the KWindowEffects calls, not compositor pixels).
- Real pointer delivery on the compositor for the empty-space press; the QML
  test injects the press into the popup window.
- Fractional device-pixel-ratio rendering of the cards and backdrop.
- Light/dark theme appearance and screenshot-level regression.

These were covered by the owner's manual acceptance (6/6 PASS), not by
automation.

## Final exact-SHA gate

Verified SHA: `badfbb5f7f29476dbf41a37321223a9007099c30` (branch
`fix/v080-stable-blockers`, pushed).

| Gate | Result | Evidence |
|---|---|---|
| Build & tests | **PASS** CTest 350/350, release tooling 164 / 1 opt-in skip | [48767599861](https://github.com/thicking/kdockw/actions/runs/48767599861) |
| Exact-SHA Distro E2E | **PASS** all three targets | [48767605629](https://github.com/thicking/kdockw/actions/runs/48767605629) |

Matrix counts: Debian 13 **222 passed / 21 skipped**; Ubuntu 26.04
**230 / 13** plus two-output **12** and three-output **1**; Fedora 45
**230 / 13** plus **12** and **1**; 0 failed, no core-dump artifacts.

### Production DEB for Ubuntu 26.04

Downloaded from the green matrix artifact `kdockw-package-ubuntu-26.04`:

- Manifest: commit `badfbb5f7f29476dbf41a37321223a9007099c30`, target
  `ubuntu-26.04`, version `0.8.0-beta.4`, filename
  `kdockw_0.8.0~beta.4-1_amd64.deb`.
- SHA-256: `76077372a9b1efa6699ad3ae37849354045c0c671adfd2799e8ef222db3a458c`
  (matches the manifest and the copied file byte-for-byte).
- Package binary Build ID:
  `835c7fa329de8e4fa2e949e4f8101b201f28445e` (stripped); `--version` prints
  `kdockw 0.8.0-beta.4`.
- TUXEDO OS 24.04 (noble) check: all `Depends` satisfied (Qt 6.10.2, KF 6.24,
  Plasma 6.6.6, glibc 2.39); ELF requires at most `GLIBC_2.34` and
  `GLIBCXX_3.4.29`; host provides 2.39 / 3.4.33.
- Delivered as
  `/home/stout/Downloads/kdockw-0.8.0-stable-candidate-badfbb5-ubuntu-amd64.deb`
  (1,183,248 bytes). The previous `fe98bd8` package is kept for rollback.
- The Debian package version string is still `0.8.0~beta.4-1` (no version bump),
  so installing is a same-version reinstall, not an upgrade.

## Candidate

`build/v080-diagnostic-release/stage/bin/kdockw`, `0.8.0-dev`,
Build ID `50576d28e82d4760bdf6e6e18cc0ec859f2a85af`,
SHA-256 `387b052b9b910513e99e9f97aad2161e3c085e1fc56df3c8643c8b1fdb0d5792`,
commit `f96e55b0b8c0c77fc6931ae999129d3ba4eff5ab`.

Full launcher preflight could not run because the owner's diagnostic session
record is active and the launcher refuses read-only preflight while a session
exists. The standalone metadata check passed:

```text
KService matched kdockw-v080-diagnostic-release.desktop to the diagnostic executable
and grants Plasma window management, activation feedback, and KWin ScreenCast.
```

## Manual acceptance

The owner's current diagnostic instance must be stopped first (it is not the
installed production dock). Do not use `--refresh-config`; the existing
`ci-blockers-review` profile is reused.

```bash
tools/kdockw-v080-dev-stop-and-restore
tools/kdockw-v080-dev-start --profile ci-blockers-review
```

Checks:

1. Settings -> Downloads Stack: select **Fan**; open the stack.
2. No rectangular blur/contrast haze behind the arc; only the individual
   cards and their labels are visible.
3. Click an icon and a text plate — they still open the file/folder.
4. Click the "more items" button if present — it still opens the grid.
5. Click empty space between cards and near the AABB edges — the popup closes,
   no file opens.
6. Hover empty space — no card highlight/tooltip.
7. Repeat with **Curved** and with **Grid**; Grid must keep its existing
   background and blur.
8. Switch Fan -> Grid -> Fan while the popup is open; no stale blur remains.

Restore:

```bash
tools/kdockw-v080-dev-stop-and-restore
```
