# v0.8.0 Application Launcher Improvements — QA

Date: 2026-11-30

Scope: approved Application Launcher items from GitHub Issue #7 on top of
accepted Trash integration.

Branch: `feat/v080-application-launcher`

Base: `3884195` (`feat/v0.8.0-adaptive-dock-sizing`)

Implementation commits: `f96f439`, `7980540`, `e43bbec`, `a3a7c10`,
`a6ce51a` (rejected by owner acceptance), `a0b8e1c` (current candidate)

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

- The resize handle is always at the bottom-right corner of the popup, in all
  three styles and for bottom, top, left and right docks. This is an explicit
  owner requirement after the previous candidate moved the handle by dock edge.
- The 28x28 handle is fully inside `contentItem`, so it is inside the popup
  window input region. It has a visible circular background and the diagonal
  resize cursor.
- The popup top-left stays fixed for the whole gesture. `beginResize()` stores
  the starting size and one local scene position; `updateResize()` adds the
  local scene delta to the starting size. The popup is not repositioned while
  the pointer is down, so the pointer reference frame does not move under the
  gesture.
- Width and height are clamped to the available work area. Reaching the work
  area edge limits further growth without closing the popup.
- The popup's top-left fixed behavior means a bottom-dock popup cannot grow
  downward past the work-area edge; that growth is clamped, as specified.
- Size is saved separately for macOS Launchpad, Windows Start and KDE
  Hierarchical, defaults remain 900x600, 680x600 and 800x600, and the settings
  page offers a reset action for the current style.

### Why the `a6ce51a` candidate regressed

The owner re-acceptance failed resize in all three styles and all dock
positions:

> «Вообще не работает. Иконка должна быть в нижнем правом углу всегда»

`a6ce51a` moved the handle to a dock-dependent corner and repositioned the
popup on every resize sample. That combined a moving window with pointer
coordinates taken from the moving window's scene, added coordinate-conversion
and clamp feedback, and moved the affordance away from the owner-required
bottom-right corner. The current candidate reverts the corner movement and the
popup repositioning; it keeps only the simpler local scene delta. The
automated pointer test proves that a press on the handle reaches the
`DragHandler` and starts the gesture; it does not prove physical pointer
movement on Wayland, which remains an owner acceptance step.

### Optional compact close button

- Added `ApplicationLauncherCompactCloseButton.qml`, a circular red close
  control consistent with the approved window-preview close button.
- The existing labelled Close button remains the default.
- The setting switches all three launcher styles at runtime.

### Background opacity

- The control is **Launcher background opacity**, separate from the dock panel
  opacity. The range is 55–100% in 5% steps; the default is 100%. The settings
  description now states both facts explicitly.
- The value is stored as `ApplicationLauncherBackgroundOpacity` (Double,
  0.55–1.0) and is applied as the alpha of the popup background rectangle.
  Text, icons and controls stay opaque.
- The owner reported “fully transparent at 0%, otherwise about 75%”. The
  Launcher slider cannot produce 0%: its minimum is 55%. A 0% value can only
  come from the separate dock `BackgroundOpacity` slider (0–100%), from a
  hand-edited configuration value, or from a different surface. A new unit
  test loads a hand-edited `ApplicationLauncherBackgroundOpacity=0.0` and
  confirms KConfig clamps it to 0.55, so even a hand-edited Launcher value
  cannot produce 0%. The exact control used by the owner is still to be
  confirmed; the separate dock `Opacity` slider remains the likely source.
- `[KDOCKW_LAUNCHER_OPACITY]` now records the setting, the background color
  alpha, content opacity, and popup size when the popup opens and whenever the
  background color changes. It is enabled by `KDOCKW_LAUNCHER_TIMING`.
- QML tests cover 0/25/50/55/60/75/90/100% alpha propagation, live changes while
  the popup is open, and the 55–100 slider range. Offscreen alpha tests are not
  proof of the final Wayland compositor blend.
- Downloads Stack previously composited `DockView.backgroundColor` against
  `Kirigami.Theme.backgroundColor`, which forced alpha to 1.0. It now keeps the
  dock surface alpha, matching the Window Preview implementation. This fix
  remains accepted and unchanged.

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

## Owner re-acceptance after `a6ce51a`

Result: **3 PASS, 1 Partial, 4 FAIL**. The seven previously accepted
scenarios keep their PASS status and are not re-tested unless a real
regression is proven.

