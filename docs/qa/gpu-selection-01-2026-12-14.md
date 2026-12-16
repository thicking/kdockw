# GPU-SELECTION-01 — built-in GPU selection for the dock

Status: **Accepted — owner acceptance 13/13 PASS; exact-SHA CI passed on `cb259b1`**
Date: 2026-12-14
Branch: `fix/v080-stable-blockers` (commits `336c585`, `a4b2802`, `88b6ed3`, `9b091c3`, harness repair `c62af39`, verification head `cb259b1`)
Related: PERF-IDLE-01, NVIDIA PRIME troubleshooting, HOVER-FREEZE-01 (separate Accepted/Done task)

## Why this exists

PERF-IDLE-01 isolated the first-interaction stall to an NVIDIA RTD3 resume
inside the dock's first OpenGL frame. The dock inherited the login session's
PRIME/offload variables and rendered on the discrete GPU while the compositor
rendered on Intel. The supported fix is a first-class dock GPU choice, applied
before Qt graphics initialization, instead of a per-user shell override or a
wrapper script. The owner approved this as the exception to the v0.8.0 feature
freeze.

## Behavior

Settings → **Graphics & Performance** → **Dock renderer** offers four modes:

| Mode | Behavior |
| --- | --- |
| Automatic (default) | Prefers a usable integrated GPU. Uses the discrete GPU only when no integrated GPU exists. Ambiguous or unreadable topology keeps the Plasma session's own choice. |
| Integrated | Selects the best integrated GPU; if none is usable, keeps the session selection and says so. |
| Discrete | Selects the best discrete GPU; if none is usable, keeps the session selection and says so. Shows a power/noise/idle-wake warning. |
| System Default | Changes nothing; the dock uses the GPU chosen by the Plasma session. |

- The page shows the mode selected at startup, the device selected at startup
  (real `pci.ids` names), the **active renderer** reported by the running
  graphics context, the detected processors, and a restart notice.
- A mode is applied only on the next KDockW start. Unavailable modes are
  disabled in the UI, and the page explains a fallback to the system choice.
- Window Preview / “Compatibility mode (CPU)” is independent: changing the dock
  GPU does not change preview capture, and the page states this explicitly.
- Existing `kdockwrc` files without `[Graphics]` remain valid and get Automatic
  as a pure default; KDockW does not mass-rewrite `DockEntries`,
  `PinnedLaunchers`, widgets, order or appearance. The new key is autosaved only
  when the user changes the setting.

## How it is applied

- `src/platform/gpuseselection.*` reads `/sys/class/drm` (cards, render nodes,
  `boot_vga`, connected connectors, driver), PCI ids and `pci.ids`. It only
  reads sysfs metadata; it never opens GPU device nodes, so detection cannot
  wake a runtime-suspended dGPU. No D-Bus, switcheroo or new dependency is used
  before `QApplication`.
- `planGpuSelection()` is pure. Integrated (or non-NVIDIA discrete) selection
  sets `DRI_PRIME=pci-<bdf>` and removes the NVIDIA offload variables; NVIDIA
  selection sets `__NV_PRIME_RENDER_OFFLOAD=1`,
  `__GLX_VENDOR_LIBRARY_NAME=nvidia`, `__VK_LAYER_NV_optimus=NVIDIA_only` and
  removes `DRI_PRIME`. Mesa's `DRI_PRIME` is never used for an NVIDIA device,
  because it resolves to `llvmpipe` (verified with the EGL probe).
- `src/main.cpp` applies the plan before `QApplication` is constructed, so every
  launch path is covered by one mechanism: XDG autostart, desktop entry, menu,
  terminal, restart, diagnostic and restore launchers, package install/update.
  Options: `--gpu-preference` / `--gpu` (`automatic|integrated|discrete|system`)
  and the `KDOCKW_GPU_PREFERENCE` escape hatch.
- KDockW never exports the override to the Plasma session or the systemd user
  manager. `applicationLaunchEnvironment()` and a scoped
  `GpuEnvironmentGuard` around `KIO::ApplicationLauncherJob::start()` restore
  the user's original values for applications started from the dock.
- If the selected GPU is missing or the topology is unreliable, the dock still
  starts with the session selection; it never refuses to launch because of GPU
  detection.

## Diagnostic verification

