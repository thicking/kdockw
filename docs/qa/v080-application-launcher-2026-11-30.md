# v0.8.0 Application Launcher Improvements — QA

Date: 2026-11-30

Scope: approved Application Launcher items from GitHub Issue #7 on top of
accepted Trash integration.

Branch: `feat/v080-application-launcher`

Base: `3884195` (`feat/v0.8.0-adaptive-dock-sizing`)

Implementation commit: `f96f439`

Worktree: `.agent-work/worktrees/trash-hardening-integration`

## Implemented

### Work-area-aware positioning

- Added `DockView.availableGeometry`, backed by
  `QScreen::availableGeometry()`, with live updates on
  `QScreen::availableGeometryChanged`.
- The launcher popup now positions itself inside the available work area
  rather than the full screen geometry. Panels, reserved dock space and other
  exclusive zones are therefore excluded.
- Placement is clamped for all four dock edges. Oversized requests are reduced
  to the work area, and a very small work area takes precedence over the
  normal minimum size.
- Opening or changing the launcher while the work area changes closes the
  existing popup, matching the previous screen-geometry behavior.

### Per-style mouse resizing

- Added a bottom-right resize handle to the popup.
- Width and height are clamped to the available work area and saved separately
  for macOS Launchpad, Windows Start and KDE Hierarchical.
- Defaults remain 900x600, 680x600 and 800x600.
- The size is persisted through KConfig and reused on the next open.
- The settings page offers a reset action for the current style.

### Optional compact close button

- Added `ApplicationLauncherCompactCloseButton.qml`, a circular red close
  control consistent with the approved window-preview close button.
- The existing labelled Close button remains the default.
- The setting switches all three launcher styles at runtime.

### Background opacity

- Added an Application Launcher surface opacity setting.
- Default is 100% opaque; range is 55–100% in 5% steps.
- Only the launcher surface becomes translucent. Text and icons stay opaque.

### Optional Launchpad page counter

- Added a `Show page number` setting for the Launchpad “Page X of Y” label.
- Page dots remain visible and clickable when the label is hidden.
- The label is already hidden when the catalog fits on one page.

### Absolute desktop icon paths

- `TaskIconProvider` now percent-decodes an icon identifier when the decoded
  value is an absolute path. This covers desktop files with
  `Icon=/absolute/path/icon.png`, which QML encodes with
  `encodeURIComponent`.
- Ordinary theme icon names keep their exact spelling.

### Settings and persistence

New KConfig entries:

- `ApplicationLauncherCompactCloseButton` (`false`)
- `ApplicationLauncherShowPageCounter` (`true`)
- `ApplicationLauncherBackgroundOpacity` (`1.0`, range 0.55–1.0)
- `ApplicationLauncherLaunchpadWidth` / `Height` (`900` / `600`)
- `ApplicationLauncherStartWidth` / `Height` (`680` / `600`)
- `ApplicationLauncherHierarchicalWidth` / `Height` (`800` / `600`)

Every new entry is connected to `Application::connectSettingsAutoSave()`.

## Automated verification

### Targeted tests

- `qml_tst_application_launcher_popup`: 27 tests passed, including work-area
  placement for all edges, tiny work areas, resize clamping and persistence,
  compact close/page counter switching, opacity, and the diagnostic Launchpad
  route.
- `qml_tst_application_launcher_settings`: 4 tests passed, including the new
  switches, opacity slider and reset-size action.
- `kdockw_unit_tests '[taskiconprovider]'`: 75 assertions in 7 test cases
  passed, including the absolute encoded-path regression.
- `kdockw_unit_tests '[settings][launcher]'`: 11 assertions passed.
- `Changing any single setting persists it across a restart`: passed after
  adding the new autosave connections.
- `msgfmt --check --check-format` passed for the Russian catalog.

### Full suites

- Production CTest: 309/309 passed after the final code change.
- Diagnostic CTest: 316/316 passed after the final code change.

### Tests that failed during development

