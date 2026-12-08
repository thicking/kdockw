# KConfig (Configuration)

> Source: `/usr/include/KF6/KConfigCore/` headers

## Overview

KConfig provides INI-style persistent configuration. The core classes are:
- **KConfig** — Main config file access
- **KSharedConfig** — Reference-counted shared variant (preferred)
- **KConfigGroup** — Group-based key-value access
- **KConfigWatcher** — D-Bus change notifications

---

## Config File Locations

| Location | Path | Usage |
|----------|------|-------|
| App config | `~/.config/<appname>rc` | Primary settings (e.g., `~/.config/kdockwrc`) |
| State config | `~/.local/share/<appname>/<appname>rc` | Window positions, etc. |
| Global KDE | `~/.config/kdeglobals` | System-wide KDE settings |
| System-wide | `/etc/xdg/*` | Admin defaults (with cascade) |

---

## KSharedConfig (Recommended Entry Point)

```cpp
#include <KSharedConfig>

// Open app config (default: ~/.config/<appname>rc)
KSharedConfig::Ptr config = KSharedConfig::openConfig("kdockwrc");

// Open state config (for non-critical state like window geometry)
KSharedConfig::Ptr state = KSharedConfig::openStateConfig("kdockw");
```

### Factory Methods

```cpp
static KSharedConfig::Ptr openConfig(
    const QString &fileName = QString(),             // empty = QCoreApplication::applicationName()
    OpenFlags mode = FullConfig,                     // FullConfig, SimpleConfig, etc.
    QStandardPaths::StandardLocation type = QStandardPaths::GenericConfigLocation);

static KSharedConfig::Ptr openStateConfig(const QString &fileName = QString());
```

---

## KConfig OpenFlags

```cpp
enum OpenFlag {
    IncludeGlobals = 0x01,  // Merge with kdeglobals
    CascadeConfig  = 0x02,  // Cascade to system-wide configs
    SimpleConfig   = 0x00,  // Single file only
    NoCascade      = IncludeGlobals,
    NoGlobals      = CascadeConfig,
    FullConfig     = IncludeGlobals | CascadeConfig,  // Default: merge all
};
```

---

## KConfigGroup (Read/Write)

### Getting a Group

```cpp
#include <KConfigGroup>

KConfigGroup group = config->group("General");

// Nested groups
KConfigGroup sub = group.group("Advanced");
```

### Reading Values

```cpp
// With type inference from default value
QString str   = group.readEntry("Key", QString("default"));
int num       = group.readEntry("Key", 42);
bool flag     = group.readEntry("Key", true);
qreal val     = group.readEntry("Key", 1.0);
QStringList l = group.readEntry("Key", QStringList{});
QColor color  = group.readEntry("Key", QColor(Qt::white));
QRect rect    = group.readEntry("Key", QRect());

// Path with $HOME expansion
QString path  = group.readPathEntry("Key", QString());

// Check existence
bool exists = group.hasKey("Key");
```

### Writing Values

```cpp
group.writeEntry("Key", "value");
group.writeEntry("Key", 42);
group.writeEntry("Key", true);
group.writeEntry("Key", QStringList{"a", "b", "c"});
group.writeEntry("Key", QColor(Qt::red));

// Path with $HOME contraction
group.writePathEntry("Key", "/home/user/.config/file");

// Delete
group.deleteEntry("Key");
group.deleteGroup();  // Delete entire group

// Persist to disk (IMPORTANT: must call after writes)
config->sync();
```

### WriteConfigFlags

```cpp
enum WriteConfigFlag {
    Persistent = 0x01,              // Save on sync() — default
    Global     = 0x02,              // Write to kdeglobals instead
    Localized  = 0x04,              // Add locale tag to key
    Notify     = 0x08 | Persistent, // Notify KConfigWatchers via D-Bus
    Normal     = Persistent,        // Default
};

// Example: write with D-Bus notification
group.writeEntry("Theme", "dark", KConfigGroup::Notify);
config->sync();
```

### Supported Value Types

Strings, int, uint, bool, double, qlonglong, qulonglong, QStringList, QVariantList, QColor, QFont, QPoint, QPointF, QRect, QRectF, QSize, QSizeF, QDateTime, QDate, `std::chrono::duration`

---

## KConfig Methods

