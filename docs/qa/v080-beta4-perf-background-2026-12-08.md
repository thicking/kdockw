# KDockW v0.8.0-beta.4 — post-acceptance rendering and magnification regressions

Date: 2026-12-08

## Owner acceptance status

The owner accepted the complete appearance polish:

- AP-01 Panel Inherit popup color — **Done**
- AP-02 Transparent popup glass — **Done**
- AP-03 Acrylic custom color — **Done**
- AP-04 ColorDialog reopen — **Done**
- AP-05 Unified popup appearance — **Done**

Appearance progress: **5/5**. The owner subsequently accepted PERF-01,
PERF-02 and AP-06 as well; all eight beta.4 tasks are Done. The accepted
appearance, magnification and background work is not being redesigned.

## Baseline

The published beta.3 is the reference for correct magnification, pointer-entry
responsiveness and dock geometry:

- `kdockw-v0.8.0-beta.3` = `992d1373427f8e46ab227e6d4f18c93676a77374`
- First appearance candidate: `3bdbf57`
- AP-01/AP-03 correction: `1efac51`
- HEAD before this investigation: `c8c27c7`
- Branch: `fix/v080-beta4-appearance-polish`

`git diff kdockw-v0.8.0-beta.3..HEAD -- src/qml/main.qml` changes only the
theme-change connection, the Acrylic overlay object name and the tooltip color.
`PanelInheritBackground.qml` is unchanged. The static dock background layer
tree is therefore the same as beta.3. The regressions must come from the
runtime color/signal path, not from newly added dock layers.

## PERF-01 — first/last icon magnification

### Reproduction

- First and last dock icons drop to slide-show frame rates while magnified.
- Middle icons stay smooth.
- The same behavior is present in each background style when the dock
  background is visible.

### Proven root cause

`DockView.backgroundColor()` is a QML property getter. Before this fix it called
`resolvedBackgroundColor()` on every read, and `resolvedBackgroundColor()` for
Panel Inherit called `plasmaPanelBackgroundColor()`:

```text
DockView.backgroundColor()
  -> resolvedBackgroundColor(settings)
  -> plasmaPanelBackgroundColor()
  -> KSharedConfig::openConfig("plasmarc") + reparseConfiguration()
  -> QStandardPaths::locate("plasma/desktoptheme/<theme>/colors")
  -> KSharedConfig::openConfig(colors, SimpleConfig)
  -> KColorScheme(...)
```

That is configuration and filesystem work on the GUI thread. It is safe as a
one-time theme resolution, not as a QML getter.

`applyBackgroundStyle()` is connected to
`DockVisibilityController::panelRectChanged`. During magnification:

- middle icons keep a constant `leadingGrowth`/`trailingGrowth`, so the
  background geometry does not change;
- the first and last icons shift the growth toward the edge, so
  `dockBackground` changes size/position every frame;
- every panel-rect change calls `applyBackgroundStyle()`, which emitted
  `backgroundColorChanged` and made every `DockView.backgroundColor` binding
  re-read the getter;
- each read repeated the Plasma config/theme lookup.

This exactly matches the edge-only localization. The same path explains
PERF-02: the initial pointer entry animates the background from rest to the
zoomed width, changing `panelRect` every frame; after the animation settles,
middle-icon background geometry is constant and the dock becomes smooth.

The previous `backgroundColorChanged`/`popupAppearanceChanged` emissions on
every geometry update also caused avoidable QML binding churn. That is the
shared mechanism behind the initial-entry and edge slowdowns.

### Fix

- `DockView` caches the resolved background color and popup color.
- `applyBackgroundStyle()` resolves the color once, not once per QML read.
- The Plasma theme color is cached until `refreshPanelInheritColor()` is
  called from the `DockTheme` change handler.
- Color, popup-appearance and style signals are emitted only when the
  corresponding value actually changed. Geometry-only re-applies no longer
  invalidate QML color bindings.
- The dock background layers, magnification engine, adaptive sizing and
  overflow layout were not changed.

### Regression tests

- `DockView exposes the resolved Acrylic custom color` now also verifies:
  a second geometry-style `applyBackgroundStyle()` produces no additional
  `backgroundColorChanged`, `popupAppearanceChanged` or
  `backgroundStyleTypeChanged` signals.
- `DockView.backgroundColor` continues to resolve the accepted AP-01/AP-03
  colors through the controlled-theme and Acrylic tests.

## PERF-02 — pointer entry

The root cause is the same cached color path. The first entry animates
`leadingGrowth + trailingGrowth` from zero to the zoomed width, which changes
`panelRect` every frame. Middle-hover after settle does not change that span.
Removing the per-read config I/O and the redundant signal emission removes the
extra GUI-thread work during the entry animation.

## AP-06 — apparent multiple dock backgrounds

### Audit result

The beta.3 and beta.4 static layer trees are the same for the dock:

- `dockBackground` is transparent for Panel Inherit and Acrylic;
- `PanelInheritBackground` is visible only for style 0;
- `Acrylic ShaderEffect` is visible only for style 3;
- the `dockBackground` Rectangle paints the fill only for style 2;
- `dockShadow` is a shadow outside the panel body and is not a second fill.

A new QML regression,
`test_onlyOneDockBackgroundLayerIsVisiblePerStyle`, checks all four styles:
exactly one fill is active, the configured corner radius is used, and the
inactive Panel Inherit/Acrylic layers are hidden.

### Interpretation

