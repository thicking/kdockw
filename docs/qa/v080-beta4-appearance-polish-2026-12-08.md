# KDockW v0.8.0-beta.4 appearance polish — candidate evidence

Date: 2026-12-08

This record covers AP-01–AP-05, the first appearance-polish task after the
public `0.8.0-beta.3` release. The candidate is prepared for owner manual
acceptance; no version bump, tag, push, merge or publication was performed.

## Baseline

- Published beta.3 commit: `992d1373427f8e46ab227e6d4f18c93676a77374`
- Post-release documentation commit: `68d870586b9652a6f95279c05d1b056947397b0a`
- Feature branch: `fix/v080-beta4-appearance-polish`

## AP-01 — Panel Inherit popup color

**Root cause:** `computeBackgroundColor()` applied the hidden/stale
`UseAccentColor` value to Panel Inherit. The Panel Style page hides the accent
switch for this style, so a value left over from Acrylic could not be cleared.
The dock painted the Plasma panel artwork, while every popup consumed
`DockView.backgroundColor` and used the Selection (accent) color.

**Fix:** Panel Inherit now resolves the Plasma Header color and ignores
`UseAccentColor`. Acrylic/Tinted keep their explicit accent/system/custom
behavior. All KDockW-owned popups consume the resolved
`DockView.popupBackgroundColor`, which is Header for Panel Inherit.

## AP-02 — Transparent popup glass

**Root cause:** the Transparent style hid the dock surface but popups fell
back to an opaque theme color at `BackgroundOpacity`; there was no independent
popup opacity or blur control.

**Fix:** added neutral popup glass in Transparent using a Window color with
`PopupBackgroundOpacity` (default 0.72) and `PopupBlurEnabled` (default true).
`PopupGlass.qml` applies `KWindowEffects::enableBlurBehind()` and the optional
background-contrast effect to each native KDockW popup window when visible.
The preview surface applies the same rule in `PreviewController`. The dock
itself stays fully transparent.

KWin 6.7 exposes no per-window blur-radius setting through
`KWindowEffects`. The page offers only a real blur on/off control and states
that the Plasma compositor owns the radius. No fake intensity slider was
added.

## AP-03 — Acrylic custom color

`AcrylicUseCustomColor` (default false) and `AcrylicTintColor` (default
`#4b4144`) were added. Existing Acrylic configurations continue to use the
Header color unless the owner explicitly enables the custom color, preserving
the old appearance. The setting page reuses the Tinted switch and color-swatch
components. The dock and all own popups use the same resolved tint.

## AP-04 — ColorDialog reopen

**Root cause:** the persistent Qt Quick `ColorDialog` reuses its internal
saturation/lightness canvas across hide/show. On Qt 6.10.2 the second open
showed a blank/white gradient while the HEX field, hue slider and picker handle
survived. A standalone reproduction captured this before the fix.

**Fix:** `ColorSwatchButton` now creates the dialog through a `Loader` for each
open and destroys it after close/accept/cancel. This gives the saturation
canvas fresh scene-graph resources. The selected color is still read from the
host and persisted only on accept; cancel leaves it unchanged. A QML regression
test performs 30 open/close cycles and checks accept/cancel behavior.

## AP-05 — Unified popup appearance

The shared popup source was extended to the Application Launcher (all three
styles and categories), Folder Stack, Downloads Stack, Overflow Stack, Media
Player, Window Preview, grouped-preview thumbnails and the dock tooltip.
Transparent popups use the new neutral glass; other styles use the resolved
dock color. Native KDE context menus and system tooltips remain KDE-themed:
forcing the dock palette into `QMenu`/KDE-native surfaces would break the
platform integration, so they are documented as an intentional exception.
The Trash widget has no KDockW-owned popup; its menu is native KDE.

## Configuration

New `General` keys:

| Key | Default | Purpose |
| --- | --- | --- |
| `AcrylicUseCustomColor` | false | Enable a fixed Acrylic tint |
| `AcrylicTintColor` | `#4b4144` | Acrylic custom tint |
| `PopupBackgroundOpacity` | 0.72 | Transparent popup glass opacity |
| `PopupBlurEnabled` | true | Blur behind Transparent popups |

No existing key is rewritten on load. An older config keeps its
`BackgroundStyle`, `BackgroundOpacity`, `TintColor`, `UseAccentColor` and
`UseSystemColor` values; the new keys take their defaults. This was checked
with a KConfig unit test.

## Verification

- Host QML suite: **46/46 PASS** (offscreen, Qt 6.10.2).
- Background unit tests: **5 cases / 35 assertions PASS**.
- Production Release CTest: **333/333 PASS** (prior same-source VM run).
- Diagnostic Release CTest: **340 tests, 0 failed, 1 opt-in skip** (prior same-source VM run).
- ColorDialog lifecycle: **30 open/close cycles PASS**, accept and cancel tests
  PASS.
- Host Qt 6.10.2 reproduction: persistent ColorDialog produced a blank
  saturation gradient on reopen; the loader-based implementation produced an
  identical valid gradient on both opens.
- The prior Qt 6.11.2 VM run did not reproduce the blank gradient, but the
  lifecycle fix is harmless and the 30-cycle regression passes.
