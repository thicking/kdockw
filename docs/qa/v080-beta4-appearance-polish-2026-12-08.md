# KDockW v0.8.0-beta.4 appearance polish — round 2

Date: 2026-12-08

This record covers the owner's second appearance acceptance round after the
public `0.8.0-beta.3` release. No version bump, tag, push, merge or publication
was performed.

## Status

- AP-02 Transparent popup glass: **accepted**.
- AP-04 ColorDialog reopen: **accepted**.
- AP-05 Unified popup appearance: **accepted** with the remaining AP-01/AP-03
  exceptions.
- AP-01 Panel Inherit popup color: **failed round 1, fixed for round 2; review**.
- AP-03 Acrylic custom color: **failed round 1, fixed for round 2; review**.

AP-02, AP-04 and AP-05 are not being redesigned. The round-2 changes are
limited to the two failed color paths and their regression coverage.

## Baseline

- Published beta.3 commit: `992d1373427f8e46ab227e6d4f18c93676a77374`
- Post-release documentation commit: `68d870586b9652a6f95279c05d1b056947397b0a`
- Feature branch: `fix/v080-beta4-appearance-polish`
- Round-2 implementation: `1efac51`
- Previous HEAD before round 2: `5908550`

## AP-01 — Panel Inherit popup color

### Proven root cause

The previous fix removed the stale Selection/accent color, but then used
`KColorScheme(QPalette::Normal, KColorScheme::Header)` as the Panel Inherit
base. In this session the application color scheme is `KlassyLight`, whose
Window/Header background is `240,240,240` (`#f0f0f0`). The Plasma desktop theme
is `kite-dark`; its panel artwork uses the theme's own `colors` file:

```text
/usr/share/plasma/desktoptheme/kite-dark/colors
[Colors:Window]
BackgroundNormal=70,75,81
```

KSvg does not use the application palette for `widgets/panel-background`. Its
`ImageSet` loads `plasma/desktoptheme/<theme>/colors` and `Svg::Background`
maps `ColorScheme-Background` to `KColorScheme::Window`. A direct offscreen
KSvg render of `widgets/panel-background` with `kite-dark` produced:

- center pixel: `RGBA(70, 76, 81, 216)` — dark panel artwork
- artwork alpha: `216 / 255 ≈ 0.847`
- application Header fallback used by the old popup path: `#f0f0f0` — light gray

That is exactly the observed mismatch: the dock drew the dark Plasma artwork,
while Application Launcher and the other popups used the light application
Header color. The old `UseAccentColor` leak was fixed, but the base color was
still from the wrong color system.

Evidence:

- `.agent-work/sessions/v080-beta4-appearance/round2/ksvg-panel-artwork.png`
- `.agent-work/sessions/v080-beta4-appearance/round2/panel-artwork-probe.qml`
- `.agent-work/sessions/v080-beta4-appearance/round2/panel-compare-uniform.png`

### Fix

`plasmaPanelBackgroundColor()` now resolves the active theme exactly as KSvg
does for the panel artwork:

1. Read `[Theme] name` from `plasmarc` (fallback `default`).
2. Locate `plasma/desktoptheme/<theme>/colors` through
   `QStandardPaths::GenericDataLocation`, also trying the `default` theme.
3. Open that file as a simple KConfig and read
   `KColorScheme(Window, NormalBackground)`.
4. Fall back to the application Window color only when no theme colors file
   exists.

`computeBackgroundColor(PanelInherit, ...)` now returns that theme color with
the configured opacity. The dock's `PanelInheritBackground` item is unchanged:
it still renders `widgets/panel-background` through KSvg. `DockView` and the
Settings preview share the same `resolvedBackgroundColor()` mapping. A QML
`DockTheme.themeNameChanged` connection re-applies the dock color when the
Plasma theme changes, even if the panel mask shape stays the same.

The dock visual appearance was not modified.

## AP-03 — Acrylic custom color

### Proven root cause

The full settings path was present:

- `ColorDialog` → `ColorSwatchButton.onPicked`
- `DockSettings.acrylicTintColor` → KConfig `AcrylicTintColor`
- `AcrylicUseCustomColor` → KConfig
- `AcrylicTintColorChanged` → `DockView::applyBackgroundStyle()`
- QML ShaderEffect tint uniforms ← `DockView.backgroundColor`

The renderer, however, was given the wrong color string:
`DockView::backgroundColor()` and `SettingsWindow::previewBackgroundColor()`
called `computeBackgroundColor(..., m_settings->tintColor(), ...)` even when
`AcrylicUseCustomColor` was true. `computeBackgroundColor(Acrylic)` then passed
that value to `QColor::fromString()`. `AcrylicTintColor` was read only by the
Settings `MiniDock` QML, not by the real dock or its popups.