The candidate used for the mode table below: version `0.8.0-dev`, GNU Build
ID `ec52f46a60339c35b1b7a4a333ce6a54923c699a`, SHA-256
`fc7b26a6a7f213b024c5549a552183cd9027e325ab6798e15874caa7df12cca5`.
After the settings-page wording was corrected (QML text only), both
configurations were rebuilt; the final candidate is GNU Build ID
`7928bde475be2376d983686657603632addc6565`, SHA-256
`7c897e7606e0860752bbee01b1617b36cef73e084f829f64924078f1ef337e2c`.
It produced the final screenshot and the same `requested=automatic
effective=integrated` startup line; the GPU-selection code did not change
between these builds.
Isolated profile `gpu-selection-review`, copied from the production
`kdockwrc` by the diagnostic launcher. Production configuration was backed up
and restored: `kdockwrc` SHA-256
`15f5bd13c94e02d74e3a6eb99341fac9945b6dbe3b4a1815b4872cfb00449817`,
identical to
`diagnostics/v080-dev/backups/kdockwrc.production.gpu-selection-review`.
Production `/usr/bin/kdockw` (GNU Build ID
`cf99f0a3be20e2cc7c0bda48bde06d36ba9f02a9`) is running again on the original
configuration, and the production config still has no `[Graphics]` group.

The test session environment contained `DRI_PRIME=1`, `__NV_PRIME_RENDER_OFFLOAD=1`,
`__GLX_VENDOR_LIBRARY_NAME=nvidia` and `__VK_LAYER_NV_optimus=NVIDIA_only`.

All four runs below used the `ec52f46a…` candidate. The final `7928bde4…`
build was verified for Automatic through the final screenshot and its startup
log line.

| Run | Config | Startup log | Device file descriptors | Settings page renderer |
| --- | --- | --- | --- | --- |
| Automatic | no `[Graphics]` key | `requested=automatic effective=integrated device=card1 Intel ... Iris Xe` | only `/dev/dri/renderD128`, zero NVIDIA fds | `Mesa Intel(R) Iris(R) Xe Graphics (ADL GT2) · OpenGL` |
| Discrete | `GpuPreference=2` | `requested=discrete effective=discrete device=card2 NVIDIA ... RTX 4050` | `/dev/dri/renderD129`, `/dev/nvidia0`, `/dev/nvidiactl` | `NVIDIA GeForce RTX 4050 Laptop GPU/PCIe/SSE2 · OpenGL` |
| System Default | `GpuPreference=3` | `requested=system effective=system device=system` | NVIDIA fds (inherited session env) | session choice; the exact renderer string was not captured |
| Automatic restored | no `[Graphics]` key | same Intel selection as the first run | Intel only | Intel |

Idle CPU with Automatic: `top` over 15 s reported **0.0 %** CPU for the dock
process. The NVIDIA device was `active` during the run because `nvidia-smi`
attributed 175 MiB to Telegram and a ChatGPT GPU process; the candidate dock
held **no** `/dev/nvidia*` descriptor. RTD3 suspend/resume of the dGPU therefore
cannot be attributed to the dock, but an isolated suspend/resume observation was
not possible in this busy session.

Screenshots (settings page opened through the diagnostic-only
`KDOCKW_DIAGNOSTIC_OPEN_SETTINGS` hook because this environment has no pointer
injection):

- `.agent-work/screenshots/gpu-settings-final.png` — final page on the final
  candidate: all four modes, Automatic selected, the corrected discrete-GPU
  description, Intel device and active Intel renderer.
- `.agent-work/screenshots/gpu-settings-active.png` and
  `gpu-settings-active-crop.png` — Automatic, Intel device and active Intel renderer.
- `.agent-work/screenshots/gpu-settings-discrete.png` and
  `gpu-settings-discrete-crop.png` — Discrete, NVIDIA device, discrete warning and
  active NVIDIA renderer.
- Superseded full-screen captures that showed only the desktop were deleted;
  the page captures above are the retained evidence.

## Owner acceptance — 2026-12-14

The owner accepted 13/13 checks in a real Plasma Wayland session: the new
graphics page, Automatic selecting Intel, no first-hover delay after 7, 15 and
30 seconds of idle, smooth magnification, Blur/Acrylic/transparency, Window
Preview for ordinary and NVIDIA-rendered applications, grouped previews, CPU
compatibility mode, Downloads Stack and DnD, and the saved GPU choice surviving
a restart.

## Launch-environment integration — 2026-12-14

