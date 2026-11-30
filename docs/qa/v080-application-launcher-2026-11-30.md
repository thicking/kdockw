# v0.8.0 Application Launcher Improvements — QA

Date: 2026-11-30

Branch: `feat/v080-application-launcher`

Base: `3884195`

Production code HEAD: `51bf206` (popup-window resize controller and unified
popup appearance; test and documentation commits follow)

Worktree: `.agent-work/worktrees/trash-hardening-integration`

## AL-01 — popup-window resize

### Confirmed root cause

The independent audit by Sol reproduced the defect on the exact staged ELF
under a nested KWin 6.6.6 session and traced it to Qt 6.10.2:

1. A press reaches the bottom-right handle.
2. `DragHandler` obtains a passive grab.
3. Movement crosses the drag threshold and the handler obtains an exclusive
   grab.
4. `beginResize()` runs; the first delta is zero.
5. `QQuickPopupWindowPrivate::filterPopupSpecialCases()` temporarily clears
   and restores the exclusive grabber while forwarding the next held move.
6. The handler sees `UngrabExclusive`, becomes inactive, and KDockW calls
   `endResize()` before receiving a nonzero delta.
7. Later held moves never reach the handler; the size stays unchanged until
   release.

This is confirmed by the owner log
`diagnostics/v080-dev/logs/kdockw.log` around lines 62650–62657, Sol's
`native/candidate.log` around lines 1624 and 2404–2424, and the Qt sources:

- `qquickpopupwindow.cpp` (`filterPopupSpecialCases`)
- `qquickpointerhandler.cpp` (grab transitions)

The earlier QML `DragHandler` tests did not expose this because one test only
checked activation and the rest called `beginResize()`/`updateResize()` with
synthetic deltas. They bypassed held pointer movement, popup dismissal and the
actual `QQuickWindow` geometry.

### Implementation

New `src/utils/launcherresizecontroller.{h,cpp}`:

- A QML-instantiated `LauncherResizeController` receives the resize handle
  item, minimum sizes, edge inset, effective work area, dock surface origin and
  current style.
- It watches `QQuickItem::windowChanged`, installs a `QObject::eventFilter` on
  the launcher's native `QQuickWindow`, and removes it when the handle, popup or
  window is destroyed or replaced. `QPointer` protects every window/handle
  reference.
- The filter consumes only a left press inside the handle, held left-button
  moves, and the matching release. Other events go to Qt unchanged.
- The gesture uses the stable parent-surface frame: start top-left is the
  native popup position, pointer samples are
  `popupWindow->position() + event.position()`, and the work area is translated
  by the QML dock-surface origin. The requested rectangle is clamped as a whole
  in that frame.
- Size is `clamp(startSize + delta, effectiveMinimum, workArea)`. The top-left
  is then moved only as far as needed to keep the full rectangle inside the
  work area, so a bottom-dock popup can grow by moving its top edge up.
- The popup is not restarted or re-positioned by smart placement during the
  gesture. QML applies one `requestedWidth`/`requestedHeight` and screen
  origin per controller sample.
- Release finishes the gesture once and persists the last accepted requested
  size for the style captured at press. Release does not recalculate size.
  Hide, close, deactivation, screen/style/window changes and explicit QML
  cancellation end the gesture without saving.
- `[KDOCKW_LAUNCHER_RESIZE]` records press, move, release and cancel phases,
  pointer/delta, requested rectangle and native geometry when
  `KDOCKW_LAUNCHER_TIMING=1`. `[KDOCKW_LAUNCHER_GEOMETRY]` records the QML
  origin and requested size at the application point.

The handle remains 28×28 at the bottom-right corner in every style and every
dock edge, fully inside `contentItem`.

### Native nested-KWin evidence

The integrated staged ELF was opened by a real fake-input click in a nested
KWin 6.6.6 Wayland session, then received one press, three held moves with a
direction reversal, and release. The popup produced these sizes before
release:

| Phase | Actual `QSize` | `xdg_popup.configure` |
| --- | --- | --- |
| press | 900×600 | 8, -535, 900, 600 |
| held move 1 | 936×628 | 8, -556, 936, 628 |
| held move 2 | 972×656 | 8, -584, 972, 656 |
| reversal | 944×634 | 8, -562, 944, 634 |

