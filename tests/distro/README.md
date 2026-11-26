# KDockW distro E2E tests (Tier 3)

Tier 2 (`tests/appium/`) runs the AT-SPI E2E suite against kdockw built from
source on Fedora. Tier 3 runs **the same suite** against kdockw **installed from
its distro package** on each required release representative by default, with that distribution's
own KWin, Qt, KDE Frameworks, Kirigami and PipeWire. It catches what Tier 2
cannot:

* packaging bugs: missing or misnamed runtime dependencies (`Requires` in
  `packaging/obs/kdockw.spec`, `Depends` in `packaging/obs/debian.control`) or
  wrong install paths. Weak `Recommends` dependencies are intentionally not
  installed by Tier 3, so the optional `libunity` browser bridge is not a CI
  requirement;
* behaviour that differs with the Qt/KF/Kirigami/KWin versions a distro ships.

Everything runs in one unprivileged container per target, exactly like Tier 2:
no VM, no `--privileged`, no KVM.

## Running

```sh
tests/distro/run-distro-e2e.sh fedora-45                    # required Fedora target
tests/distro/run-distro-e2e.sh debian-13 test_smoke.py -x   # any pytest arguments
tests/distro/run-distro-e2e.sh opensuse-tumbleweed --shell  # explicit compatibility run
```

Host requirements are Tier 2's (Docker with buildx, optionally `/dev/dri`;
see `tests/appium/README.md`), plus GNU tar. In practice that means a Linux
Docker host: Tier 3 needs a DRM render node for capture tests, and on host
kernels >= 6.15 that node must be a platform-bus vgem (see the next
paragraph). On macOS there is no usable path: OrbStack's Linux kernel has no
DRM driver at all, so `/dev/dri` never appears in the container and the
capture tests cannot run — use a Lima VM with vgem instead (the setup in
`tests/appium/README.md`'s macOS section; it is what was used to develop
and verify this tier).

Results, JUnit XML and logs go to
`tests/appium/artifacts-distro-<target>/`. The script exits with pytest's
status.

### Selected monitor reproduction

Run the installed-package multi-output cases on both required targets:

```sh
for TARGET in fedora-45 ubuntu-26.04; do
    KDOCKW_E2E_OUTPUT_COUNT=2 \
    KDOCKW_E2E_ARTIFACTS=tests/appium/artifacts-distro-$TARGET-2out \
        tests/distro/run-distro-e2e.sh "$TARGET" -m outputs -rs \
        --deselect test_06_settings.py::test_set012_selected_subset_preserves_docks_and_routes_shortcuts
    KDOCKW_E2E_OUTPUT_COUNT=3 \
    KDOCKW_E2E_ARTIFACTS=tests/appium/artifacts-distro-$TARGET-3out \
        tests/distro/run-distro-e2e.sh "$TARGET" \
        test_06_settings.py::test_set012_selected_subset_preserves_docks_and_routes_shortcuts -rs
done
```

The two-output leg runs SET-008, SET-012's native switch,
fallback-warning, disconnected-row removal, persistence, and Settings-lock
checks, the SET-013 shared click-policy persistence case, and the VIS-008
follow-active-screen preview-hold cases. It explicitly deselects the
three-output node. The three-output leg runs SET-012's primary-excluding
subset, retained dock/preview surfaces, and shortcut-routing checks.

These commands build/install the target package as needed. To reuse an
image already built for that target, add `KDOCKW_DISTRO_SKIP_IMAGE_BUILD=1`
to each invocation, as CI does. Each leg has its own directory and
`junit.xml` at
`tests/appium/artifacts-distro-<target>-2out/junit.xml` or
`tests/appium/artifacts-distro-<target>-3out/junit.xml`; later runs clear
only their chosen artifact directory.