| Scenario | Result | Evidence |
| --- | --- | --- |
| macOS Launchpad resize | FAIL | Owner acceptance |
| Windows Start resize | FAIL | Owner acceptance |
| KDE Hierarchical resize | FAIL | Owner acceptance |
| Resize at other dock positions | FAIL | Owner acceptance |
| Application Launcher opacity | Partial | 0% transparent, other values visually similar |
| Downloads Stack transparency | PASS | Owner acceptance |
| Window Preview | PASS | Owner acceptance |
| Light and dark themes | PASS | Owner acceptance |

Owner statements:

- Resize: «Вообще не работает. Иконка должна быть в нижнем правом углу всегда»
- Opacity: «Она либо полностью прозрачная если поставить 0%, либо полупрозрачная примерно 75%, других вариантов нет»

The current candidate implements the mandatory bottom-right handle rule and
keeps the popup in one place during the gesture. The physical drag is still
awaiting owner re-test.

## Automated verification

### Targeted tests

- `qml_tst_application_launcher_popup`: 31 tests passed, including
  bottom-right handle geometry for all four dock edges and all three styles, direct size-delta
  direction and reversal, real pointer press reaching the `DragHandler` and
  starting the gesture, per-style persistence, clamping, compact close/page
  counter switching, opacity alpha at 0/25/50/55/60/75/90/100%, live opacity
  changes while open, and all three styles.
- `qml_tst_application_launcher_settings`: 4 tests passed, including the new
  switches, the 55–100 opacity slider range, reset-size action and the
  internal-to-visible style label table.
- The pointer test intentionally stops at handler activation: Qt Quick Test
  does not deliver synthetic moves to the grabbed popup window. It does not
  claim that the physical drag completes.
- `qml_tst_downloads_stack`: passed, including the new check that the popup
  surface preserves the dock's alpha channel.
- `kdockw_unit_tests '[taskiconprovider]'`: 75 assertions in 7 test cases
  passed, including the absolute encoded-path regression.
- `kdockw_unit_tests '[settings][launcher]'`: 13 assertions in 2 test cases
  passed, including a hand-edited `ApplicationLauncherBackgroundOpacity=0.0`
  that must load as 0.55. The Launcher setting therefore cannot produce the
  owner's 0% state.
- `Changing any single setting persists it across a restart`: passed after
  adding the new autosave connections.
- `msgfmt --check --check-format` passed for the Russian catalog.

### Full suites

- Production CTest: **310/310** passed on `a0b8e1c`; log
  `.agent-work/logs/trash-hardening/ctest-prod-al-final5.log`.
- Diagnostic CTest: **317/317** passed on `a0b8e1c`; log
  `.agent-work/logs/trash-hardening/ctest-diag-al-final5.log`.
- The counts increased by one from the 309/316 baseline because a new Catch2
  case, “Application Launcher opacity below the supported minimum is clamped”,
  was registered as an individual CTest in both configurations.
- The final QML-only style-handle test was added after those full runs; the
  same `qml_tst_application_launcher_popup` executable was rerun directly and
  passed 31/31. Production code was unchanged by that test-only commit.

### Tests that failed during development

- The first full Production run after adding the new settings failed
  `Changing any single setting persists it across a restart` because the new
  entries were not yet connected to autosave. The failure was fixed, the
  isolated test passed, and the full Production suite was rerun successfully.
- A resize test initially measured the test host window instead of the popup
  window. The production implementation was corrected to rely on the popup's
  implicit size, and the test now checks the popup itself.
- The new pointer test first expected a full drag inside the popup window.
  The press reached the handler, but Qt Quick Test delivered no further
  synthetic moves after the grab; the test was narrowed to the verifiable
  press/activation/release path, and the limitation is recorded as
  NOT VERIFIED instead of turning it into a false pass.
- The owner's re-acceptance after `a6ce51a` failed four resize scenarios and
  marked launcher opacity Partial. Those failures are the reason for the
  current revert and are not hidden behind green automated runs.

## Live candidate

- Version: `0.8.0-dev`
- Source HEAD: `a0b8e1c` (production code; documentation commits follow)
- GNU Build ID: `c6dd8add239ba7a776ae5b7414ab573876971d4e` (build tree and
  staged ELF match)
- Profile: `application-launcher-review`
- Profile config SHA-256:
  `3e5256e6bbdbcc49c02417a4a0264e6bb3805d8ec63f63482cc4fc7691641bef`
  (snapshot at handoff; the diagnostic app autosaves this isolated profile,
  so the hash can change when the owner changes a setting)