```cpp
QString name() const;              // Config file name
bool isDirty() const;              // Has unsaved changes
bool sync();                       // Write to disk
void markAsClean();                // Mark as not dirty
void reparseConfiguration();       // Reload from disk

QStringList groupList() const;     // All group names
QMap<QString, QString> entryMap(const QString &group = {}) const;  // All entries in group

AccessMode accessMode() const;     // NoAccess / ReadOnly / ReadWrite
bool isConfigWritable(bool warnUser);
bool isImmutable() const;          // System admin locked

void copyTo(const QString &file, KConfig *other = nullptr) const;
```

---

## KConfigWatcher (Change Notifications)

Watch for external config changes (other processes writing to the same file).

```cpp
#include <KConfigWatcher>

auto watcher = KConfigWatcher::create(config);
connect(watcher.data(), &KConfigWatcher::configChanged,
        this, [](const KConfigGroup &group, const QByteArrayList &keys) {
    qDebug() << "Changed keys in" << group.name() << ":" << keys;
});
```

Requires `WriteConfigFlag::Notify` on the writing side for D-Bus notification.

---

## KConfigBase (Abstract Base)

Both `KConfig` and `KConfigGroup` inherit from `KConfigBase`:

```cpp
class KConfigBase {
    virtual QStringList groupList() const = 0;
    bool hasGroup(const QString &group) const;
    KConfigGroup group(const QString &group);
    void deleteGroup(const QString &group, WriteConfigFlags flags = Normal);
    virtual bool sync() = 0;
    virtual AccessMode accessMode() const = 0;
    virtual bool isImmutable() const = 0;
};
```

---

## KDockW Usage Pattern

```cpp
// docksettings.h
class DockSettings : public QObject {
    KSharedConfig::Ptr m_config;
    KConfigGroup m_group;

    DockSettings() {
        m_config = KSharedConfig::openConfig("kdockwrc");
        m_group = m_config->group("General");
    }

    int iconSize() const {
        return m_group.readEntry("IconSize", 40);
    }

    void setIconSize(int size) {
        m_group.writeEntry("IconSize", size);
        m_config->sync();
    }
};
```

### Config Keys Used in KDockW