On a host kernel >= 6.15 load vgem with `sudo tests/appium/setup-vgem.sh`,
not `modprobe vgem` (after `rmmod vgem` if it is already loaded). Since 6.15
the kernel registers vgem on the faux bus; the targets with KWin < 6.5
(`debian-13`, `ubuntu-25.04`, `ubuntu-25.10`, `opensuse-leap-16.0`) only use
a platform-bus vgem (their libdrm < 2.4.126 cannot enumerate faux devices,
and KWin < 6.5 opens a faux vgem's render node, where dumb buffers fail).
Without it they composite with QPainter: no screenshots, no PipeWire
thumbnails. `setup-vgem.sh` builds vgem out-of-tree as the platform device it
was before 6.15, as the CI job does.

What it does (each phase prints `[distro] <phase>: <seconds>s`):

1. **Runtime container** (in the background). The target's runtime image
   (see [Images](#images)) is taken from the local tag, else pulled from
   `ghcr.io/thicking/kdockw-ci`, else built locally with
   `tests/distro/build-ci-image.sh`. A container of it starts and, on the
   rolling targets, is fully upgraded (`packages.sh upgrade`) while the
   package builds.
2. **Package.** `tests/distro/build-package.sh <target>` packs the current
   worktree as `kdockw-<version>.tar.gz` and builds it in a container of the
   target's builder image (same local → ghcr → local-build order) with the
   repo's own packaging (`packaging/obs/kdockw.spec`, `packaging/obs/debian.*`;
   helpers in `pkg/`): rolling targets are fully
   upgraded first, build dependencies that a newer `packaging/` adds are
   installed (the check is offline: rpm database and `dpkg-checkbuilddeps`),
   and the compilers run behind ccache
   (`KDOCKW_CCACHE_DIR`, default `tests/distro/.cache/ccache/<target>/`).
   The package is cached in `tests/distro/.cache/packages/<target>/`; it is
   rebuilt only when missing or with `KDOCKW_DISTRO_REBUILD_PACKAGE=1`, so
   **rebuild after changing `src/` or `packaging/`**.
3. **Install.** The package is copied into the runtime container and
   installed through the distro's package manager (`dnf`, `zypper`,
   `apt-get`), so dependency resolution is part of the test;
   the container is committed as `kdockw-e2e-distro:<target>`. Nothing of
   kdockw is built from source in it. While the package built, `packages.sh
   depfetch` already downloaded the deps the packaging declares (into the
   package-manager cache, installing nothing), so the install mostly runs
   the transaction.
4. **Suite.** `tests/appium/run-e2e.sh` with `KDOCKW_E2E_IMAGE`,
   `KDOCKW_E2E_SKIP_BUILD=1` and `KDOCKW_E2E_BINARY=/usr/bin/kdockw`: the
   session setup is Tier 2's `entrypoint.sh`, minus the source sync and
   kdockw build. `KDOCKW_E2E_DISTRO=<target>` is exported to the tests, and
   KWin runs with its Wayland permission checks on
   (`KWIN_WAYLAND_NO_PERMISSION_CHECKS=0`, made overridable by
   `tests/appium/tools/run-permission-checks.patch`): the installed
   `com.thicking.kdockw.desktop` must declare the privileged interfaces kdockw
   binds (`X-KDE-Wayland-Interfaces`), as in a real session. That
   declaration also makes kdockw privileged for xdg-activation; on KWin < 6.5
   without it kdockw cannot raise its own Settings window from the dock.
   Tier 2 keeps the checks off: a kdockw built from source has no installed
   desktop file. With `KDOCKW_E2E_SHARDS=N` (N > 1) the script instead starts
   N `run-e2e.sh` containers concurrently: shard `i` (0-based) gets
   `KDOCKW_E2E_SHARD=i/N` (the suite deselects all but every N-th collected
   test), writes to `artifacts-distro-<target>/shard-<i>/`, and is prefixed
   `[shard i]` in the log; the script fails if any shard fails, after all
   shards finish. Each shard is a full session — own container, KWin,
   D-Bus session and WebDriver — so N is bounded by host CPU/RAM, and the
   llvmpipe compositors contend for CPU.

Without access to ghcr.io (offline, no login, fork) or on an arm64 host
(only amd64 images are published) every image is built locally from the
same Dockerfile; the result is the same, only slower the first time.

Environment:

| Variable | Effect |
| --- | --- |
| `KDOCKW_DISTRO_REBUILD_PACKAGE=1` | rebuild the package even if one is cached |
| `KDOCKW_DISTRO_SKIP_IMAGE_BUILD=1` | reuse the existing `kdockw-e2e-distro:<target>` image: no runtime container, no package install |
| `KDOCKW_CCACHE_DIR` | host ccache directory of the package build (default `tests/distro/.cache/ccache/<target>`); `CCACHE_MAXSIZE` (default 500M) is passed through |
| `KDOCKW_CI_REGISTRY` | image repository (default `ghcr.io/thicking/kdockw-ci`) |
| `KDOCKW_E2E_ARTIFACTS` | artifacts directory (default `tests/appium/artifacts-distro-<target>`) |
| `KDOCKW_E2E_PLATFORM` | container platform; defaults to `linux/amd64` for `opensuse-slowroll` |
| `KDOCKW_E2E_SHARDS` | number of concurrent suite shards (default 1 = one `run-e2e.sh`); with N > 1, `LP_NUM_THREADS` defaults to CPUs / N so the shards' llvmpipe renderers do not oversubscribe the CPUs |
| other `KDOCKW_E2E_*` | as in `tests/appium/run-e2e.sh` (screen size, output count, docker args) |

## Images

One package, `ghcr.io/thicking/kdockw-ci`, holds every prebuilt CI image.
`tests/distro/image-ref.sh <kind> [<target>]` prints a reference;
`tests/distro/build-ci-image.sh [--pull] <kind> [<target>]` builds it
locally under that reference (with `--pull`: local tag, else pull, else
build).

| Reference | Content | Hashed inputs |
| --- | --- | --- |
| `runtime-<target>-<hash>` | `image/Dockerfile --target runtime`: base image, `kwin_wayland` (file capabilities dropped, as in Tier 2), PipeWire + WirePlumber, AT-SPI, the suite's python modules, kwrite/kfind fixtures, Breeze icons/style and fonts, `XDG_MENU_PREFIX=plasma-`; KDE's selenium-webdriver-at-spi (same pinned commit and `tests/appium/tools/*.patch`) and `kdockw-test-window`, both built on the same distro | `image/Dockerfile`, `image/packages.sh`, `image/<family>.sh`, every file under `tests/appium/tools/` (patches and `kdockw-test-window/`), target id, family and base image with its digest |
| `builder-<target>-<hash>` | `image/Dockerfile --target builder`: base image, packaging toolchain (`rpm-build`, `devscripts`/`equivs`, `base-devel`), ccache, and kdockw's build dependencies from `packaging/` at image build time | same as runtime (one hash per target) |
| `ctest-fedora-43-<hash>` | `tests/appium/Dockerfile --target ctest-image` (Build & tests) | `tests/appium/Dockerfile` |
| `vgem-<kernel release>-<hash>` | `FROM scratch` with `/vgem.ko` built by `tests/appium/setup-vgem.sh` for that runner kernel | `tests/appium/setup-vgem.sh` |

Every job pulls a builder and a runtime image, so their size is on the
critical path. Installs run without weak dependencies/recommends and
without docs in every family (Fedora's `dnf builddep` included). The
publisher pushes zstd-compressed layers (`KDOCKW_CI_PUSH=1` in
`build-ci-image.sh`, docker-container buildx builder), which are smaller
and decompress faster than gzip. A local `--load` build is unaffected.

`<hash>` is the first 12 hex digits of a sha256 over those files' paths and
contents plus the listed build arguments, so a change to any input yields a
new tag, which is missing from the registry until the publisher pushes it:
the job then builds that image itself. Package names per family live in
`image/fedora.sh`, `image/suse.sh`, and `image/debian.sh`,
one file per family so a change to one family leaves the others' images
(and tags) alone.

What deliberately stays out of the images:

* **kdockw and its runtime dependencies stay out of the runtime image.** The
  runtime list is Tier 2's minus kdockw's build and runtime dependencies;
  installing the package at job time through the package manager is what
  proves that `Requires`/`Depends`/`depends` pull in everything kdockw
  needs. Baking them in would hide a missing dependency.
* **`packaging/` is not a hash input of the builder.** The builder carries
  the build dependencies as of its build; at job time `packages.sh
  builddeps` checks them offline and installs only what a newer
  `packaging/` adds, and `rpmbuild`/`dpkg-buildpackage` re-check
  them (with versions) before building. A packaging change therefore never
  waits for an image rebuild, and never builds against stale deps.
* **Runtime and builder of a target share one hash**, so they are always
  published, missing or rebuilt together: a package is never built on a
  builder whose distro snapshot differs from the runtime it is installed
  into.

Freshness: the hash does not change when a distro's repositories move on.
`.github/workflows/ci-images.yml` rebuilds and re-pushes the required release
images on its schedule. Compatibility images are built only when explicitly
requested; they are not part of the automatic release-image matrix. Rolling
compatibility targets receive a full job-time upgrade when manually run because
their repositories can move independently. Stable required targets use the
pinned builder/runtime snapshot, with package managers resolving and installing
declared dependencies during the E2E run.

Dependency download happens off the critical path. Right after the runtime
upgrade, `packages.sh depfetch` downloads the packaging's declared runtime
deps into the package-manager cache (`dnf --downloadonly`+`keepcache`,
`zypper --download-only`+`keeppackages`, `apt-get --download-only`), which the
`kdockw` install then consumes. A metadata snapshot
at most a day old is equally valid evidence: the install still runs the
package manager's full dependency resolution and transaction; only the
downloads were warmed. If the snapshot has moved past what the cache holds,
the install retries once after refreshing its metadata.

Debug packages stay on. `rpmbuild` still produces debuginfo/debugsource,
and `dpkg-buildpackage` the dbgsym package,
although CI installs only the binary package: splitting the debug info is
the step that strips the shipped binary and adds its `.gnu_debuglink`
(Fedora also its `.gnu_debugdata`), so turning it off would test a
different binary. Only the rpm payload compression is lowered
(`_binary_payload w3.zstdio`, `pkg/rpm-build.sh`): it changes how the files
are compressed inside the `.rpm`, not the installed files or the dependency
metadata.

On Fedora the ccache hits are all preprocessed, not direct: Fedora's
`optflags` pass `-Wp,-U_FORTIFY_SOURCE,-D_FORTIFY_SOURCE=3` (a single
`-Wp,` argument), and ccache disables direct mode for it. The flag form is
a deliberate upstream choice (redhat-rpm-config) so our spec does not
override it; the preprocessed hits still skip the compiler entirely, so the
build is fast.

## Targets

The required GitHub release gate is the IDs in
`tests/distro/release-targets.txt` (Debian 13 and Ubuntu 26.04 for v0.5.0).
Fedora 45 remains a manual experimental target while Qt 6.11 compatibility is
unconfirmed. Package details, including digest-pinned base images, are
resolved from `targets.tsv`:

| Required release target | Family | Base image |
| --- | --- | --- |
| `debian-13` | Debian stable | `debian:13-slim` |
| `ubuntu-26.04` | Ubuntu LTS | `ubuntu:26.04` |
| `fedora-45` | Fedora 45 experimental, manual only | `fedora:45` |

Additional compatibility rows remain in `tests/distro/targets.tsv` for
explicit manual runs. They are not selected by `targets=all`, scheduled image
builds, the release gate, or future release assets. The current manual rows
are:

| Target | Family | Base image | Platforms |
| --- | --- | --- | --- |
| `fedora-42` | fedora | `fedora:42` | amd64, arm64 |
| `fedora-43` | fedora | `fedora:43` | amd64, arm64 |
| `fedora-44` | fedora | `fedora:44` | amd64, arm64 |
| `fedora-rawhide` | fedora | `fedora:rawhide` | amd64, arm64 |
| `opensuse-tumbleweed` | suse | `opensuse/tumbleweed` | amd64, arm64 |
| `opensuse-slowroll` | suse | `opensuse/tumbleweed` switched to the Slowroll repositories | amd64 |
| `opensuse-leap-16.0` | suse | `opensuse/leap:16.0` | amd64, arm64 |
| `debian-13` | debian | `debian:13-slim` | amd64, arm64 |
| `ubuntu-25.04` | debian | `ubuntu:25.04` | amd64, arm64 |
| `ubuntu-25.10` | debian | `ubuntu:25.10` | amd64, arm64 |

`opensuse-slowroll` publishes amd64 packages only; on an arm64 host it needs
amd64 emulation (qemu-user binfmt) and is otherwise CI-only.

`release-targets.txt` selects packages for GitHub releases. The fifth column
of `targets.tsv` is a legacy package identifier and does not select or contact
an external repository. The release watcher tracks new Debian stable and
Ubuntu LTS representatives; add a package row, lock its image digest, validate
it, then update `release-targets.txt` and the README. Re-enable Fedora as a
release target only after owner approval and a green full Distro E2E run.

The pass criterion per target is Tier 2's result for the same suite. A
difference that only one distro shows is root-caused: harness or image
problems are fixed here; a genuine kdockw or packaging bug on that distro is
reported and only then pinned with a `xfail(strict=True)` conditioned on
`KDOCKW_E2E_DISTRO`.

## CI

`.github/workflows/distro-e2e.yml` runs each required target as its own job on a
GitHub-hosted `ubuntu-latest` (amd64) runner. `targets=all` reads
`release-targets.txt`; explicit manual dispatch can select any compatibility
ID from `targets.tsv`. It triggers on pull requests touching
the product (`src/`, `packaging/`, `CMakeLists.txt`, `LICENSES/`), the
harness (`tests/distro/`, `tests/appium/` except its Dockerfile and
CMakeLists.txt; not Markdown) or the workflow, weekly on a schedule for the
required targets, and on demand (`workflow_dispatch`, optional `targets` input,
default `all`). The release procedure dispatches it against the candidate
commit and waits for every required target before tagging. A newer push to a pull request
cancels its running jobs; `fail-fast` is off, so one distro's failure does
not hide another's.

Each job logs in to ghcr.io with the job's `GITHUB_TOKEN` (`packages:
read`) and loads the platform-bus vgem (see Running): the module comes from
the `vgem-<kernel release>-<hash>` image when the publisher has built one
for the runner's kernel, else `tests/appium/setup-vgem.sh` installs the
headers and builds it. The job restores the target's ccache
(`KDOCKW_CCACHE_DIR`, keyed on the builder reference; saved only by
default-branch runs, which is where Actions caches are shared with every
pull request). It then runs `tests/distro/run-distro-e2e.sh <target> -rs`
with `KDOCKW_E2E_SHARDS=2`: two concurrent `kwin_wayland --virtual` sessions
compositing with OpenGL through llvmpipe on the vgem device, each running
every second collected test on each required target; the older compatibility
targets are available only through explicit manual selection. A previously
observed Ubuntu preview flake was a PipeWire/KWin untyped-buffer race that
`tests/appium/kdockw_e2e/preview.py` now renegotiates once. The job adds a
JUnit summary of every `junit.xml` (one per shard) to the step summary (a
skip caused by QPainter compositing or a missing render node fails it) and
uploads `tests/appium/artifacts-distro-<target>/` as
`distro-e2e-<target>`.

`.github/workflows/ci-images.yml` is the only workflow with `packages:
write`. It builds the required release images by default, pushes them, and
seeds each required target's ccache. Explicit compatibility targets can be
requested manually.
Pull requests never push; a pull request that changes an image input builds
the new image in its own jobs.

Back in `distro-e2e.yml`, the `fedora-45` and `ubuntu-26.04` jobs then run
the two- and three-output legs from
[Selected monitor reproduction](#selected-monitor-reproduction), adding
`KDOCKW_DISTRO_SKIP_IMAGE_BUILD=1` to reuse each job's installed package
image. These legs are unsharded and have separate JUnit summaries and
artifacts:

| Target | Outputs | JUnit report | Artifact |
|---|---|---|---|
| `fedora-45` | 2 | `tests/appium/artifacts-distro-fedora-45-2out/junit.xml` | `distro-e2e-fedora-45-2out` |
| `fedora-45` | 3 | `tests/appium/artifacts-distro-fedora-45-3out/junit.xml` | `distro-e2e-fedora-45-3out` |
| `ubuntu-26.04` | 2 | `tests/appium/artifacts-distro-ubuntu-26.04-2out/junit.xml` | `distro-e2e-ubuntu-26.04-2out` |
| `ubuntu-26.04` | 3 | `tests/appium/artifacts-distro-ubuntu-26.04-3out/junit.xml` | `distro-e2e-ubuntu-26.04-3out` |

The main one-output run intentionally skips SET-008's two-output cases,
SET-012's two- and three-output cases, and the SET-013 and VIS-008
two-output cases: they require a different output count. The matching
two- and three-output legs cover those cases.
All cases collected for the matching output count are expected to pass;
no KDockW bug is pinned with an xfail.
Differences in distro libraries are handled in the harness rather than
in expectations: Qt's AT-SPI roles and extents (`PAGE_ROLE` and
`painted_rect()` in `tests/appium/kdockw_e2e/kdockw.py`, keyed on runtime
`env.QT_VERSION`).

Per-phase wall time of a job when the images are published and the ccache
is warm (4-vCPU runner; the runtime phases overlap the package phases):

| Phase | Stable target | Rolling target |
| --- | --- | --- |
| `builder-image` (pull) | ~20–40 s | ~20–40 s |
| `builder-upgrade` | 0 s | ~10–60 s (one day of updates) |
| `build-deps` (offline check) | ~1 s | ~1 s |
| `package-build` (ccache hits + packaging) | ~20–40 s | ~20–40 s, more after a toolchain update |
| `runtime-image` + `runtime-upgrade` + `dep-fetch` (background) | ~40–90 s | ~40–120 s |
| `package-install` (deps prefetched; txn only) | ~20–35 s | ~20–35 s |
| `image-commit` | ~5–15 s | ~5–15 s |
| `suite` (2 shards) | ~260–330 s | ~260–330 s |

A pull request that changes an image input pays the local image build
instead of the pull (a few minutes, like before the images were published).

## Cleanup

The script leaves the package and ccache caches (`tests/distro/.cache/`),
the image `kdockw-e2e-distro:<target>`, the runtime and builder images
(`ghcr.io/thicking/kdockw-ci:*`), their base images and BuildKit's layer
cache. Remove them with:

```sh
rm -rf tests/distro/.cache
docker image rm kdockw-e2e-distro:<target>
docker image rm $(docker image ls -q ghcr.io/thicking/kdockw-ci)
docker builder prune
```