The last accepted size was 944×634. The popup did not close during the drag,
and the native configure followed the requested width/height. The origin moved
up as height grew and returned down on reversal.

Evidence is retained in
`.agent-work/sessions/application-launcher-resize/native-production/`
(`candidate.log`, `geometry.txt`, `sizes.txt`, `trace.txt`, `popup.png`) and
the Sol audit directory `.agent-work/sessions/application-launcher-resize/`.
The `popup.png` capture shows the live popup over the virtual output; it is
visual context, not a controlled per-opacity compositor measurement.

The integrated binary in this run was GNU Build ID
`7247a02356f3534432d46748e102f209465ea205`, staged SHA-256
`a3a4adfadab900dd81fce105c4bf4db56c4da60686a64d23272b57059af1f39b`.

### Regression test

`test_resize_pointer_drag_changes_native_geometry` in
`tests/qml/tst_application_launcher_popup.qml`:

1. Opens the real `Popup.Window`.
2. Presses the handle.
3. Sends one move through the drag threshold and two more held moves.
4. Asserts the actual `popup.width`/`popup.height` changed before release.
5. Reverses direction and asserts the size decreases.
6. Releases and asserts one final persistence record.

It fails on the old `DragHandler` implementation and passes with the
controller. `test_resize_grows_at_the_bottom_work_area_edge` verifies upward
growth at the bottom edge. `test_resize_handle_is_bottom_right_in_every_style`
covers all three styles; the direct delta tests still cover all four edges,
clamping, reversal and per-style persistence.

## AL-02 — unified popup appearance

### Removed independent Launcher opacity

Removed from active use:

- Settings UI control “Launcher background opacity”.
- `ApplicationLauncherBackgroundOpacity` in `kdockw.kcfg`.
- Generated config property, autosave connection, QML binding and Russian
  translations.
- The old independent-opacity QML tests and mock property.

Old configurations that still contain
`ApplicationLauncherBackgroundOpacity=…` load normally. The key is ignored and
does not change the dock's `BackgroundOpacity`. A unit test writes a legacy
`ApplicationLauncherBackgroundOpacity=0.0` together with dock opacity `0.75`
and verifies that the loaded dock opacity remains `0.75`. The review profile
itself still contains the legacy key `0.9` and is running with unified
appearance.

### One source of truth

Own popup surfaces now use the effective `DockView.backgroundColor` with its
alpha, following the already accepted Window Preview and Downloads Stack rule:

```qml
DockView.backgroundColor.a > 0
    ? DockView.backgroundColor
    : Qt.alpha(Kirigami.Theme.backgroundColor, DockSettings.backgroundOpacity)
```

An opaque RGB copy is used only for foreground/contrast and hover-tint
calculations, so text, icons, thumbnails, labels, buttons and navigation stay
opaque.

Consumers audited:

| Surface | Effective background |
| --- | --- |
| DockView | `DockView.backgroundColor` |
| Application Launcher | `popup.dockSurface` |
| Downloads Stack | `surfaceColor` with dock alpha |
| Folder Stack | `surfaceColor`/`popupCardColor` with dock alpha |
| Overflow Stack | `surfaceColor` with dock alpha |
| Window Preview / thumbnails | existing `surfaceColor`/`panelColor` with dock alpha |

The dock's Background style, resolved color, opacity and theme inheritance are
therefore shared. Context menus inside the Launcher keep opaque content
surfaces for readability; they are menus, not the main popup surface. KWin
blur/contrast is applied to the dock layer-shell surface only; the popup
surfaces inherit color and opacity, not the compositor blur region. This
limitation is recorded rather than silently changing the color.

### Appearance tests

- Launcher: dock alpha 0.25/0.50/0.55/0.60/0.75/0.90/0.95/1.0, live updates
  while open, transparent fallback, all three styles.
- Downloads Stack: 0.25/0.50/0.75/0.95/1.0 and transparent fallback.
- Overflow Stack: 0.25/0.50/0.75/0.95/1.0 and transparent fallback.
- Window Preview card: 0.25/0.50/0.75/0.95/1.0 and transparent fallback.
- Folder Stack: resolved color/alpha matches Window Preview; foreground
  contrast is checked against the opaque RGB base.
