# KDE Knowledge Base

Verified API documentation from actual KDE headers (`/usr/include/`).

## Index

### Core (used across all milestones)

| Document | Description |
|----------|-------------|
| [wayland-layer-shell.md](wayland-layer-shell.md) | LayerShellQt — Shell, Window, Anchor/Layer/KeyboardInteractivity enums, surface coordinates |
| [taskmanager-models.md](taskmanager-models.md) | TaskManager — model hierarchy, proxy chain, roles, Q_PROPERTIES, task interaction |
| [virtual-desktops.md](virtual-desktops.md) | VirtualDesktopInfo, TasksModel filtering, IsOnAllVirtualDesktops, ScreenGeometry roles, M8 filtering patterns |
| [multi-monitor.md](multi-monitor.md) | QScreen API, LayerShellQt ScreenConfiguration, multi-monitor architecture, active screen detection, per-screen settings |
| [kconfig.md](kconfig.md) | KConfig/KSharedConfig/KConfigGroup — persistent configuration, read/write, watchers |
| [kglobalaccel.md](kglobalaccel.md) | KGlobalAccel — global keyboard shortcuts, registration, conflict handling |
| [kaboutdata.md](kaboutdata.md) | KAboutData — application metadata, license, D-Bus/KGlobalAccel integration |
| [kwin-scripting.md](kwin-scripting.md) | KWin Scripting D-Bus API (loadScript/run/unloadScript), `workspace.cursorPosChanged`, `callDBus` — global pointer motion |
| [settings-window-patterns.md](settings-window-patterns.md) | Settings window patterns — KConfigDialog, KCMUtils, Kirigami Addons ConfigurationView/ConfigWindow |

### M4: Drag & Drop

| Document | Description |
|----------|-------------|
| [drag-and-drop.md](drag-and-drop.md) | TasksModel DnD — MimeType/MimeData roles, move/syncLaunchers, launcher management, URL comparison |
| [folder-stacks.md](folder-stacks.md) | KIO directory model and default-app URL opening for Folder Stacks |
| [downloads-stack.md](downloads-stack.md) | XDG Downloads path, KIO PreviewJob/OpenUrlJob/highlightInFileManager, temporary download markers, Unity progress limits and JobViewServer review |
| [trash.md](trash.md) | KIO trash state (trashrc), DeleteOrTrashJob trash/empty with confirmation, opening trash:/ |

### Context Menu

| Document | Description |
|----------|-------------|
| [desktop-actions.md](desktop-actions.md) | KService::actions / KServiceAction, KIO::ApplicationLauncherJob, KNotificationJobUiDelegate — .desktop file actions in the dock item menu |
| [application-launcher.md](application-launcher.md) | KServiceGroup XDG menu traversal, KApplicationTrader search, KSycoca refresh, and safe asynchronous app launch |
| [mpris2.md](mpris2.md) | MPRIS2 over QtDBus — service discovery, async properties, owner changes, controls, position and seeking |
| [plasma-favorites.md](plasma-favorites.md) | Optional read-only Kicker favorites model and one-time Windows Start pin import on Plasma 6.6.6 |

### M5: Theming & i18n

| Document | Description |
|----------|-------------|
| [kirigami-theming.md](kirigami-theming.md) | Kirigami Units (gridUnit/spacing/duration) & PlatformTheme (ColorSet/colors/fonts) |
| [kcolorscheme.md](kcolorscheme.md) | KColorScheme — ColorSet/BackgroundRole/ForegroundRole/DecorationRole/ShadeRole |
| [kiconthemes.md](kiconthemes.md) | KIconLoader/KIconTheme/KIconColors — icon loading, sizing, SVG recoloring |
| [ki18n.md](ki18n.md) | KI18n — i18n/i18nc/i18np macros, KLocalizedString, QML integration |

### M6: Window Preview

| Document | Description |
|----------|-------------|
| [pipewire-thumbnails.md](pipewire-thumbnails.md) | KPipeWire — PipeWireSourceItem, stream management, KWin screencast |

### M8+: Notification Badges

| Document | Description |
|----------|-------------|
| [notification-badges.md](notification-badges.md) | Multi-source badge architecture — RegisterWatcher, SNI, Unity API, EWMH; all apps coverage |

### M7: Visual Effects

| Document | Description |
|----------|-------------|
| [kwindow-effects.md](kwindow-effects.md) | KWindowEffects (blur/contrast/slide), KWindowSystem, KWaylandExtras |
| [attention-animation-reference.md](attention-animation-reference.md) | Attention animation options — wiggle/bounce/glow/badge comparison, Plasma reference |
| [icon-normalization-reference.md](icon-normalization-reference.md) | Icon size normalization algorithms — alpha bounding box, threshold trim, content-aware scale |

### M9: System Tray

| Document | Description |
|----------|-------------|
| [statusnotifieritem.md](statusnotifieritem.md) | KStatusNotifierItem — status/category/icon/tooltip/menu/activation |

### Accessibility

| Document | Description |
|----------|-------------|
| [accessibility-guide.md](accessibility-guide.md) | KDE/Qt accessibility best practices — QML Accessible API, AT-SPI2, keyboard navigation |
| [accessibility-audit.md](accessibility-audit.md) | KDockW accessibility audit baseline and implementation tracking |
| [release-update-checker.md](release-update-checker.md) | Qt Network, ETag caching, stable release validation, three-hour scheduling, rate limits, resume handling, and KNotifications integration |
| [diagnostic-launcher.md](diagnostic-launcher.md) | Diagnostic profile launcher, shared session lifecycle, backup rotation, crash recovery, and launcher regression tests |

### Settings Window

| Document | Description |
|----------|-------------|
| [settings-window-patterns.md](settings-window-patterns.md) | KDE settings window patterns — KConfigDialog, KQuickConfigModule, ConfigurationView+ConfigurationModule, StatefulWindow; KDockW's custom sidebar window and its per-open lifecycle |

### Reference

| Document | Description |
|----------|-------------|
| [lessons-learned.md](lessons-learned.md) | Bug-fix lessons and debugging insights |