- Session: Wayland, `eDP-1`, 1920x1080, scale 1
- Production configuration remained at SHA-256
  `48d3d333052880d8726e091fe38821f4e070e27bcccba5f6955c8fa0e05d8416`
  before the candidate run, after stopping it, and after the stable restore.

### Observed live

- The launcher opened from the dock icon in the real Plasma Wayland session.
- macOS Launchpad opened at the default 900x600, below the top of the work
  area and above the dock, with the labelled Close button, “Страница 1 из 6”,
  page dots.
- Mouse-wheel input changed the Launchpad page from 1 to 2, 3 and 4, with the
  page counter updating each time. This confirms that existing wheel page
  switching still works.
- Page 4 showed the `MAX` application with its icon from the desktop entry's
  absolute `Icon=/usr/share/pixmaps/max.png` path. Before the provider change
  this was the missing-icon class reported in Issue #7.
- The compact red circular close button replaced the labelled button when
  enabled. In the earlier live fixture at 55% surface opacity over a
  black/white stripe background, the stripes and fixture title were visible
  through the launcher; at 100% they were not. Text and icons stayed opaque
  and readable.
- The current code places the resize handle at the bottom-right corner with a
  circular background, fully inside the content input region. This location is
  covered by offscreen geometry tests for all four dock edges; it has not yet
  been re-observed in a live owner session. The previous top-left screenshot
  belongs to the rejected candidate and is not current evidence.
- The live candidate's `[KDOCKW_LAUNCHER_OPACITY]` trace at setting 0.55
  recorded `backgroundAlpha: 0.549996` and `contentOpacity: 1`, confirming
  that the KConfig value reaches the popup background with the expected alpha.
  This is not a measurement of the final compositor blend.
- Windows Start and KDE Hierarchical both opened in their own layouts. The
  Start profile had no Plasma favorites, so its pinned area showed the empty
  state; the layout itself was visible.
- Launchpad reopened at a persisted 600x400 and recalculated its page count
  from 6 to 15. This verifies the per-style size is read back and used.

### Not verified live

- The physical mouse drag on the bottom-right handle is **NOT VERIFIED**.
  Qt Quick Test confirms that a press reaches the handle and activates the
  resize gesture, but its synthetic moves are not delivered after the popup
  grab. Direct size-delta tests cover direction, reversal, clamping and
  persistence; they do not replace the real Wayland gesture. The owner must
  confirm it in the running candidate, with the `[KDOCKW_LAUNCHER_RESIZE]`
  trace available if it fails.
- The compositor-level appearance of the Launcher opacity at 55/75/100% was
  not measured. The QML alpha chain is covered by tests, but the final Wayland
  blend still requires owner observation with the
  `[KDOCKW_LAUNCHER_OPACITY]` trace.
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
  `.agent-work/logs/trash-hardening/ctest-prod-al-final5.log` and
  `.agent-work/logs/trash-hardening/ctest-diag-al-final5.log`; targeted
  logs `.agent-work/logs/trash-hardening/targeted-al-final4.log` and
  `.agent-work/logs/trash-hardening/targeted-al-diag-final4.log`.
- Diagnostic trace command for one physical gesture:
  `tools/kdockw-v080-dev-start --profile application-launcher-review --launcher-timing`
  then open the Launcher from the dock and drag the bottom-right handle. The
  log is `diagnostics/v080-dev/logs/kdockw.log`; look for
  `[KDOCKW_LAUNCHER_RESIZE]` and `[KDOCKW_LAUNCHER_OPACITY]`.
- Candidate profile:
  `diagnostics/v080-dev/profiles/application-launcher-review/kdockwrc`.
- Screenshots (worktree main `.agent-work/screenshots/application-launcher/`):
  `evidence-final-launchpad.png`, `evidence-final-launchpad-page2.png`,
  `evidence-final-launchpad-page3.png`, `evidence-final-launchpad-page4.png`,
  `evidence-compact-opacity.png`, `evidence-start.png`,
  `evidence-hierarchical.png`, `evidence-resized-600x400.png`,
  `evidence-launcher-55-fixture.png`. These earlier screenshots document the
  accepted layouts and sizes; `evidence-handle-top-left.png` belongs to the
  rejected `a6ce51a` candidate and must not be used as current evidence.
- The candidate was left running for owner acceptance. Stop and restore stable
  with `tools/kdockw-v080-dev-stop-and-restore`.