`tests/integration/test_gpu_launch_environment.cpp` launches a real child process
through `KIO::ApplicationLauncherJob` with the same `GpuEnvironmentGuard`
placement as `ApplicationCatalog` and `DesktopActions`. It does not need a
compositor or a physical GPU; the topology is synthetic and deterministic.
Four cases pass with 50 assertions:

- the dock applies `DRI_PRIME=pci-0000_00_02_0` and removes the NVIDIA offload
  variables, yet the child sees the session's original `DRI_PRIME=1`,
  `__NV_PRIME_RENDER_OFFLOAD=1`, `__GLX_VENDOR_LIBRARY_NAME=nvidia` and
  `__VK_LAYER_NV_optimus=NVIDIA_only`;
- after `job->start()` returns and the guard leaves scope, the dock process has
  its own override back, so the synchronous KIO spawn is covered;
- `applicationLaunchEnvironment()` (the QProcess path) also exposes the session
  values, not the dock override;
- System Default changes nothing and the child sees the session values;
- an explicit Discrete request on a topology without a discrete GPU falls back
  to the session choice (effective System Default), changes no variables and
  still launches the child;
- real topology on the test machine reports
  `automatic → integrated, card1 Intel Iris Xe`.

The systemd user manager still holds the original `DRI_PRIME=1` and NVIDIA
offload values; KDockW did not export its override. Reading `/proc/<pid>/environ`
of the running dock shows the values captured at exec, not later `setenv()`
changes, so the startup log and the settings-page renderer remain the evidence
for the applied device.

All launch paths were checked as direct binary starts, so the in-process
selection covers them: installed `com.thicking.kdockw.desktop` (`Exec=/usr/bin/kdockw`),
the Plasma systemd autostart unit (`ExecStart=:/usr/bin/kdockw`), the menu and
terminal (`kdockw`), restart, the diagnostic desktop and launcher, and package
install/update. No wrapper or GPU environment export exists in these paths.

## PERF-IDLE-01 re-check

- Automatic selects Intel without any manual environment change, which was the
  missing product behavior in the original investigation.
- The earlier Intel measurement on the same machine was taken with the four
  PRIME/NV variables manually unset for one launch; 10 real hovers after up to
  27.4 s idle showed 0.5–4.9 ms enter→commit and no 672–696 ms RTD3 stall.
  See [perf-idle-01-2026-12-14.md](perf-idle-01-2026-12-14.md).
- **Owner-accepted:** pointer-driven hover after 7, 15 and 30 s of idle, smooth
  magnification, Window Preview for Intel- and NVIDIA-rendered apps, grouped
  previews and CPU compatibility mode.
- **NOT VERIFIED:** an isolated RTD3 suspend/resume measurement of the dGPU.
  Telegram and ChatGPT kept it awake during the automated session; the dock held
  no NVIDIA device descriptor.

## Automated checks

- Unit tests (`tests/unit/test_gpu_selection.cpp`): **10 test cases, 185
  assertions**, covering topology fixtures, integrated and discrete selection,
  NVIDIA versus Mesa environment, unavailable device, ambiguous topology,
  single-GPU, System Default, persistence and migration, sanitized child
  environment, launcher guard restoration.
- QML tests (`tests/qml/tst_graphics_settings.qml`): **10 passed**, covering mode
  availability, restart notice, warning, active renderer, persistence and the
  Window Preview independence text.
- Integration (`tests/integration/test_gpu_launch_environment.cpp`): **4 test
  cases, 50 assertions** with a real `KIO::ApplicationLauncherJob` child, the
  session/child/guard environment checks, System Default and missing-GPU
  fallback described above.
- Production full CTest after a fresh rebuild of the final sources: **363/363
  passed**, 0 failed (542.32 s), including `qml_tst_graphics_settings`,
  `kdockw_gpu_launch_environment` and the settings lifecycle integration test.
- Diagnostic full CTest after the same rebuild: **370 tests, 369 passed, 1
  skipped** (`kdockw_wayland_launch_environment`, an opt-in test that requires
  `KDOCKW_WAYLAND_INTEGRATION=1`), 0 failed (547.59 s).
- The first exact-SHA CI run on `9b091c3` exposed two harness gaps that local
  runs had not reported: the shared QML harness did not register `DockGraphics`,
  and the launcher-guard unit test assumed the host session exported NVIDIA
  variables. Both were repaired in `c62af39`, which also added the Graphics &
  Performance page to the E2E sidebar list. The guard test now also passes with
  `DRI_PRIME` and all three NVIDIA variables removed, and the settings pages
  test passes with `QML_DISABLE_DISK_CACHE=1`.

