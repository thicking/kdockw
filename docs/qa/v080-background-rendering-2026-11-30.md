# Issue #3 — Background Rendering Investigation

Date: 2026-11-30

Issue: [thicking/kdockw#3 — Weird background issue](https://github.com/thicking/kdockw/issues/3)

Reporter: `Morbiuzx`. Issue state at investigation: open, no comments.

Branch: `feat/v0.8.0-adaptive-dock-sizing`

Base investigation HEAD: `996255a`

## Original evidence

Materials downloaded from the Issue and retained in
`.agent-work/issues/issue-3/`:

| File | SHA-256 |
| --- | --- |
| `screenshot-1.png` | `28d74d6921bc24a1c05f32a34aa6b1fe5e16020bb38cc44aacf4672d5e76043a` |
| `screenshot-2.png` | `0b13db6b123e74ac4966953bc74dcf7d3e76374052d1e6d32a9ec66bfafc63e8` |
| `kdockw.txt` | `74fed8dc870ceaa3cbc419271a2ada430408615529582817bc8de6e91397f31a` |

The log was already present in previous project state with the same hash.

### Environment from the log

- Output: `HDMI-A-1`, 1600×900 logical pixels.
- Renderer: AMD Radeon RX 9060 XT (`radeonsi, gfx1200, ACO, DRM 3.64,
  7.3.5-1-cachyos-bore`).
- Wayland; preview capture first `cpu-only` during renderer detection, then
  `auto` from settings; DMA-BUF frames become ready.
- Dock edge: bottom (icons at the bottom centre).
- Visibility: mode 1; startup log shows the dock initially hidden, then a
  reveal animation. This is consistent with auto-hide/dodge.
- KDockW, Plasma, KWin, Qt, KDE Frameworks and Mesa package versions are
  **not present in the attached log**.

### Screenshot geometry

Direct pixel inspection, not inference:

- Screenshot 1: the translucent band starts at **y=771** and continues to the
  bottom (900). The dock layer-shell surface in the log is 1600×128 at the
  bottom, so the band begins at the **surface top**, not at the visible panel
  top (the panel icons are around y=839–898).
- Screenshot 2: the band starts at **y≈453** and continues to the bottom; its
  height is about 447. This matches the pre-shown preview overlay surface, not
  the 328×162 preview card.
- The band spans the full output width in both images and has a sharp top
  boundary. It is not the rounded 222×59 dock panel and not the rounded
  preview card.

**CONFIRMED:** the artifact occupies an entire native layer-shell surface
(dock surface in image 1; preview overlay surface in image 2). It is not a
small QML card or panel background.

**LIKELY:** the surface is receiving a compositor blur/contrast/frost effect
over its whole area instead of the region KDockW intends. The observed
full-width, surface-height rectangle and the sharp region boundary fit KWin's
“empty region means the whole window” path. This is not yet proven on the
reporter's AMD compositor.

## Log sequence

Relevant observations from `kdockw.txt`:

- `updateRegionGeometry: QRect(689,907 222x59)` appears during reveal; later
  samples move to y=904, 900, 888, 856, 843, 840, 839. These are normal
  auto-hide transition samples; the negative/off-screen values are not by
  themselves a bug.
- Preview capture reaches `state=4 ready=true` with DMA-BUF and no error.
- Example stream size: `985×488`; thumbnail item/viewport: `260×162.5`;
  resolved source geometry: `327.997×162.5`. The source is wider than the
  viewport and is cropped by the preview layout.
- The log contains no KWin effective blur/contrast region, no layer-shell
  commit trace, no KDockW background-style/opacity values and no timestamps.

The source/viewport difference is real but does not explain a full-width band:
the resulting visible card is about 328 px wide, while the artifact spans
1600 px. It remains a separate preview-quality observation.

## Code audit

The current implementation already restricts compositor effects:

- `DockView::applyBackgroundStyle()` builds a rounded region from
  `DockVisibilityController::panelRect()`.
- `PreviewController::applyPreviewBackgroundEffect()` builds a rounded card
  region from preview content geometry and removes effects when hidden or
  empty.
- `DockView` refuses to apply blur with an empty region; preview does the same.
- KWin 6.6's blur effect treats an **empty** blur/contrast region as “whole
  window”; its `blurRegion()` explicitly substitutes the whole contents rect.
- `KWindowEffects` stores the last region and re-installs it on Expose; the
  client commits the preview input mask explicitly.

A newly added opt-in trace, enabled by `KDOCKW_GEOMETRY_TRACE=1`, reports:

```text
[KDOCKW_BACKGROUND_RENDERING] component=dock style=0 opacity=0.85
surfaceSize=QSize(1600,128) panelRect=QRect(193,136 1214x50)
regionBounds=QRect(193,136 1214x50) regionEmpty=false
```

and the equivalent preview card region. No production behavior changed.

## Reproduction attempts

- A private nested KWin 6.6.6 session at 1600×900 was started with the current
  staged ELF and a 1600×900 profile. Qt fell back to the software renderer;
  KWin's blur effect is disabled on software compositing, so the nested
  session cannot reproduce the full-surface compositor effect.
- The owner workstation screen was locked during the investigation, so the
  real KWin blur path could not be captured without changing the session
  state. No unlock, driver change or global environment change was performed.
- A local screenshot of the dock with `PanelInherit` was black because the
  locked session does not expose its composited contents to Spectacle.

Therefore the reporter's AMD/KWin visual defect is **NOT REPRODUCED locally**.

## Hypotheses assessed

| Hypothesis | Status |
| --- | --- |
| Dock QML background grows with native surface | **LIKELY NOT** — panelRect/interaction geometry remains 222×59 and no full-root background item exists; still, reporter’s panelRect width is not logged |
| Preview card texture causes the band | **REJECTED as sole cause** — card is ~328×162; band is full width/surface height |
| Source/viewport crop causes the band | **REJECTED as sole cause** — crop affects thumbnail content, not the surface backdrop |
| Auto-hide off-screen geometry causes the band | **NOT PROVEN** — observed values are normal transition samples |
| Startup race leaves a full-surface blur/contrast region | **LIKELY** — band matches surface bounds; client code already has empty-region guards |
| AMD/Mesa/KWin compositor effect applies full surface | **LIKELY** — fits the full-surface rectangle; no AMD compositor capture available |
| Graphics backend texture corruption | **NOT VERIFIED** — no client-side corruption evidence; DMA-BUF frames are ready |

No production fix was applied. Guessing a fix would repeat the failed
Application Launcher pattern of changing code without reproducing the user
result.

## Questions for the reporter

These are the missing facts that would distinguish the remaining hypotheses:

1. Which KDockW version and package are installed (`kdockw --version` or the
   release page)?
2. Which exact Plasma, KWin, Qt and KDE Frameworks versions are running?
3. Which background style is selected (Panel Inherit, Transparent, Tinted,
   Acrylic), and what opacity/tint values are configured? Please attach
   `~/.config/kdockwrc` with personal entries removed if necessary.
4. Does restarting only KDockW remove the band, or does it remain until logout
   or reboot?
5. If the Plasma Blur desktop effect is disabled, does the band disappear or
   change?
6. Does switching to the Tinted or Transparent background style remove it?
7. Is fractional scaling or more than one monitor active?
8. Can the reporter run the diagnostic build with
   `KDOCKW_GEOMETRY_TRACE=1` and provide the `[KDOCKW_BACKGROUND_RENDERING]`
   lines before and after opening a preview?

Do not publish a GitHub comment without owner approval.

## Verification

- Production CTest: **310/310**
  (`.agent-work/logs/trash-hardening/ctest-prod-bg-trace.log`).
- Diagnostic CTest: **317/317**
  (`.agent-work/logs/trash-hardening/ctest-diag-bg-trace.log`).
- Application Launcher tests remain green (popup 32/32, settings 6/6).
- Native nested KWin resize remains green.
- Native compositor background reproduction: **NOT VERIFIED** (software nested
  compositor and locked host session).
- No user data, GPU driver, production configuration or stable installation
  was changed.

## Status

Issue #3 remains open and is **Blocked** on reporter environment/compositor
evidence. It is not marked fixed. The parent v0.8.0 remains in progress at
7/11 completed tasks.

No CHANGELOG entry was added because no user-visible fix was confirmed.
