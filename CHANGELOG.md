# KDockW changelog

This file records KDockW's independent project history. The original Krema
releases and their notes are preserved in the
[archived Krema changelog](docs/history/krema-changelog.md). See
[FORK_CHANGES.md](FORK_CHANGES.md) for a behavior-focused summary of changes
carried forward from the Krema-based development period.

## [Unreleased]

## [0.8.1] - 2026-12-25

KDockW 0.8.1 is a maintenance release for KDE Plasma 6 on Wayland. It fixes duplicate task entries and incorrect icons when reordering pinned applications, improves Wayland popup lifecycle handling to mitigate crashes when opening or closing the Application Launcher and Downloads Stack, and improves CI image build reliability.

### Fixed

- Fixed duplicate task entries and incorrect icons when reordering pinned applications. Pinned applications are no longer lost during a reorder.
- Improved Wayland popup lifecycle handling to mitigate crashes when opening or closing the Application Launcher and Downloads Stack. Popups now keep their blur and contrast while open; a complete upstream fix requires KDE Frameworks 6.32 or newer.

### Improved

- Improved CI image build reliability with a verified KDE GitHub mirror fallback when the primary KDE host is unavailable.

## [0.8.0] - 2026-12-16

KDockW 0.8.0 is a stable release for KDE Plasma 6 on Wayland. It adds a built-in graphics processor choice that removes the first-hover delay on hybrid NVIDIA laptops, the Downloads Stack and Trash widgets, adaptive dock sizing with an Overflow Stack, Application Launcher and appearance improvements, update channels and scheduling, and an experimental Plasma panel compatibility mode for Always visible docks.

### Added

- Added a **Graphics processor** choice under Settings → Graphics & Performance. Automatic prefers the integrated GPU, so on a hybrid laptop the dock no longer renders on the discrete GPU and no longer delays the first hover after idle by waking it. Integrated, Discrete and System Default are also available. The page shows the GPU selected at startup and the renderer actually in use, and the change applies after restarting KDockW. Applications started from the dock keep the user's own GPU environment.
- Added the Downloads Stack widget for the XDG Downloads folder: Fan, scrollable Grid and compact Curved layouts, with Cards and Classic Curved appearances, Automatic/Left/Straight/Right bend directions and an independent label side. Folder, thumbnail Stack and Custom icon appearances, sort order settings, full-name tooltips, file opening, drag-out, context menus and reveal-in-file-manager actions are included.
- Added an honest download indicator on dock icons: a progress ring and percentage for confirmed browser downloads, a completion bounce that does not repeat for the same file, and optional libunity browser progress for Yandex Browser after a full browser restart.
- Added a Trash widget with live empty/full icons, file and folder drops, click to open the Trash, Empty Trash with confirmation, Overflow Stack support and magnification.
- Added automatic dock sizing for docks that no longer fit the screen, restoring the chosen size when space is available again, and an Overflow Stack behind a More items (…) button that keeps badges, running indicators, launching and context menus.
- Added Stable and Beta update channels, and automatic update checks that continue while the dock is active, resume after sleep, retry temporary failures and respect GitHub rate limits.
- Added Application Launcher improvements: smart positioning inside the available work area, an optional compact circular close button, support for absolute `Icon=` paths, resizing with per-style remembered sizes and reset, mouse-wheel page navigation, and an option to hide the Launchpad “Page X of Y” text.
- Added new appearance controls: popup opacity and compositor blur for Transparent popups, a custom Acrylic color with the system color picker, and an option to hide the divider between pinned apps and running windows.
- Added an experimental **Plasma Compatibility** reservation mode for Always visible docks. It uses a separate transparent reservation surface so some non-overlapping Plasma panels keep their position; Standard remains the default and unsupported configurations fall back to it.

### Improved