## Exact-SHA CI and candidate package

Verification commit: `cb259b1d45cfaa05275f30ab0c3e5304f241e6ed` on
`fix/v080-stable-blockers`. It contains the runtime code from `88b6ed3` and
`a4b2802` plus the harness repair `c62af39`; `cb259b1` itself only corrects the
CHANGELOG wording.

- Build & tests run [49264104619](https://github.com/thicking/kdockw/actions/runs/49264104619):
  success. CTest **363/363 passed** (237.27 s); the release tooling suite
  passed with one opt-in real-LFS test skipped.
- Distro E2E run [49264109884](https://github.com/thicking/kdockw/actions/runs/49264109884):
  success on Debian 13, Ubuntu 26.04 and Fedora 45. One-output shards: Debian
  222 passed / 21 skipped, Ubuntu 230 / 13, Fedora 230 / 13, zero failures.
  Two-output: Ubuntu and Fedora 12 passed each. Three-output: Ubuntu and Fedora
  1 passed each. Debian runs the one-output configuration only. The skips are
  the documented output-count and environment gates; no forbidden
  QPainter/render-node skip was reported.
- Candidate DEB from the `kdockw-package-ubuntu-26.04` artifact:
  `/home/stout/Downloads/kdockw-0.8.0-stable-candidate-cb259b1-ubuntu-amd64.deb`,
  1 214 364 bytes, SHA-256
  `1ad4c24551e03fef16621f3b2c0a507de5a7e53acc01de1aadf9a6bc5e1ad854`,
  GNU Build ID `9241f167b5985849b7b889bf7eb9a301203be71f`, package
  `0.8.0~beta.4-1` amd64. The manifest commit and SHA-256 match and the
  delivered file is byte-identical to the artifact. The release version bump is
  intentionally not part of this candidate.
- Compatibility on TUXEDO OS 24.04.5: all 47 declared dependencies are
  installed and version-satisfied (Qt 6.10.2, KF 6.24, glibc 2.39). The binary
  needs at most `GLIBC_2.34` and `GLIBCXX_3.4.29`, against host `GLIBCXX_3.4.33`.
  The package was not installed locally.

## Limitations

- Integrated/discrete classification is heuristic: a display-driving
  Mesa-capable device is treated as integrated; NVIDIA is always treated as
  discrete and selected through PRIME offload. Intel + AMD hybrid laptops and
  virtual GPUs are not physically verified.
- Multiple integrated or multiple discrete GPUs without a usable integrated
  preference fall back to the session choice rather than guessing.
- Device names come from `pci.ids`; when it is absent the page and logs show PCI
  ids instead of marketing names.
- The setting changes the dock's own renderer only. Applications started from the
  dock keep the user's original GPU environment.
- Only the tested TUXEDO OS / Intel Iris Xe + NVIDIA RTX 4050 / Wayland system is
  physically verified. Other drivers and compositor combinations need their own
  acceptance.

## Producing and rolling back the candidate

```bash
# Build the diagnostic candidate and start it with an isolated profile
cmake --build build/v080-diagnostic-release -j8
tools/kdockw-v080-dev-start --profile gpu-selection-review --settings-page graphics

# Return to the installed production build and its configuration
tools/kdockw-v080-dev-stop-and-restore
```

The diagnostic launcher refuses to run while production KDockW is active; stop
`kdockw-v080-restored.service` first and restore it afterwards. The production
configuration is backed up before the candidate starts and is never edited by
the diagnostic profile.

## Files

- `src/platform/gpuseselection.{h,cpp}` — topology, policy, environment, guard,
  QML singleton.
- `src/main.cpp` — pre-`QApplication` application, CLI and environment override.
- `src/app/application.*` — `DockGraphics` registration, autosave.
- `src/config/kdockw.kcfg`, `src/config/applicationconfig.h` — `Graphics/GpuPreference`
  and launch-environment sanitization.
- `src/qml/settings/GraphicsPage.qml`, `src/qml/SettingsDialog.qml`,
  `src/qml/qml.qrc` — settings page and navigation.
- `src/po/ru/kdockw.po` — Russian strings.
- `src/shell/dockview.cpp`, `src/models/applicationcatalog.cpp`,
  `src/models/desktopactions.cpp` — renderer observation and GPU-independent
  launch behavior.
- `tests/unit/test_gpu_selection.cpp`, `tests/qml/tst_graphics_settings.qml`,
  mocks and CMake test registration.