That explains the exact owner observation: the swatch showed the selected
light color and the settings preview could show it, while the real dock and
Application Launcher kept the dark `TintColor` (for example `#110801` or
`#44362c`) because the Acrylic shader received that stale color.

### Fix

`computeBackgroundColor()` now takes separate `tintColorHex` and
`acrylicTintColorHex` arguments. `resolvedBackgroundColor(settings)` is the
single settings-to-renderer mapping used by both `DockView` and
`SettingsWindow`, and it passes:

- `TintColor` for Tinted;
- `AcrylicTintColor` for Acrylic when `AcrylicUseCustomColor` is enabled;
- Selection color when `UseAccentColor` is enabled;
- Header color when Acrylic uses neither accent nor custom color.

The Acrylic shader still receives the resolved color through
`DockView.backgroundColor` and its opacity through the color alpha. The dock's
custom color now updates live and applies to all KDockW-owned popups through
`DockView.popupBackgroundColor`.

## Color pipeline

### Panel Inherit

```text
plasmarc theme name
  -> plasma/desktoptheme/<theme>/colors
  -> KColorScheme(Window, NormalBackground)
  -> plasmaPanelBackgroundColor()
  -> resolvedBackgroundColor(settings) -> DockView.backgroundColor
                                      -> DockView.popupBackgroundColor
  -> popup Rectangle + PopupGlass blur/contrast
```

The dock itself uses the same theme file through
`PanelInheritBackground → KSvg.FrameSvgItem → widgets/panel-background`.
No application Header or Selection color is used for Panel Inherit.

### Acrylic

```text
ColorDialog -> ColorSwatchButton
  -> DockSettings.acrylicTintColor + AcrylicUseCustomColor
  -> KConfig
  -> AcrylicTintColorChanged -> DockShell -> DockView::applyBackgroundStyle()
  -> resolvedBackgroundColor(settings)
  -> computeBackgroundColor(Acrylic, TintColor, AcrylicTintColor, opacity, ...)
  -> DockView.backgroundColor
  -> ShaderEffect tintR/tintG/tintB/tintOpacity
  -> DockView.popupBackgroundColor -> own popup surfaces
```

Priority remains: `UseAccentColor` first, then `AcrylicUseCustomColor`, then
the Header color. `UseSystemColor` remains a Tinted-only switch.

## Configuration

No new keys were added in round 2. The existing keys remain:

| Key | Default | Purpose |
| --- | --- | --- |
| `AcrylicUseCustomColor` | false | Enable a fixed Acrylic tint |
| `AcrylicTintColor` | `#4b4144` | Acrylic custom tint |
| `PopupBackgroundOpacity` | 0.72 | Transparent popup glass opacity |
| `PopupBlurEnabled` | true | Blur behind Transparent popups |

Existing configurations load without migration. `TintColor` and
`AcrylicTintColor` remain independent.

## Regression tests

- `DockView exposes the resolved Acrylic custom color`
  - Sets `TintColor=#112233`, `AcrylicTintColor=#abcdef`, custom Acrylic on.
  - Checks `DockView.backgroundColor` is `#abcdef`, not `#112233`.
  - Changes the Acrylic color and verifies `backgroundColorChanged` and the
    new resolved color.
- `resolved Acrylic color follows AcrylicTintColor, not Tinted TintColor`
  - Exercises the settings → `resolvedBackgroundColor()` mapping with opacity
    `0.6`.
- `kdockw_panel_inherit_theme_color`
  - Uses a controlled Plasma theme with dark `[Colors:Window]` and light
    `[Colors:Header]`.
  - Creates a real `DockView` and checks `popupBackgroundColor()` is the dark
    Window color, not the Header color.
- `test_acrylicOverlayReceivesResolvedBackgroundColor` (QML)
  - Checks the Acrylic `ShaderEffect` receives the exact resolved RGBA from
    `DockView.backgroundColor`.
- `test_panelInheritRendersPlasmaPanelBackground` remains in place.

The offscreen QML software backend cannot render the Acrylic fragment shader.
The QML test verifies the shader input path; the actual compositor-blur
appearance remains owner-visual.

## Verification

- Production Release CTest: **335/335 PASS**
  - Log: `.agent-work/sessions/v080-beta4-appearance/ctest-prod-round2-final.log`
- Diagnostic Release CTest: **342 tests, 0 failed, 1 opt-in skip**
  - Log: `.agent-work/sessions/v080-beta4-appearance/ctest-diag-round2-final.log`
- Host QML suite: **48/48 PASS** in the diagnostic configuration.
- Background unit tests: **5 cases / 38 assertions PASS** plus the new
  `[dockview]` and `[background-appearance]` cases.
- Panel Inherit controlled-theme test: **PASS**.
- Host KSvg probe: `widgets/panel-background` center `(70,76,81,216)`.
- `msgfmt`, docs SEO, `git diff --check`: PASS.
- `clang-format`: NOT VERIFIED (executable unavailable).