- Visual evidence:
  - `.agent-work/sessions/v080-beta4-appearance/screens/before/`
  - `.agent-work/sessions/v080-beta4-appearance/screens/after/`
  - `.agent-work/sessions/v080-beta4-appearance/screens/vm-before/`
  - `.agent-work/sessions/v080-beta4-appearance/screens/vm-after/`
  - ColorDialog before/after: `color-dialog-legacy-reopen.png`,
    `color-dialog-reopen.png`.
  - Dock/launcher matrix: `*-desktop.png`, `*-launcher.png`. The QML
    offscreen matrix cannot render the Acrylic shader; real compositor
    acceptance remains owner-only. The transparent launcher capture preserves
    client alpha; a full compositor screenshot is not available from the
    nested software compositor.

The automated results above were collected from the same source before the
environment policy changed. The beta.4 diagnostic binary was rebuilt on
TUXEDO OS and passed `--preflight-only`; the suite was not repeated because no
appearance code changed after those results. Debian 14 is no longer a required
test or acceptance environment. The diagnostic-profile tooling changed
afterwards; the targeted `kdockw_v080_launcher_reliability` and
`kdockw_diagnostic_config_seed` tests passed **2/2** in the diagnostic build.

## Profile preparation

The earlier `appearance-polish-review` profile was created with a reduced
config. The launcher only seeds an absent or empty profile
(`kdockw_seed_config_if_empty`); it intentionally preserves a non-empty
profile, so the candidate used the stale settings and lost the owner's
`DockEntries` and `PinnedLaunchers`. There was no refresh path.

`--refresh-config` now replaces the isolated profile with a current copy of the
installed user's `kdockwrc`, including `DockEntries`, `PinnedLaunchers`,
widgets, folders, icon order and placement, sizes, animations and appearance.
The production file is only read. The previous profile config is archived
under `diagnostics/v080-dev/backups/profile-config/`; the copy is written
atomically, checked byte-for-byte, and kept at mode `0600`.

The profile now matches `/home/stout/.config/kdockwrc` byte-for-byte
(6502 bytes, SHA-256
`8213394ffb3991062db8da488754c8264ba7a1a3496edc2f00f7693f6648efbc`).
The production file hash was unchanged by the refresh.

## Manual acceptance

The diagnostic profile is `diagnostics/v080-dev/profiles/appearance-polish-review`.
Normal acceptance runs on TUXEDO OS. If a previous diagnostic session is still
active, restore it first with the command below. Then stop the installed beta.3
service and launch the isolated candidate with the current production settings:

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

The first command is a safe no-op when no diagnostic session exists; it restores
the installed beta.3 if a previous candidate is still recorded. The next two
commands stop the installed beta.3 whether it was started by Plasma or by the
restore script. The diagnostic launcher refuses to start while any KDockW
process is running; do not use `pkill` to force it.

`--refresh-config` is required when the profile already exists; without it the
launcher preserves the profile config. The flag is refused with
`--preflight-only`. The launcher preserves a permission-matching backup of the
installed `kdockwrc`, keeps the candidate on the separate profile and does not
overwrite the user's production configuration.

Return to the installed beta.3 with:

```sh
cd /home/stout/Documents/vibecoding/kdockw
KDOCKW_STABLE_VERSION=0.8.0-beta.3 tools/kdockw-v080-dev-stop-and-restore
```

The restore script stops only the recorded candidate service, removes its
generated KWin Desktop Entry and starts `/usr/bin/kdockw` (v0.8.0-beta.3) from
the recorded stable binary. It leaves the isolated profile and candidate build
in place for diagnosis. No nested KWin and no Plasma restart are used.

Acceptance scenarios:

1. Panel Inherit: dock and Application Launcher (all styles), Folder Stack,
   Downloads Stack, Overflow Stack, Media Player and Window Preview use the
   panel color, not blue accent; switch a leftover accent on/off and restart.
2. Transparent: dock has no panel; popups show neutral glass at the configured
   opacity; toggle blur off/on and compare (radius is compositor-owned);
   switch Light/Dark and move the dock to all four edges.
3. Acrylic: accent on, accent off with Header, and custom `AcrylicTintColor`;
   restart and confirm persistence; check dock and all popups share the color
   and keep blur.
4. Tinted: open the color picker, choose a color, OK; open/close 30 times;
   verify the saturation gradient every time; Cancel leaves the old color;
   close/reopen Settings; restart KDockW.
5. AP-05: open every own popup from the list above; confirm the same resolved
   surface color. Native KDE context menus/tooltips are intentionally
   system-themed.
6. Capture before/after screenshots or a short video for the owner report.

## Candidate

- Version: `0.8.0-dev` (diagnostic)
- Code commits: `3bdbf57` (appearance implementation/tests), `1660bcd`
  (candidate evidence), `9d3f16e` (manual acceptance steps)
- Profile refresh tooling: `9b8e794` (`--refresh-config` and tests)
- Diagnostic binary:
  `/home/stout/Documents/vibecoding/kdockw/build/v080-diagnostic-release/stage/bin/kdockw`
- GNU Build ID: `d06e007849b9de6eeadd6ee29cb23fe065c12fea`
- SHA-256:
  `62879a4aa2d7916c774f44023e403ace0879be0f1844b6dbed29ede18592034d`
- Profile: `diagnostics/v080-dev/profiles/appearance-polish-review`
- Built and preflighted on TUXEDO OS with installed `0.8.0-beta.3` running;
  the candidate was **not** launched by the agent.
- Manual acceptance is required before any version bump, tag or publication.

## Known limitations

- KWin controls blur radius globally; no per-window radius is exposed.
- Native KDE context menus and system tooltips intentionally stay native.
- Acrylic shader rendering is not captured by the offscreen QML matrix.
- Compositor-level alpha, fractional scaling, rotation and exhaustive
  light/dark combinations remain NOT VERIFIED.
- Issue #3 remains blocked and is outside this task.