- Unified popup appearance across the Application Launcher, Folder Stack, Downloads Stack, Overflow Stack, Media Player, Window Preview and dock tooltips. Popups follow the dock background style, color and opacity, and Panel Inherit draws the actual Plasma panel background including transparency and tint.
- Magnification at the first and last dock icons and the first pointer entry is smooth again: the dock no longer repeats theme lookups or redundant visual updates while the background grows.
- The Curved Downloads Stack places complete icon-and-label entries on one smooth radial arc with crisp rotated English and Russian labels, fitted to the available screen.
- New widgets start in the app area, between pinned apps and running windows. Their placement changes only in Settings, and widgets can still be reordered within their own area.
- Improved the dock background with a single clean surface and consistent rounded corners.

### Fixed

- Fixed the first-hover stall after idle on hybrid NVIDIA systems by keeping the dock on the integrated GPU by default.
- Fixed dock icons staying magnified when the pointer left the end of the dock row.
- Fixed a dock crash when application icons were loaded while windows appeared quickly; icon loading is now coordinated safely with a bounded cache.
- Fixed a crash when dragging a file out of the Downloads Stack while its popup closed; the drag source stays alive until the drag finishes or is cancelled.
- Fixed a crash in the Settings magnification preview when the zoomed dock filled all the space between the dock and the screen edge.
- Fixed Trash and the Downloads Stack moving into the running-windows area after a drag near the task boundary.
- Fixed dock icons reloading under the pointer during drag-and-drop, which could make the row jump while reordering, and fixed the drag ghost showing a blank icon.
- Fixed the two dock separators rendering with different sharpness and apparent thickness; both now use the same length and pixel grid, including next to magnified icons.
- Fixed grouped Window Preview closing the whole preview when one window closed; remaining windows stay visible and keyboard focus moves to the next thumbnail.
- Fixed the Media Player widget flickering when a browser played a short notification sound.
- Fixed Panel Inherit popups using a light application header color instead of the actual Plasma panel background.
- Fixed the custom Acrylic color being ignored and the Tinted/Acrylic color picker showing a blank gradient when reopened.
- Fixed the Downloads Stack Fan and Curved popups painting a blurred rectangular background behind the arc and ignoring clicks in the empty space around items.
- Fixed the Downloads Stack background becoming opaque when the dock surface was translucent, and made folder icons follow the active icon theme and match other dock icon sizes on every edge.
- Fixed real Yandex Browser and Chromium download progress, and stale interrupted files that could keep an indicator active.
- Fixed the experimental Plasma Compatibility warning clipping, activation after geometry settles, and helper restoration after screen unlock.
- Fixed notification badges not clearing after all notifications were read or dismissed, including after a dock restart.
- Fixed choosing Stable in Update Channels on a beta build reverting after restart, and wrapped the full GitHub rate-limit message.
- Fixed a brief wrong icon on a neighbouring running app after a pinned folder was removed.
- Fixed vertical dock spacing after automatic sizing and prevented the last icon from being clipped when the screen area is shorter than the display.
- Fixed the Application Launcher overlapping panels or the dock outside the available work area.
- Fixed Trash edge cases: duplicate Trash entries in a saved configuration, invalid or non-local drops, concurrent or repeated Empty Trash actions, and missing KDE error messages when a trash operation fails.
- Fixed rotated Downloads Stack label sharpness for English and Russian names.

### Developer

- The diagnostic launcher detects the installed KDockW version, the opt-in HOVER_TRACE and snapshot tooling help diagnose magnification issues, release tooling supports Stable, Beta and RC releases, and MPRIS tests run isolated from the user session bus.

### Thanks

