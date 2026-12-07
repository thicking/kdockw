# Panel Inherit Plasma Theme Compatibility — Issue #4

Date: 2026-11-30

Issue: [thicking/kdockw#4](https://github.com/thicking/kdockw/issues/4)

Reporter: `Sadi58`. Distribution: Debian 13 and Debian 14. No comments at
investigation time.

Feature branch: `fix/v080-panel-inherit`

Integrated into `feat/v0.8.0-adaptive-dock-sizing` by fast-forward at
`becfa33c729cff921fd17192bdc7c2b9bca60204`.

Implementation commits: `4083b750886cbe86a5cc35a5a3f3c601c6724c6e` (theme artwork)
and `b4b1b5a` (compositor region follows the frame mask).

## Reported behavior

Selecting **Panel Inherit** looked like **Acrylic**, even though the reporter's
custom Plasma style uses a `panel-background.svg` that draws an almost
transparent panel with very little tint. The reporter compared the KDockW result
with the real Plasma panel on the same desktop.

## Root cause

Confirmed in the v0.8.0 code:

- `backgroundEffectPlan()` gave Panel Inherit and Acrylic the same blur state;
  Panel Inherit only added the contrast effect.
- `computeBackgroundColor()` returned the same Header or Selection color for
  both styles.
- `src/qml/main.qml` painted `DockView.backgroundColor` for every style except
  Acrylic. The Plasma theme's `widgets/panel-background` artwork was never
  loaded or rendered.

Panel Inherit therefore differed from Acrylic only by the compositor contrast
effect. A custom panel background with low alpha could not appear.

## Fix

- Added `PanelInheritBackground.qml`, a `KSvg.FrameSvgItem` that renders
  `widgets/panel-background` with the current Plasma theme.
- KSvg resolves themed images through its global `ImageSet`, which defaults to
  an application-specific `svgtheme` directory. The component points that
  `ImageSet` at `plasma/desktoptheme/` and selects the theme from
  `plasmarc` `[Theme] name`, with `default` as the fallback.
- Added the `DockTheme` QML singleton (`PlasmaDesktopTheme`) in C++. It reads
  the theme from `plasmarc` and watches the file with `KDirWatch`, so changing
  the Plasma theme while KDockW runs repaints the dock and the settings
  miniature.
- The dock and the Settings style miniature both use the same component. The
  existing opacity setting scales the theme artwork; it no longer replaces the
  theme's tint.
- The dock background rectangle stays transparent for Panel Inherit. The
  `FrameSvgItem` mask is passed to `DockView`, so the KWin blur/contrast region
  follows the Plasma frame's actual rounded shape instead of a wider
  `cornerRadius` rectangle. If the mask is unavailable or stale, the existing
  rounded rectangle remains the fallback.
- The "Use accent color" switch is no longer shown for Panel Inherit because the
  theme artwork supplies the colors. Acrylic and Tinted keep it.
- Popup cards still use `DockView.backgroundColor` (resolved header/accent
  color) for readable content. They do not nine-patch the panel artwork; this
  is recorded as a limitation, not as panel-style inheritance.

Acrylic, Tinted, Transparent, the background opacity range, the blur region and
the settings layout are otherwise unchanged.

## Automated verification

- Production CTest: **311/311**
  (`build/v080-production-release`, log
  `.agent-work/logs/trash-hardening/ctest-prod-panel-inherit-mask.log`).
- Diagnostic CTest: **318/318**
  (`build/v080-diagnostic-release`, log
  `.agent-work/logs/trash-hardening/ctest-diag-panel-inherit-mask.log`).
- New regression checks:
  - `DockMain::test_panelInheritRendersPlasmaPanelBackground` verifies that the
    dock uses `widgets/panel-background` for style 0 and hides it for style 3.
  - `SettingsMiniDock::test_panelInheritUsesPlasmaPanelBackground` verifies the
    same for the Settings miniature.
- Existing background-effect plan tests, settings layout, MiniDock and
  Application Launcher tests remain green.

Production binary:

- GNU Build ID: `01e5ef59be6bb0b446932d32fb79b0ddd1e9b5de`
- SHA-256:
  `09b02515eebdc8a8690acb4220f9187c3d3a2769f5c69f1febd7e3606e6aaca7`

Diagnostic binary (feature worktree):

- GNU Build ID: `d25be6aa0bf97c6ee1eb14c0826dfc04471a2a67`
- SHA-256:
  `58c6588ee9ecc59aa61d0e12b6094cf9dfef42e40195d61be0ad601e73e82547`

Staged review candidate (integrated branch, not started on the owner desktop):

- Profile: `diagnostics/v080-dev/profiles/panel-inherit-review/kdockwrc`
  (Panel Inherit, opacity 1.0, always visible, bottom edge).
- `tools/kdockw-v080-dev-start --preflight-only --profile panel-inherit-review`
  passed; metadata resolves and stable KDockW remains running.
- GNU Build ID: `d8cb8cf065ee6a01813535c43482efd22fa3856f`
- SHA-256:
  `a77e40ffd4b4937d8a2dd155733ad66a541639998cf1763cb27a74956504aeda`
- A nested capture with this staged binary and the synthetic green theme
  produced the same `(0,255,0,216)` panel pixel and reported
  `themeMaskRects=7`, `regionRects=7`
  (`.agent-work/issues/issue-4/candidate-mask-panel-inherit-test/`).

## Visual verification

An isolated nested KWin 6.6 session at 1600×900 ran the diagnostic binary with a
separate `XDG_CONFIG_HOME` and `plasmarc`. The diagnostic profile used Panel
Inherit, opacity 1.0 and a bottom dock. The session used the software Qt Quick
fallback; `KSvg.FrameSvgItem` still rendered and the screenshots were captured
with Spectacle inside the nested session.

Evidence under `.agent-work/issues/issue-4/`:

| Run | Theme | Style | Result |
| --- | --- | --- | --- |
| `final-panel-inherit-test` | synthetic `kdockw-test` theme with a green panel background | Panel Inherit | Dock panel pixel `(0,255,0,216)`; the visible panel is the theme artwork |
| `nested-test-acrylic` | same synthetic theme | Acrylic | Dock panel pixel `(222,224,226,255)`; Acrylic does not use the theme artwork |
| `final-panel-inherit-kite` | installed `kite-dark` theme | Panel Inherit | Dock panel pixel `(70,76,81,216)`; the translucent Plasma panel artwork is visible |
| `nested-theme-switch` | synthetic theme, then `kite-dark` while running | Panel Inherit | First capture green, second capture kite-dark after rewriting `plasmarc`; live theme change works |

Screenshots:

- `.agent-work/issues/issue-4/final-panel-inherit-test/shots/dock.png`
- `.agent-work/issues/issue-4/nested-test-acrylic/shots/dock.png`
- `.agent-work/issues/issue-4/final-panel-inherit-kite/shots/dock.png`
- `.agent-work/issues/issue-4/nested-theme-switch/shots/dock-second.png`
- `.agent-work/issues/issue-4/candidate-mask-panel-inherit-test/shots/dock.png`

**CONFIRMED:** Panel Inherit now renders the selected Plasma theme's panel
background, and a live theme change updates it. Acrylic remains independent of
the theme artwork.

## Owner acceptance — 2026-12-02

The owner accepted Issue #4 on the `feat/v080-update-channels` candidate
(HEAD `9abafe0`, which includes the Panel Inherit implementation), **6/6
PASS**, no remarks:

1. Theme inheritance — PASS.
2. Style switching — PASS.
3. Transparency — PASS.
4. Plasma theme change without restart — PASS.
5. Settings preview — PASS.
6. Popup windows — PASS.

The functional commit remains `becfa33`; the accepted candidate SHA is
`9abafe0`.

## Owner acceptance checklist

1. Unlock the Plasma session (the investigation session was locked).
2. Start the staged review candidate with
   `tools/kdockw-v080-dev-start --profile panel-inherit-review`.
3. Open Settings → Background and confirm the Panel Inherit miniature shows
   the Plasma panel artwork.
4. Confirm the dock matches the real Plasma panel, including a custom theme
   with low Alpha.
5. Change the Plasma desktop theme while KDockW runs and confirm the dock
   updates without a restart.
6. Check the dock corners and the blur/contrast edge on a wallpaper; the effect
   should follow the theme shape, not a wider rounded rectangle.
7. Confirm Acrylic, Tinted and Transparent are unchanged, then stop the
   candidate and restore stable v0.7.2.

## Limitations / not verified

- The reporter's custom theme is not available locally. The fix was verified
  with the installed `default`/`kite-dark` themes and a synthetic theme with a
  strongly different panel artwork; the reporter's exact Debian session was not
  reproduced.
- The owner's real Plasma/Wayland desktop was locked during capture. The nested
  compositor used the Qt Quick software fallback and no real wallpaper, so
  compositor blur behaviour is not part of this evidence.
- The Settings style miniature was checked by the QML test and uses the same
  component, but no screenshot of the open Settings window was captured.
- Popup cards (Launcher, Downloads, Folder, Overflow, Preview) still use the
  resolved theme color, not the panel artwork.
- `clang-format` is not installed in this environment; formatting was checked
  manually and with `git diff --check`.
- Owner visual acceptance in a real Plasma/Wayland session is still required
  before this task is marked `done`.

## Scope

No push, merge to `main`, tag, release, Issue comment or Issue closure was
performed. The stable v0.7.2 installation and production configuration were not
changed.