The static duplicate-layer hypothesis is therefore not supported by the code
or the layer test. The beta.4 changes in this path are repeated background
re-application and color/signal churn. During those updates the compositor can
briefly display a background at a different growth/region while the QML layer
geometry is changing, which is the likely source of the transient
multiple-contour appearance. The candidate removes that churn.

This is not claimed as a proven static-layer root cause. Final confirmation of
the rounded corners and the single-panel appearance requires the owner's real
compositor screenshot; offscreen software rendering cannot reproduce the
compositor blur/contrast composition.

## Version comparison

- Stable v0.7.2 is out of scope per the owner's instruction.
- Published beta.3 `992d137` is the correctness reference.
- `3bdbf57` added popup glass, popup appearance signals and the new popup
  color path.
- `1efac51` added per-read Plasma theme color resolution and QML theme
  refresh.
- No commit between beta.3 and HEAD added a second dock background layer or
  changed the magnification/zoom calculator.

## Profiling procedure (owner-run, real GPU)

The agent did not launch the candidate in the owner's desktop session. Real
frame timings below are therefore **NOT VERIFIED** until the owner runs this
short scenario.

```bash
cd /home/stout/Documents/vibecoding/kdockw
KDOCKW_STABLE_VERSION=0.8.0-beta.3 tools/kdockw-v080-dev-stop-and-restore
systemctl --user stop kdockw-v080-restored.service 2>/dev/null || true
mapfile -t units < <(systemctl --user list-units --type=service --state=running \
  --no-legend 'app-com.thicking.kdockw@*.service' | awk '{print $1}')
((${#units[@]})) && systemctl --user stop "${units[@]}"
KDOCKW_STABLE_VERSION=0.8.0-beta.3 \
  tools/kdockw-v080-dev-start --profile appearance-polish-review \
  --refresh-config --performance-diagnostics
```

Use `--refresh-config` only for the first launch of this acceptance run. When
restarting the same candidate later, omit it so the test settings are preserved.

Scenario:

1. Leave the dock idle for 10 s after the first frame.
2. Enter the dock from the desktop directly into the middle; wait 2 s.
3. Hover the first icon for 5 s, the middle icon for 5 s, the last icon for
   5 s.
4. Leave for 1 s, 10 s and 60 s; repeat the center entry after each interval.
5. Repeat at all four edges and in Panel Inherit, Transparent, Tinted and
   Acrylic.
6. Repeat with Adaptive Dock Sizing on/off and with a short and long dock.

Collect:

```bash
tail -n 500 diagnostics/v080-dev/logs/kdockw.log | \
  grep -E 'KDOCKW_PERF_(EVENT_LOOP|START|BACKGROUND)'
```

`KDOCKW_PERF_EVENT_LOOP` now includes:

- `frames`, `framesOver25ms`, `maxFrameIntervalMs`
- `backgroundApplies`
- `backgroundEffectUpdates`
- `backgroundColorReads`
- `popupColorReads`

The useful comparison is between first/middle/last icon intervals and between
the first center entry and later entries. Frame p50/p95/p99 must be calculated
from the raw frame timestamps or Qt Quick Profiler; the log exposes only the
existing coarse frame/event-loop counters and must not be presented as a full
percentile profile.

The candidate does not add fake FPS limits, remove blur/Acrylic, or weaken
magnification to obtain performance.

## Automated verification

- Production Release CTest: **335/335 PASS**
  - Log: `.agent-work/sessions/v080-beta4-appearance/ctest-prod-perf-final2.log`
- Diagnostic Release CTest: **342 tests, 0 failed, 1 opt-in skip**
  - Log: `.agent-work/sessions/v080-beta4-appearance/ctest-diag-perf-final2.log`
- QML `tst_dock_main`: **PASS** after adding the single-background-layer
  check.
- Background/dockview unit tests: PASS.
- The offscreen backend does not render the Acrylic shader; no offscreen test
  is treated as proof of real animation smoothness.
- `msgfmt`, docs SEO, `git diff --check`: PASS.
- `clang-format`: NOT VERIFIED (executable unavailable).

## Candidate

- Version: `0.8.0-dev`
- Binary:
  `/home/stout/Documents/vibecoding/kdockw/build/v080-diagnostic-release/stage/bin/kdockw`
- GNU Build ID: `791f563c28bcf11c1661cc83a2f9e9ca38e86db1`
- SHA-256:
  `5ac98418d6f4914c8bf462b87a0b5e27bf46416cc86e57bd40a558ef3ccfc25a`
- Profile: `diagnostics/v080-dev/profiles/appearance-polish-review`
- Production config: 6502 bytes, SHA-256
  `3b439f14a38d788600163e52b7c71b66927679b30a8c24e723c2fe6a3577ffc1`
- Profile matches production; `--refresh-config` remains part of the launch
  command.
- Installed beta.3 is running under `kdockw-v080-restored.service`; no
  diagnostic candidate is active.
- The agent did not launch the candidate.
- Preflight after the final build: **PASS**.
- This performance candidate was superseded by the MEDIA-01 candidate and
  verification; see `docs/qa/v080-beta4-media-anti-flicker-2026-12-08.md`.

## Remaining NOT VERIFIED

- Real GPU FPS, frame-time percentiles, missed frames and CPU usage.
- Exact compositor blur/contrast and the final AP-06 visual appearance.
- Whether PERF-01/PERF-02 are fully resolved by the cache/signal fix; owner
  visual acceptance is required.
- Exact pixel equality of the composited Panel Inherit popup and dock.
