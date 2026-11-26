# KDockW — optional libunity browser progress bridge

Date: 2026-11-26
Status: manual verification complete; Downloads Stack implementation not started.

## Finding

Yandex Browser did not expose download progress to the dock even though KDockW's
Unity LauncherEntry path already worked for other sources. Installing the distro
`libunity` runtime library and fully restarting the browser enabled the browser's
LauncherEntry updates.

This is a runtime integration dependency of the browser, not a KDockW link
dependency. KDockW continues to work without it. KDE Discover and Dolphin use
native KDE progress sources and do not need it.

## Manual verification

Owner results:

- **KDE Discover** — update progress works.
- **Dolphin** — copy progress works.
- **Yandex Browser** — download progress works after installing `libunity9` and
  fully restarting the browser.

No other Chromium-based browser was tested. Do not describe this as confirmed
support for Chromium browsers in general.

## Package availability

Verified against the package repositories of the required release targets on
2026-11-26:

| Target | Package | Available version |
| --- | --- | --- |
| Debian 13 | `libunity9` | `7.1.4+19.04.20190319-6.1+b1` |
| Ubuntu 26.04 LTS | `libunity9` | `7.1.4+19.04.20190319-6.1ubuntu1` |
| Fedora 45 | `libunity` | `7.1.4-47.20190319.fc45` |

The checks used the existing required-target container images and repository
metadata; no package was installed for this verification.

## Packaging

- Debian/Ubuntu: `Recommends: libunity9` in
  `packaging/obs/debian.control`.
- Fedora: `Recommends: libunity` in the Fedora branch of
  `packaging/obs/kdockw.spec`.
- The library is not a hard dependency and is not linked by KDockW.
- CPack is not used by this repository; packages are produced from the OBS
  Debian/RPM metadata and the Distro E2E package builders.
- Tier 3 installs with `apt --no-install-recommends` and
  `dnf --setopt=install_weak_deps=False`, so the optional library is
  intentionally not installed there. Package installation and E2E do not
  depend on it.

## Manual installation

```bash
# Debian 13 / Ubuntu 26.04 LTS
sudo apt install libunity9

# Fedora 45
sudo dnf install libunity
```

Fully quit and restart the browser after installation. If the package manager
was run with weak dependencies disabled, install the library explicitly with
the commands above.

## Documentation updates

- English and Russian README installation sections.
- Website installation note.
- KDE notification/progress reference.
- `CHANGELOG.md` under `[Unreleased]`.
- Obsidian Downloads Stack task card and current-state notes.

## Scope and limitations

- Downloads Stack requirements and implementation are **not started**; this
  change only records the browser progress prerequisite.
- Only Yandex Browser was manually verified.
- Other browsers may use different progress paths and remain unconfirmed.
- A browser restart is required; installing the library while the browser is
  running is not sufficient.
- No KDockW linking, ABI, or D-Bus protocol change was made.
- No package build, Distro E2E, push, merge, tag, or release was performed for
  this documentation/dependency change.