## Profile preparation

The acceptance profile is again a current copy of the installed beta.3
configuration. The launcher only seeds an absent or empty profile, so the
explicit refresh remains required for an existing profile:

- Profile: `diagnostics/v080-dev/profiles/appearance-polish-review/kdockwrc`
- Production: `/home/stout/.config/kdockwrc`
- Size: 6502 bytes
- SHA-256: `8213394ffb3991062db8da488754c8264ba7a1a3496edc2f00f7693f6648efbc`
- 29 `DockEntries`, 26 `PinnedLaunchers`
- The production file hash was unchanged by the refresh.
- The previous candidate-edited profile was archived under
  `diagnostics/v080-dev/backups/profile-config/`.

`--refresh-config` is part of the launch command below.

## Manual acceptance

If a previous diagnostic session is active, restore it first. Then stop the
installed beta.3 and launch the isolated candidate with the current production
settings:

```bash
cd /home/stout/Documents/vibecoding/kdockw
KDOCKW_STABLE_VERSION=0.8.0-beta.3 tools/kdockw-v080-dev-stop-and-restore
systemctl --user stop kdockw-v080-restored.service 2>/dev/null || true
mapfile -t units < <(systemctl --user list-units --type=service --state=running \
  --no-legend 'app-com.thicking.kdockw@*.service' | awk '{print $1}')
((${#units[@]})) && systemctl --user stop "${units[@]}"
KDOCKW_STABLE_VERSION=0.8.0-beta.3 \
  tools/kdockw-v080-dev-start --profile appearance-polish-review --refresh-config
```

AP-01 acceptance:

1. Select **Panel Inherit**. Do not change the dock appearance.
2. Open Application Launcher in Launchpad, Start and Hierarchical styles.
3. Open Folder Stack, Downloads Stack, Overflow Stack, Media Player and Window
   Preview.
4. Confirm that every popup uses the dark panel theme background, not the
   light gray application header. The popup must remain readable and keep the
   compositor blur/contrast.
5. Switch Plasma theme or restart KDockW and confirm the popup color follows
   the panel.

AP-03 acceptance:

1. Select **Acrylic**, disable **Use accent color**, enable **Custom color**.
2. Set opacity to 60%.
3. Choose clearly different colors in sequence: red, green, blue, white and
   black. Each must visibly change the dock and every own popup while KDockW
   is running.
4. Restart KDockW and confirm the last color and opacity persist.
5. Confirm the Acrylic blur remains enabled and the popup text stays readable.

Accepted regressions to recheck without redesign:

1. Transparent: popup opacity and blur controls still work.
2. ColorDialog: open/close 30 times, gradient visible every time; OK applies,
   Cancel does not.
3. Unified popup appearance: all own popups share the resolved surface;
   native KDE menus/system tooltips remain native.

Return to the installed beta.3 with:

```sh
cd /home/stout/Documents/vibecoding/kdockw
KDOCKW_STABLE_VERSION=0.8.0-beta.3 tools/kdockw-v080-dev-stop-and-restore
```

## Candidate

- Version: `0.8.0-dev` (diagnostic)
- Implementation commit: `1efac51`
- Binary:
  `/home/stout/Documents/vibecoding/kdockw/build/v080-diagnostic-release/stage/bin/kdockw`
- GNU Build ID: `19725821aac30090e7d2ae5bf0bacc42b3428044`
- SHA-256:
  `a6040382f39ac5eab64d3dcae2003fbff17f9d87c46c44ff488c0b39d96b20af`
- Profile: `diagnostics/v080-dev/profiles/appearance-polish-review`
- The candidate was **not launched by the agent**. The installed beta.3 was
  not modified; the profile was refreshed by its documented helper. An
  owner-launched round-1 candidate session was still active at handoff and was
  stopped with the standard restore script; installed `0.8.0-beta.3` is
  running again under `kdockw-v080-restored.service`.
- Preflight after the round-2 build: PASS, stable beta.3 remained running.

## Known limitations

- KWin controls blur radius globally; no per-window radius is exposed.
- Native KDE context menus and system tooltips intentionally stay native.
- The offscreen software backend cannot render the Acrylic fragment shader;
  the shader input path is tested, but the final compositor appearance needs
  owner visual acceptance.
- Panel Inherit popups now use the same theme background color as the dock.
  Panel artwork is translucent by design; the compositor combines it with the
  wallpaper and blur. Exact pixel equality of the composited popup and dock is
  owner-verified, not asserted by an offscreen screenshot.
- Compositor-level alpha, fractional scaling, rotation and exhaustive
  light/dark combinations remain NOT VERIFIED.
- Issue #3 remains blocked and is outside this task.