- Thanks to [@svan71](https://github.com/svan71) for contributing the Trash widget and its hardening work.

### Known Issues

- Background Rendering Issue #3 on AMD RX 9060 XT remains unresolved and is not claimed fixed by this release.
- Plasma Compatibility is experimental; docks that overlap a foreign Plasma panel, and some long-dock layouts, remain documented limitations.
- The isolated dGPU RTD3 suspend/resume measurement was not possible because the test GPU stayed awake. GPU classification for Intel+AMD, virtual and other driver combinations remains heuristic and requires its own acceptance.
- The original mid-row/foreign-popup scenario from HOVER-FREEZE-01 was never reproduced; the primary-axis fix is accepted and stale magnification has not recurred.
- Multi-monitor, fractional scaling, rotation and hotplug behavior is verified only to the extent recorded in the QA evidence; the release E2E matrix includes two- and three-output scenarios on Ubuntu and Fedora.
- KWin owns the per-window blur radius; KDockW exposes real blur on/off only.

## [0.8.0-beta.4] - 2026-12-09

This is a public beta for users who want to test the new features and report problems. Stable users should stay on v0.7.2.

### Added

- Added popup opacity and compositor blur controls for the Transparent style, and a custom Acrylic color with an independent color picker.

### Fixed

- Fixed Panel Inherit popups using a light application header color instead of the actual Plasma panel theme background, so popups now match the dock.
- Fixed the custom Acrylic color being ignored by the dock and its popups, which could keep using the separate Tinted color instead.
- Fixed magnification at the first and last dock icons and the first pointer entry becoming slow because the dock background color repeatedly re-read the Plasma theme configuration. The resolved color is now cached and background signals are emitted only when the color actually changes.
- Fixed transient overlapping dock-background contours and weak corner rounding during background updates by removing redundant per-frame visual updates.
- Fixed the dock Media Player widget flickering when a browser played a short notification sound. Automatic visibility now waits for continuous playback and keeps the widget stable through brief stops, track changes and player switches.
- Fixed the Tinted and Acrylic color picker showing a blank gradient when it was reopened.
- Fixed popup backgrounds and foregrounds using inconsistent color sources across the Application Launcher, Folder Stack, Downloads Stack, Overflow Stack, Media Player, Window Preview and dock tooltips.

### Developer

- The diagnostic launcher detects the installed KDockW version while retaining the installed-binary path, exact-version and restore checks. New MPRIS visibility tests cover short sounds, continuous playback, pause/resume, player switching, service registration changes and actual dock presentation-model rows.

## [0.8.0-beta.3] - 2026-12-08

This is a public beta for users who want to test the new features and report problems. Stable users should stay on v0.7.2.

### Added

- Added Stable and Beta update channels. Stable notifies only about stable releases; Beta also includes beta versions and release candidates, but not draft, nightly, development or arbitrary test releases. Version selection uses Semantic Versioning precedence, so beta.10 is newer than beta.2 and a final release is newer than its release candidates.
- Added automatic dock sizing: a dock that no longer fits the screen now reduces its icons and spacing to fit, and restores the size chosen in Settings when space becomes available again.
- Added an Overflow Stack: when a dock still does not fit at the smallest icon size, extra items move behind a More items (…) button and return automatically when space becomes available. Hidden apps keep their badges, running indicators, launch/activation and context menus.
- Added an optional libunity runtime recommendation so Yandex Browser can show download progress on its dock icon after a full browser restart. KDE Discover and Dolphin progress already works without it, and KDockW does not require or link against libunity.
- Added a Downloads Stack widget for the XDG Downloads folder. It offers a macOS-style Fan, a scrollable Grid, and a compact Curved stack, real thumbnails or MIME icons, newest-first sorting options, full-name tooltips, file opening, drag-out, context menus, and reveal-in-file-manager actions.
- Added Folder, thumbnail-Stack, and Custom icon appearances, Automatic/Fan/Grid/Curved display modes, and individual Downloads Stack settings under Settings → Downloads Stack. A Custom icon can use a system theme icon or a local image.
- Added two Curved appearances: Cards keeps the compact card layout, while Classic shows large file icons with variable-width name labels on a macOS-style radial arc. Added Automatic, Left, Straight, and Right bend directions, with the newest downloads nearest the dock icon and the remaining-items action at the far end. Classic labels can now be placed Automatically, on the Left, or on the Right independently of the bend direction.
- Added an honest, visible download indicator: temporary browser files show a progress ring and percentage badge on the dock icon, and a percentage appears only when a known browser reports aggregate progress. Discover updates and ordinary file copies are never counted as downloads. A short bounce marks a reliably detected completion and does not repeat for the same file.
- Added a compact circular close button option to the Application Launcher. The existing labelled button remains the default.
- Added mouse resizing to the Application Launcher with per-style remembered width and height, plus a reset action for the current style.
- The Application Launcher resize handle is back in the bottom-right corner in every style and dock position, and held pointer movement now resizes the launcher until the button is released. A bottom-dock launcher can grow upward when it reaches the bottom work-area edge.
- All KDockW popups now follow the dock background style, color and opacity. The Application Launcher, Downloads Stack, Folder Stack, Overflow Stack and Window Preview share one appearance, and the separate Application Launcher opacity control is gone. Added an option to hide the Launchpad “Page X of Y” text while keeping the page dots.
- Added a Trash widget. It shows a full or empty trash can, moves files dropped on it to the trash, opens the trash on click, and offers Empty Trash with confirmation in its right-click menu.
- Added an experimental Plasma panel compatibility reservation mode for Always visible docks. It uses a separate transparent reservation surface so some non-overlapping Plasma panels can keep their position; Standard reservation remains the default, and unsupported configurations fall back to it. KDockW does not claim automatic detection of every panel overlap.

### Improved

- Automatic update checks now continue while the dock is running, run about every three hours after a successful check, resume after sleep, retry a temporary network failure after 15 minutes, and respect GitHub's rate-limit delays. A successful manual check also restarts the schedule, and the same release is never announced twice.
- Curved Downloads Stack now places complete icon-and-label entries on one smooth radial arc. Icons and labels rotate progressively together around the icon center; Straight is perfectly level, Cards keeps a gentler orientation, and the whole composition is fitted to the available screen. Rotated names use high-quality Qt text rendering for crisp English and Russian labels.
- The Trash widget now appears in the Overflow Stack with its live empty/full icon, opening action and context menu instead of disappearing when the dock runs out of space.
- Trash drops now accept only local user files, folders and user desktop shortcuts. Application-menu entries, installed-application shortcuts, remote URLs and other non-file drags are rejected instead of being silently reported as successful.
- Empty Trash is protected against repeated clicks while an operation is already running, and a cancelled or failed operation no longer produces a success notification.

### Fixed

- Closing one window from a grouped window preview no longer closes the whole preview. The remaining windows stay visible, and keyboard focus moves to the remaining thumbnail and back to the dock after the last window closes.
- Fixed the experimental Plasma panel compatibility warning in Settings so its full text wraps instead of being clipped.
- Panel Inherit now draws the selected Plasma panel background, including the transparency and tint of a custom desktop theme, instead of an Acrylic-style tint.
- Fixed the GitHub rate-limit message in Settings so its full explanation and next allowed check time wrap instead of being cut off.
- Fixed a brief wrong icon on a neighbouring running app after a pinned folder was removed from the dock.
- Downloads Stack now shows real Yandex Browser download progress. Yandex hides its temporary file behind a name such as `.ru.yandex.desktop.browser.iVfz0z` instead of `.crdownload`; the widget now recognizes that form, Chromium's opaque `.~` file, and ignores stale interrupted files so the indicator cannot remain active forever.
- Kept the vertical dock's top and bottom spacing symmetrical after automatic sizing and prevented the last icon from being clipped when the available screen area is shorter than the full display.
- The Application Launcher now stays inside the available screen work area, including space reserved by panels and the dock.
- Removed the separate Application Launcher opacity control. Older configurations that still contain its key load without changing the user’s dock opacity.
- Applications whose desktop shortcuts use an absolute `Icon=` path now show their icons in the Application Launcher.
- Fixed the Downloads Stack background becoming opaque when the dock surface was translucent. App Launcher and Downloads Stack now keep the actual surface alpha, so the desktop remains visible through them.
- Downloads Stack folder icons now follow the active system icon theme, and the Folder and Custom icon styles match the size of other dock icons on every dock edge, with automatic sizing, and during magnification.
- Fixed the Trash widget not magnifying with other icons. It now uses the same effective icon size, automatic sizing and horizontal or vertical dock geometry as an application icon.
- Loading a saved configuration with more than one Trash widget now keeps the first one and ignores duplicate hand-edited entries.
- Trash now shows a standard KDE error message when moving a file or emptying the trash fails, instead of only writing the failure to the application log.
- Emptying the Trash no longer reports success while the trash is still full, and it cannot overlap with a file move that is still in progress.
- Rejected relative and non-local file drops on the Trash instead of allowing KIO to resolve them in a different directory.
- Notification badges now clear correctly after all notifications are read or dismissed, including after a dock restart.
- Choosing Stable in Update Channels on a public beta build now stays selected after a restart instead of reverting to Beta.
- Plasma Compatibility now activates after the dock geometry settles even when the compositor does not send another frame, instead of remaining on Standard reservation.


## [0.7.2] - 2026-11-25

KDockW 0.7.2 improves file drops on auto-hidden docks and notification badge updates.

### Fixed

- Kept an auto-hidden dock visible under the pointer after a file is dropped.
- Opening one window no longer clears the badge for every other notification from the same app.
- Thanks to @svan71 for the first external contribution to KDockW and the auto-hide file drop fix.

### Known Issues at release time

- A notification badge could occasionally remain after a notification was read or removed. The cause was not known at release time.
  Resolved; the owner confirmed on 2026-12-07 that the badge now always clears correctly.

## [0.7.1] - 2026-11-21

KDockW 0.7.1 makes shadow settings easier to adjust, adds flexible media volume control, and improves window selection from previews.

### Added

- Added Automatic, Player Volume Only, and Computer Volume modes to the media widget.
- Automatic uses player volume when supported and switches to the computer's default sound output if the player cannot change its own volume.
- Kept existing v0.7.0 settings in Player Volume Only mode; new configurations use Automatic.

### Improved

- Made shadow direction easier to set with a live preview, a 0–359° slider, precise numeric entry, and a section for advanced options.

### Fixed

- Fixed selecting the exact window shown in a Window Preview, including a specific window in a group.
- Kept shadow previews responsive while changing and saving settings.

## [0.7.0] - 2026-11-20

KDockW 0.7.0 adds a built-in media player and improves how its controls, popups, and dock icons respond to the cursor.

### Added

- Added Compact, Controls, and Expanded media player layouts, with track details, artwork, and playback progress.
- Added an interactive popup for playback controls, seeking, and player volume when supported.
- Added automatic display of the active player, with manual selection when several players are available.
- Added controls for when the widget appears, whether it shows artwork and paused players, how long stopped players remain visible, and how the popup opens.

### Improved

- Let users set the Expanded layout width from 200 to 300 logical pixels in 5-pixel steps. Long track details shorten to fit instead of widening the widget.
- Kept playback controls easy to reach while preserving room for neighboring dock icons.

### Fixed

- Fixed opening the media popup across the full widget, including its playback buttons, and kept it open while moving between the widget and popup.
- Fixed magnification when moving between the media widget, its popup, and other dock items.
- Kept the popup and selected player stable while media details or playback state refresh.
- Fixed running-window indicators when grouped application windows are added or removed.
- Fixed Window Preview timing and media-popup transitions so neighboring previews remain available.

## [0.6.0] - 2026-11-17

KDockW 0.6.0 adds built-in dock widgets and an application launcher with three distinct layouts.

### Added

- Added a widget manager for separators and fixed spacers. Set their size, visibility, order, and placement at the start, center, or end of the dock.
- Added the macOS Launchpad layout: a searchable app grid with saved folders.
- Added the Windows Start layout: pinned apps, search, and a separate list of all applications.
- Added the KDE Hierarchical layout, which follows the system's nested application menu without changing it.
- Added keyboard navigation, favorites, saved launcher styles, and one-time import of Plasma favorites without changing Plasma settings.
- Added style-specific launcher icons and the option to save a custom icon.
- Limited new setups to one Launcher because its layout and favorites are shared; existing duplicates are kept and can be removed manually.

### Improved

- Let users place built-in widgets among pinned apps while keeping running tasks and Folder Stacks working as before.
- Matched the built-in separator to the standard task separator and kept both aligned as dock contents change.
- Adapted launcher windows to the available screen space and the active KDE color and icon themes.
- Kept launcher popups usable with the keyboard and made them close on Escape or an outside click.

### Fixed

- Fixed a crash when creating a Launchpad folder.
- Made the widget manager available from the dock context menu, including when the dock has no built-in widgets.
- Made each launcher layout distinct and kept its app icons, folders, and navigation controls visible and readable.
- Kept widget manager controls readable in narrow and scaled windows.
- Updated one task's icon without needlessly reloading the icons of other tasks.

## [0.5.1] - 2026-11-13

KDockW 0.5.1 improves space for maximized windows, clarifies application actions, and adds Fedora 45 packages.

### Added

- Added a saved 0–20 px gap between the dock and maximized windows. Changes apply immediately and work on all four dock edges.
- Added Fedora 45 with Qt 6.11 to the release package targets.

### Improved

- Grouped dock controls under a KDockW submenu while keeping application actions, Desktop Actions, pinning, and new-instance commands available.
- Separated closing a window or app group from quitting KDockW.

### Fixed

- Kept the dock's screen area reserved after unlock when its position and size have not changed.
- Kept pinned app names and active-window selection current on Qt 6.11, including windows on other screens.

## [0.5.0] - 2026-11-12

KDockW 0.5.0 adds Folder Stacks, so folders can live alongside apps on the dock.

### Added

- Added Folder Stacks: drop a folder on the dock to keep it there, browse nested folders, and open files with their usual applications.
- Added saved ordering for pinned apps and Folder Stacks, plus a choice of theme or image icon for each stack.

### Improved

- Made Folder Stack popups usable with mouse and keyboard, with clear selection and menus that close on Escape or an outside click.
- Kept folder previews, icons, and task ordering consistent as windows open and close.

### Fixed

- Prevented duplicate app icons after reordering pinned apps and running windows.
- Kept the selected window preview on the remaining window when another window in its group closes.
- Kept Folder Stack popups in position while dock icons magnify.

Known issue at release time: maximized windows could overlap the dock after locking and unlocking Plasma. This was fixed in v0.5.1.

Fedora 45 packages were not part of v0.5.0; support was added in v0.5.1.

## [0.4.3] - 2026-11-11

KDockW 0.4.3 keeps more minimized-window previews available and improves language support in installed packages.

### Improved

- Kept more minimized-window previews available while many other windows are open.

### Fixed

- Loaded the translations that come with KDockW, avoiding older translation files elsewhere on the system.
- Included the Russian translations in RPM packages.

### Removed

- Stopped providing Arch Linux packages. Release packages for this version cover Debian 13, Ubuntu 26.04 LTS, and Fedora 45.

## [0.4.2] - 2026-11-10

KDockW 0.4.2 improves window previews and sets more useful animation defaults for new configurations.

### Improved

- Set Spring Speed to 90% and Launch Bounce Speed to 70% for new configurations; saved preferences are unchanged.
- Closed Window Preview after a window is activated, restored, or minimized.

### Fixed

- Kept minimized-window previews available when reopening them and kept grouped previews usable after selecting a window.
- Kept previews in place as dock icons move and fitted grouped previews to the available screen width.
- Kept Follow Active on the correct screen when several window updates arrive together.
- Improved window preview reliability with software graphics rendering.
- Completed missing Russian accessibility labels.

## [0.4.0] - 2026-11-09

KDockW 0.4.0 adds adjustable spring magnification, launch and attention animations, and more control over dock visibility and window previews.

### Added

- Added adjustable launch bounce, attention, and click animations, with controls for intensity, speed, and height.
- Added adjustable Spring magnification. It is the default for new configurations; Classic remains available and saved preferences are preserved.
- Added a 220 ms slide and fade when the dock's existing visibility rules hide or reveal it. The animation can be disabled and does not turn on auto-hide.
- Added a Window Preview hide delay from 0 to 1500 ms, separate from the dock's own hide delay.

### Improved

- Set the new-configuration attention animation duration to 3 seconds and increased the default launch bounce height without changing saved settings.
- Kept attention animations tied to app or window urgency; notification counts alone do not trigger them.

### Fixed

- Kept enlarged icons, tooltips, and preview cards positioned correctly along every dock edge and across multiple screens.
- Kept pinned apps in order when their windows open and made Follow Active move to the screen of the newly activated window.
- Kept minimized-window previews available when previews reopen and avoided missing frames on software renderers.
- Added Russian translations for the animation, dock visibility, and preview-delay settings.

## [0.3.1] - 2026-11-07

KDockW 0.3.1 adds optional release notifications and easier controls for grouped window previews.

### Added

- Added an optional checker for stable KDockW releases, with KDE notifications and a link to the release page. Updates are never downloaded or installed automatically.

### Improved

- Moved update-check settings to Settings → About.
- Added a separate close button to each window in a grouped preview.

## [0.3.0] - 2026-11-07

KDockW 0.3.0 adds customizable window previews, app badges, and clearer app identification.

### Added

- Added live previews for open and minimized windows, including separate previews for grouped windows and a CPU-based capture option.
- Added four preview sizes and controls for the preview card's background, transparency, corners, border, spacing, and distance from the dock.
- Added customizable running-app badges with a live preview, plus app-name tooltips and icon transparency settings. Badges use red and white by default.

### Improved

- Made grouped-window close controls easier to identify. Badges use the Number style, Medium text weight, and red-and-white colors by default; saved settings are preserved.

### Fixed

- Kept preview cards close to the dock and preserved window proportions at every preview size.
- Kept app tooltips on-screen while icons magnify and restored dock hover after pointer reconnection.

## [0.1.0] - 2026-11-03

KDockW 0.1.0 is the first stable standalone release of the KDE Plasma dock for Wayland.

### Added

- Added adjustable dock spacing and alignment for all four screen edges.
- Added five running-app indicator styles, with controls for position, size, and color.
- Added an optional CPU-based window preview mode for systems where automatic capture is not compatible.
- Added English and Russian interface language choices.
- Provided packages for the Arch, Debian, Fedora, openSUSE, and Ubuntu releases available at the time.

### Improved

- Set 40 px icons, 13 px spacing, and 1.7× magnification as part of the first-run appearance for new installations; previously saved preferences remain unchanged.
- Made KDockW independently versioned while retaining credit to the original Krema project and its author.

### Fixed

- Kept running-app indicators and previews on the selected screen and within the dock.
- Made language choices apply to the open settings and persist between launches.
- Included translated interface text in RPM packages.

### Removed

- Switched to the desktop's standard autostart setting instead of providing a separate service template; existing user services are left unchanged.

Compatibility note: the CPU preview mode was tested on one hybrid Intel/NVIDIA system and may not solve capture problems on every graphics setup.

## 2026-11-02 — Independent KDockW project

These changes prepared KDockW as a standalone application before its first stable release.

### Added

- Added an English/Russian language choice for the dock and its settings.
- Added KDockW application branding, its own settings identity, and a migration and rollback path from the earlier project.

### Improved

- Updated the app icon and logo while retaining credit to the original Krema project and its author.

### Fixed

- Made language selection apply immediately and remain saved across settings pages and launches.
- Kept the dock background blur visible while icons zoom.
- Activated a running application when files are dragged over its dock icon, without interrupting the file drop.

## 2026-11-01 — Improvements carried forward into KDockW

These user-facing improvements were made during development before KDockW's first stable release.

### Added

- Added a Russian translation for the dock, settings, menus, accessibility labels, and notifications.

### Improved

- Made launch bounce stop sooner when the launched app window appears.

### Fixed

- Allowed launcher links from the Plasma task manager to be dropped on the dock alongside files and desktop launchers.