- Settings: the independent Launcher opacity control is absent.
- Legacy config: old key is ignored without touching dock opacity.

## Final owner acceptance

The owner completed the final manual acceptance on the accepted candidate:

- Resize in macOS Launchpad: **PASS**.
- Resize in the other two styles: **PASS**.
- Unified popup opacity: **PASS**.
- Background style inheritance: **PASS**.
- Total: **4 PASS, 0 Partial, 0 FAIL, 0 Skipped, 0 Not checked**.

The owner confirmed interactive resize with a physical mouse. This closes the
previous physical-resize NOT VERIFIED item for Application Launcher.

The accepted feature branch was fast-forwarded into
`feat/v0.8.0-adaptive-dock-sizing` at `5722959`; `51bf206` is an ancestor of the
result and no synthetic squash/cherry-pick was used. Stable v0.7.2 was restored
after the candidate run. The integration build passed
Production 310/310 and Diagnostic 317/317; its GNU Build ID is
`e8ae2a071eaea3e8017da7413a221f0f6c239e85`.

## Preserved accepted functionality

The seven earlier accepted scenarios keep their PASS status: per-style size
persistence and reset, smart positioning, compact close, page-counter hiding,
wheel navigation, application icons, settings persistence, Downloads Stack
transparency, Window Preview, and light/dark theme handling. Downloads Stack
and Window Preview were not refactored; their accepted alpha rules are reused.

## Automated verification

- Production CTest: **310/310**; log
  `.agent-work/logs/trash-hardening/ctest-prod-popup-final2.log`.
- Diagnostic CTest: **317/317**; log
  `.agent-work/logs/trash-hardening/ctest-diag-popup-final2.log`.
- `qml_tst_application_launcher_popup`: **32/32**.
- `qml_tst_application_launcher_settings`: **6/6**.
- `qml_tst_overflow_stack`: **7/7**.
- `qml_tst_preview_popup`: **122/122**.
- `qml_tst_downloads_stack`: **29/29**.
- `kdockw_unit_tests '[settings][launcher]'`: 11 assertions in 2 cases.
- Native nested KWin resize: PASS with the sizes above.
- `msgfmt --check --check-format`, `git diff --check`, docs SEO, PM Compass
  (0 critical/0 warning) and Obsidian schema (0 violations) pass.

The CTest count stays at 310/317 because the obsolete opacity-clamp case was
replaced by the legacy-config compatibility case; the new resize/appearance
coverage lives inside existing QML executables. The new launcher controller
type is registered in `Application::run()`, the QML test harness and
`tests/dockqmltypes.h` for the native QML-based integration tests.

## Candidate

- Version: `0.8.0-dev`
- Accepted feature code HEAD: `51bf206`; integration fast-forward: `5722959`
- Integration build GNU Build ID: `e8ae2a071eaea3e8017da7413a221f0f6c239e85`
- GNU Build ID: `7247a02356f3534432d46748e102f209465ea205`
- Staged executable SHA-256:
  `a3a4adfadab900dd81fce105c4bf4db56c4da60686a64d23272b57059af1f39b`
- PID at handoff: `1223143`
- Profile: `application-launcher-review`
- Launcher timing: enabled
- Profile SHA-256 at handoff:
  `91f76f7d0f4e88a928f9375f3d049b90c207ffc562ba69d0fd79c5681324d795`
- Production configuration SHA-256:
  `48d3d333052880d8726e091fe38821f4e070e27bcccba5f6955c8fa0e05d8416`
  (unchanged)

Stop and restore stable v0.7.2:

```bash
tools/kdockw-v080-dev-stop-and-restore
```

## NOT VERIFIED

- Multi-monitor and fractional scaling.
- Light and dark theme visual comparison for the unified popup appearance.
- Compositor-level alpha measurement for every popup; QML alpha and the
  native popup size sequence were measured, not a pixel-level KWin blend.
- Context-menu translucency and KWin blur on popup surfaces (documented
  limitations).
- Production destructive KIO integration.
- Full DEB/RPM package builds.
- `clang-format`.
- Cross-process Dolphin Undo.

No push, merge, rebase, tag, release, Issue #7 closure, stable v0.7.2 change or
production configuration change was made. `branding/kdockw3.png` was not
touched.