| Key | Type | Default | Description |
|-----|------|---------|-------------|
| `PinnedLaunchers` | QStringList | KConfigXT starter list | Pinned launcher URLs; each user's saved list takes precedence |
| `IconSize` | int | 40 | Icon size in pixels |
| `IconSpacing` | int | 13 | Spacing between icons |
| `ContentPaddingLeft` | int | 8 | Left inset between the dock background and its content (0–64 Qt logical pixels) |
| `ContentPaddingRight` | int | 8 | Right inset between the dock background and its content (0–64 Qt logical pixels) |
| `ContentPaddingTop` | int | 8 | Top inset between the dock background and its content (0–64 Qt logical pixels) |
| `ContentPaddingBottom` | int | 0 | Bottom inset between the dock background and its content (0–64 Qt logical pixels) |
| `ContentAlignment` | int | 1 | Content alignment along the dock (0 = start, 1 = center, 2 = end) |
| `IconOpacity` | qreal | 1.0 | Shared icon-image opacity, independent of active/minimized state (0.5 to 1.0) |
| `IconOpacityActive` | qreal | 1.0 | Deprecated; retained for config/downgrade compatibility and ignored by rendering |
| `IconOpacityInactive` | qreal | 1.0 | Deprecated; retained for config/downgrade compatibility and ignored by rendering |
| `IconOpacityMinimized` | qreal | 1.0 | Deprecated; retained for config/downgrade compatibility and ignored by rendering |
| `BadgeFontWeight` | int | 500 | Badge text weight: Regular (400), Medium (500), DemiBold (600), or Bold (700); explicit saved user values are preserved |
| `BadgeTextSizePercent` | int | 100 | Badge text size multiplier (75–125%); applied to the automatically fitted label size |
| `BadgeBackgroundColor` | string | `#ffff3b30` | Saved notification badge background color (opaque #FF3B30) |
| `BadgeTextColor` | string | `#ffffffff` | Saved notification badge text color (opaque #FFFFFF) |
| `MaxZoomFactor` | qreal | 1.7 | Maximum zoom magnification |
| `ZoomStyle` | int | `0` | How magnified icons make room: 0 = Parabolic (neighbours pushed aside, background grows), 1 = InPlace (icons overlap) |
| `ZoomAnimationPreset` | int | 0 | Hover zoom animation preset (0 to 4): 0 = Natural (180 ms in, 240 ms out, ease in and out), 1 = Quick (100 ms ease out both ways), 2 = Relaxed (300 ms in, 400 ms out, gentle ease in and out), 3 = Instant (no transition), 4 = Custom (uses the four entries below). Durations are unscaled baselines; Plasma animation scaling still applies |
| `ZoomInDuration` | int | 180 | Custom preset: zoom-in duration in milliseconds at normal animation speed (0 to 1000; 0 = snap) |
| `ZoomOutDuration` | int | 240 | Custom preset: zoom-out duration in milliseconds at normal animation speed (0 to 1000; 0 = snap) |
| `ZoomInEasing` | int | 3 | Custom preset: zoom-in easing (0 to 4): 0 = Linear, 1 = Ease in (`InCubic`), 2 = Ease out (`OutCubic`), 3 = Ease in and out (`InOutCubic`), 4 = Gentle ease in and out (`InOutSine`) |
| `ZoomOutEasing` | int | 3 | Custom preset: zoom-out easing, same values as `ZoomInEasing` |
| `CornerRadius` | int | 17 | Panel corner radius |
| `Floating` | bool | true | Floating panel mode |
| `FloatingMargin` | int | 3 | Gap between the dock and the screen edge or adjacent panel (1–32 px) |
| `WindowGap` | int | 0 | Additional Layer Shell reservation between the dock and maximized windows (0–20 px) |
| `VisibilityMode` | int | 0 | Dock visibility behavior |
| `Edge` | int | 1 | Screen edge (0=Top, 1=Bottom, 2=Left, 3=Right) |
| `ShowDelay` | int | 200 | Show delay in ms |
| `HideDelay` | int | 500 | Dock hide delay in ms |
| `DockShowHideAnimationEnabled` | bool | true | Animate panel slide and fade when the existing visibility policy changes |
| `DockShowHideAnimationDuration` | int | 220 | Slide/fade duration in ms (100–600) |
| `DodgeActiveOnly` | bool | true | In Dodge mode, hide only for the active window |
| `ReserveScreenSpace` | bool | true | In Always visible mode, reserve the dock's panel-bar height as the exclusive screen zone so maximized windows avoid the dock; when false, do not reserve that zone |
| `ReservationStrategy` | int | 0 | Reservation strategy: 0 = Standard (visual dock surface reserves), 1 = Plasma panel compatibility (experimental separate reservation surface). Only used when `ReserveScreenSpace=true` in Always visible mode; unsupported configurations fall back to Standard |
| `BackgroundStyle` | int | 2 | Background style (0 = Panel Inherit, 1 = Transparent, 2 = Tinted, 3 = Acrylic) |
| `BackgroundOpacity` | qreal | 0.9 | Background opacity |
| `UseAccentColor` | bool | false | Use the system accent color for the Acrylic background (and for Tinted system color) |
| `AcrylicUseCustomColor` | bool | false | Use `AcrylicTintColor` instead of the Plasma header color when accent is disabled |
| `AcrylicTintColor` | QString | `#4b4144` | Custom Acrylic tint, used only when `AcrylicUseCustomColor=true` |
| `PopupBackgroundOpacity` | qreal | 0.72 | Neutral glass opacity for own popups in the Transparent style |
| `PopupBlurEnabled` | bool | true | Enable compositor blur behind own popups in the Transparent style |
| `UseSystemColor` | bool | false | Use the system header color instead of the custom tint |
| `TintColor` | QString | `#4b4144` | Custom tint used by the Tinted background |
| `ShadowEnabled` | bool | true | Enable the panel shadow |
| `ShadowLightX` / `ShadowLightY` | int | `-26` / `-82` | Shadow light position relative to the panel center |
| `ShadowLightRadius` | qreal | 5.5 | Shadow softness |
| `ShadowIntensity` | qreal | 0.6 | Shadow opacity |
| `CpuOnlyPreviewCapture` | bool | false | Use CPU-compatible preview capture; kept off by default because the need is hardware-specific |
| `PreviewHideDelay` | int | 400 | Delay before hiding a window-preview card in ms (0–1500), independent of `HideDelay` |
| `SeparateLaunchers` | bool | true | Keep pinned applications, including running pinned applications, before unpinned running tasks in the dock |
| `SingleWindowClickAction` | int | `0` | Left-click action (0 to 1): 0 = Activate window; 1 = Minimize active window (restore a minimized window or focus a background window) |
| `GroupedWindowClickAction` | int | `0` | Grouped left-click action (0 to 2): 0 = Cycle through windows; 1 = Show window previews; 2 = Minimize only the currently active child (activate or restore the most recently used child when none is active) |
| `RunningIndicatorStyle` | int | `0` | Running marker style (0 = Dot, 1 = Line, 2 = Pill, 3 = Glow, 4 = Bar) |
| `RunningIndicatorPosition` | int | `0` | Marker placement (0 = screen edge, 1 = dock interior) |
| `RunningIndicatorSize` | int | `5` | Marker size in Qt logical pixels (2–12); the dock reserves twice this value across its cross-axis for the marker band |
| `RunningIndicatorColorMode` | int | `1` | Marker color source (0 = current Kirigami theme text color, 1 = custom color) |
| `RunningIndicatorColor` | QString | `#ffffffff` | Custom marker color; used when `RunningIndicatorColorMode=1` |
| `CheckForUpdatesAutomatically` | bool | true | Check the selected update channel automatically about every three hours |
| `NotifyAboutUpdates` | bool | true | Show a KDE notification for a newer release in the selected channel |
| `UpdateChannel` | int | `0` | Update channel: 0 = Stable, 1 = Beta. When the key is absent, stable builds use Stable and public beta/RC builds use Beta; internal `-dev` builds use Stable |
| `LastSuccessfulUpdateCheck` | QString | empty | UTC timestamp of the last successful release-catalog check |
| `LastAutomaticUpdateAttempt` | QString | empty | UTC timestamp of the last update-check attempt, used for transient retry |
| `CachedReleaseVersion` / `CachedReleaseUrl` | QString | empty | Last validated release and canonical GitHub release page |
| `ReleasesApiETag` | QString | empty | Conditional request validator for the GitHub Releases catalog |
| `LastNotifiedReleaseVersion` | QString | empty | Last release announced to the user for notification deduplication |
| `ReleaseApiRetryAfter` | QString | empty | UTC server rate-limit deadline |

`ReserveScreenSpace` is a global `[General]` setting. The Behavior switch is shown only when `VisibilityMode=0` (Always visible). The dock applies a changed value while running and persists it for the next start. Auto hide and Dodge modes keep their existing platform behavior rather than using this reservation setting. `ReservationStrategy=1` is an explicit opt-in experimental mode: the visual dock releases its positive zone and a separate transparent, input-transparent Layer Shell surface owns the reservation. Missing values mean Standard; turning reservation off writes `false`/`0`. The requested mode and the effective fallback are kept distinct.

The Behavior page shows dock animation controls only for visibility modes that can hide the panel. The animation toggle and duration affect only the transition; they do not select or enable auto-hide. The preview page's `PreviewHideDelay` controls only the preview-card timer.

`SeparateLaunchers` is also global and optional. When enabled, the dock keeps pinned applications in the first section and unpinned running applications after the boundary. A drag that crosses the boundary is clamped to the source section and does not implicitly pin or unpin an application. When disabled, the existing free-reorder behavior remains in effect.

The corresponding FormCard switches are labeled **Reserve screen space** (shown only for Always visible mode; maximized windows avoid the dock) and **Separate pinned and running apps** (pinned apps, including running ones, stay together; unpinned running apps follow after the divider).

Both click-action keys are global values in the `[General]` group of `~/.config/kdockwrc`, shared by every monitor's dock through the application's `DockSettings` singleton. Each choice saves independently when changed and loads on startup. Their default value of `0` preserves single-window activation and grouped-window cycling on upgrade.

These choices apply only to mouse left clicks. Hover previews remain independent: `GroupedWindowClickAction=1` opens the grouped preview even when `PreviewEnabled=false`.

## KDockW 0.1.0 first-run appearance

The defaults for the first standalone KDockW release are based on the
maintainer's configured appearance: 40 px icons with 13 px spacing, centered
content with 8/8/8/0 px left/right/top/bottom padding, 1.7 parabolic zoom,
Tinted background at 90% opacity using `#4b4144`, 17 px corners, a 3 px
floating margin, enabled shadow, and 5 px white running markers at the screen
edge. The defaults live in `src/config/kdockw.kcfg`; explicit values already
stored in `[General]` or a `Screen-*` group continue to override them. The
CPU-only preview option remains off because it was enabled for one hybrid-GPU
configuration. User launcher lists and monitor selections are not used as
release defaults.