- The first full Production run after adding the new settings failed
  `Changing any single setting persists it across a restart` because the new
  entries were not yet connected to autosave. The failure was fixed, the
  isolated test passed, and the full Production suite was rerun successfully.
- A resize test initially measured the test host window instead of the popup
  window. The production implementation was corrected to rely on the popup's
  implicit size, and the test now checks the popup itself.
- The resize control was moved from a `MouseArea` to a `DragHandler` after a
  press inside the launcher page could cancel the mouse-area grab. The handler
  and the popup corner padding are the final implementation.

## Live candidate

- Version: `0.8.0-dev`
- Source HEAD: `ab85464` (implementation commit `e43bbec102f74816c34bd776034eeb5817364efa`)
- GNU Build ID: `2c473eff5b4053311ea000117054c0cfe67e8886` (build tree and
  staged ELF match)
- Profile: `application-launcher-review`
- Profile config SHA-256:
  `f14b58e7ce45591b034e71080b0e7c066211ad65a7a4abe39490bf1d92df54c2`
- Session: Wayland, `eDP-1`, 1920x1080, scale 1
- Production configuration remained at SHA-256
  `48d3d333052880d8726e091fe38821f4e070e27bcccba5f6955c8fa0e05d8416`
  before the candidate run, after stopping it, and after the stable restore.

### Observed live

- The launcher opened from the dock icon in the real Plasma Wayland session.
- macOS Launchpad opened at the default 900x600, below the top of the work
  area and above the dock, with the labelled Close button, “Страница 1 из 6”,
  page dots and the corner resize affordance.
- Mouse-wheel input changed the Launchpad page from 1 to 2, 3 and 4, with the
  page counter updating each time. This confirms that existing wheel page
  switching still works.
- Page 4 showed the `MAX` application with its icon from the desktop entry's
  absolute `Icon=/usr/share/pixmaps/max.png` path. Before the provider change
  this was the missing-icon class reported in Issue #7.
- The compact red circular close button replaced the labelled button when
  enabled. At 60% surface opacity the launcher background became translucent
  while text and icons stayed readable.
- Windows Start and KDE Hierarchical both opened in their own layouts. The
  Start profile had no Plasma favorites, so its pinned area showed the empty
  state; the layout itself was visible.
- Launchpad reopened at a persisted 600x400 and recalculated its page count
  from 6 to 15. This verifies the per-style size is read back and used.

### Not verified live

- The physical mouse drag on the corner handle could not be observed with the
  synthetic pointer: the popup canceled the synthetic drag after the press.
  The same synthetic drag works in a normal QML window, so the limitation is
  specific to the popup/synthetic-input combination. Automated tests cover the
  clamp and persistence functions, but the owner must confirm the real drag
  gesture in the candidate.
- Multiple monitors and fractional scaling were not available in this session.
- Light Plasma themes were not visually exercised; only the current theme was
  used.

## Not verified

- Production destructive KIO integration (no safe VM/mount-isolated
  environment).
- Full DEB/RPM package builds.
- `clang-format` (not run in this environment).
- Cross-process Dolphin Undo remains unsupported and is not claimed.

## Evidence

- Automated logs: worktree
  `.agent-work/logs/trash-hardening/ctest-prod-application-launcher-final2.log`
  and `.agent-work/logs/trash-hardening/ctest-diag-application-launcher-final2.log`.
- Candidate profile:
  `diagnostics/v080-dev/profiles/application-launcher-review/kdockwrc`.
- Screenshots (worktree main `.agent-work/screenshots/application-launcher/`):
  `evidence-final-launchpad.png`, `evidence-final-launchpad-page2.png`,
  `evidence-final-launchpad-page3.png`, `evidence-final-launchpad-page4.png`,
  `evidence-compact-opacity.png`, `evidence-start.png`,
  `evidence-hierarchical.png`, `evidence-resized-600x400.png`.
- The candidate was left running for owner acceptance. Stop and restore stable
  with `tools/kdockw-v080-dev-stop-and-restore`.
