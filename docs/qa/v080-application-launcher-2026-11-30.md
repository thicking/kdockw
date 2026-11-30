# v0.8.0 Application Launcher Improvements — QA

Date: 2026-11-30

Scope: approved Application Launcher items from GitHub Issue #7 on top of
accepted Trash integration.

Branch: `feat/v080-application-launcher`

Base: `3884195` (`feat/v0.8.0-adaptive-dock-sizing`)

Implementation commits: `f96f439`, `7980540`, `e43bbec`, `a3a7c10`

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

- The resize handle sits at the popup corner away from the dock and the close
  button. Bottom-dock popups use the top-left corner, top-dock popups the
  bottom-right, left-dock popups the bottom-right and right-dock popups the
  bottom-left.
- The handle is now fully inside the popup content input region, has a visible
  circular background and a header reserve so it does not cover the search
  field.
- A gesture captures one reference frame. The pointer scene position and the
  current popup origin are converted to logical screen space on every sample,
  so moving the popup cannot feed its own movement back into the delta.
- The dock-side edge stays fixed: bottom-dock popups keep the bottom edge,
  top-dock popups keep the top edge, left-dock popups keep the left edge and
  right-dock popups keep the right edge.
- Width and height are clamped to the available work area and saved separately
  for macOS Launchpad, Windows Start and KDE Hierarchical.
- Defaults remain 900x600, 680x600 and 800x600.
- The size is persisted through KConfig and reused on the next open.
- The settings page offers a reset action for the current style.

### Why the previous resize was unstable

The previous gesture mixed two coordinate systems: it used the moving popup's
scene coordinates while also changing the popup position, so the next sample
described the pointer relative to a different surface. The handle was also on
the dock-side bottom-right corner, so growing downward pushed the popup into
the dock/work-area clamp, and part of its hit area could fall outside the
popup content input region. Moving the handle to the top-right made it collide
with the compact close button. The final implementation uses a stable
screen-space delta, a fixed dock-side edge, a free-corner handle fully inside
the content, and a 24 px header reserve. QML tests simulate movement while
compensating for popup movement and check that a reversed drag returns to the
starting size.

### Optional compact close button

- Added `ApplicationLauncherCompactCloseButton.qml`, a circular red close
  control consistent with the approved window-preview close button.
- The existing labelled Close button remains the default.
- The setting switches all three launcher styles at runtime.

### Background opacity

- Added an Application Launcher surface opacity setting.
- Default is 100% opaque; range is 55–100% in 5% steps.
- Only the launcher surface becomes translucent. Text and icons stay opaque.
- The launcher background color keeps its alpha channel. A controlled
  black/white stripe fixture showed the stripes and the fixture title through
  the launcher at 55% and no see-through at 100%.
- Downloads Stack previously composited `DockView.backgroundColor` against
  `Kirigami.Theme.backgroundColor`, which forced alpha to 1.0. It now keeps the
  dock surface alpha, matching the Window Preview implementation.

### Optional Launchpad page counter

- Added a `Show page number` setting for the Launchpad “Page X of Y” label.
- Page dots remain visible and clickable when the label is hidden.
- The label is already hidden when the catalog fits on one page.

### Style names

| Internal ID | English UI label | Russian UI label | Description |
| --- | --- | --- | --- |
| `launchpad` | macOS Launchpad | Launchpad в стиле macOS | Full-page application grid with page dots and folders. |
| `start` | Windows Start | Меню «Пуск» в стиле Windows | Search, pinned applications and the full application list. |
| `hierarchical` | KDE Hierarchical | Иерархическое меню KDE | XDG menu categories and a shared Favorites folder. |

The Russian labels are the strings actually shown in Settings. “Start” and
“Hierarchical” are internal English labels, not missing UI modes.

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
  placement for all edges, tiny work areas, fixed-edge resize direction for
  all four dock edges, reversed drags, per-style persistence, clamping,
  compact close/page counter switching, opacity at 55/75/100% across all three
  styles, and the diagnostic Launchpad route.
- `qml_tst_application_launcher_settings`: 4 tests passed, including the new
  switches, opacity slider, reset-size action and the internal-to-visible
  style label table.
- `qml_tst_downloads_stack`: passed, including the new check that the popup
  surface preserves the dock's alpha channel.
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
  press inside the launcher page could cancel the mouse-area grab. A later
  synthetic-pointer attempt still showed the popup canceling the grab; that
  limitation is recorded under live verification, not treated as proof that
  the physical gesture fails.

## Live candidate

- Version: `0.8.0-dev`
- Source HEAD: `a3a7c10` (implementation commit; test-only commits follow)
- GNU Build ID: `becbd6f34e7c8982e9fb72ef95ec3ef976b8ee98` (build tree and
  staged ELF match)
- Profile: `application-launcher-review`
- Profile config SHA-256:
  `7936687b2f22d960b1c9ea6d2466abaa8ac41252d7f7a032b61a9d5549a0eab3`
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
  enabled. At 55% surface opacity over a black/white stripe fixture, the
  stripes and fixture title were visible through the launcher; at 100% they
  were not. Text and icons stayed opaque and readable.
- The launcher resize handle was visible at the free top-left corner with a
  circular background and did not cover the search field. A synthetic drag
  still does not complete in the popup; that remains the known automation
  limitation below.
- Windows Start and KDE Hierarchical both opened in their own layouts. The
  Start profile had no Plasma favorites, so its pinned area showed the empty
  state; the layout itself was visible.
- Launchpad reopened at a persisted 600x400 and recalculated its page count
  from 6 to 15. This verifies the per-style size is read back and used.

### Not verified live

- The physical mouse drag on the corner handle could not be observed with the
  synthetic pointer: the popup canceled the synthetic drag after the press.
  The same synthetic drag works in a normal QML window, so the limitation is
  specific to the popup/synthetic-input combination. Automated tests cover
  direction, popup movement, reversal, clamping and persistence, but the owner
  must confirm the real drag gesture in the candidate.
- Downloads Stack transparency was not captured over the stripe fixture; its
  surface alpha is covered by the QML test and the code now matches the
  Window Preview rule.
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
  `.agent-work/logs/trash-hardening/ctest-prod-al-fixes-final.log` and
  `.agent-work/logs/trash-hardening/ctest-diag-al-fixes-final.log`; targeted
  logs `targeted-al-fixes.log` and `targeted-al-fixes-diag.log`.
- Candidate profile:
  `diagnostics/v080-dev/profiles/application-launcher-review/kdockwrc`.
- Screenshots (worktree main `.agent-work/screenshots/application-launcher/`):
  `evidence-final-launchpad.png`, `evidence-final-launchpad-page2.png`,
  `evidence-final-launchpad-page3.png`, `evidence-final-launchpad-page4.png`,
  `evidence-compact-opacity.png`, `evidence-start.png`,
  `evidence-hierarchical.png`, `evidence-resized-600x400.png`,
  `evidence-launcher-55-fixture.png`, `evidence-handle-top-left.png`.
- The candidate was left running for owner acceptance. Stop and restore stable
  with `tools/kdockw-v080-dev-stop-and-restore`.
