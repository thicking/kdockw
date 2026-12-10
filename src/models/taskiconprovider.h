// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#pragma once

#include <QCache>
#include <QHash>
#include <QIcon>
#include <QImage>
#include <QMutex>
#include <QPixmap>
#include <QQuickImageProvider>
#include <QRect>
#include <QSet>

namespace kdockw { class IconDiagnostics; }

namespace kdockw
{

/// Cached normalization analysis for an icon.
struct IconNormalizationInfo {
    /// Bounding-box ratio: max(content width, height) / probeSize (0.0–1.0).
    qreal contentRatio = 1.0;
    /// Fill ratio within content bounding box (square=~1.0, circle=~π/4≈0.785).
    qreal fillRatio = 1.0;
    /// Size at which the icon was analyzed.
    int probeSize = 0;
    /// Content bounding rect within the probe image.
    QRect contentBounds;
};

/**
 * QML image provider for application icons.
 *
 * QIcon/QIconLoader are GUI-thread API. QML image providers are requested
 * from QQuickPixmapReader worker threads, so this provider never resolves or
 * rasterizes an icon in requestImage(). The worker only reads a bounded,
 * mutex-protected QImage cache; a queued GUI-thread render fills it and emits
 * iconReady() so QML can refresh its source. requestPixmap() remains as a
 * synchronous GUI-thread helper for tests and non-QML callers.
 *
 * Used in QML as:
 *   Image { source: "image://icon/" + iconName + "?v=" + cacheVersion }
 */
class TaskIconProvider : public QQuickImageProvider
{
    Q_OBJECT
public:
    explicit TaskIconProvider(bool normalizationEnabled = true, IconDiagnostics *diagnostics = nullptr);

    /// Synchronous render helper. Must be called on the GUI thread.
    QPixmap requestPixmap(const QString &id, QSize *size, const QSize &requestedSize) override;

    /// Worker-safe image request: returns a cached QImage or a placeholder and
    /// queues the GUI-thread render.
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

    void setNormalizationEnabled(bool enabled);
    void setIconScale(qreal scale);
    void clearCache();
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    void reportPerformanceInterval();
#endif

    /// Register a nameless QIcon under an opaque source key. Registrations
    /// replace an existing key and are retained in a bounded process cache so
    /// multiple DockView image providers can consume the same QML source.
    /// Runs on the GUI thread only.
    static void registerRawIcon(const QString &key, const QIcon &icon);

    /// Release retained QIcons while QApplication is still alive.
    static void clearRawIcons();

Q_SIGNALS:
    /// Emitted on the GUI thread after a queued icon render enters the cache.
    void iconReady();

private:
    /// GUI-thread-only icon resolution and rasterization.
    QPixmap renderPixmapOnGui(const QString &id, QSize *size, const QSize &requestedSize);
    QImage renderImageOnGui(const QString &id, QSize *size, const QSize &requestedSize);
    QImage placeholderImage(const QSize &requestedSize, qreal dpr) const;
    void publishRenderedImage(const QString &cacheKey, const QString &id,
                              const QSize &requestedSize, quint64 generation);
    QString imageCacheKey(const QString &id, const QSize &requestedSize,
                          qreal dpr, quint64 generation) const;
    void insertImage(const QString &cacheKey, const QImage &image);
    static QString cacheIdentity(const QString &id);

    /// Find the bounding rect of non-transparent content in an image.
    static QRect findContentBounds(const QImage &image, int threshold = 25);

    /// Analyze an icon to determine its content ratio. The cache key includes
    /// the icon's content revision so replacement artwork cannot reuse stale
    /// normalization geometry.
    IconNormalizationInfo analyzeIcon(const QString &iconName, const QIcon &icon, bool *cacheHit = nullptr);

    /// Load, crop, and scale an icon to fill the target size.
    QPixmap normalizePixmap(const QIcon &icon, int targetSize, const IconNormalizationInfo &info, qreal dpr = 1.0);

    /// Shrink an icon to add breathing room. Factor 1.0 = no shrink, 0.88 = 12% smaller.
    static QPixmap shrinkPixmap(const QIcon &icon, int targetSize, qreal shrinkFactor, qreal dpr = 1.0);

    QMutex m_mutex;
    QHash<QString, IconNormalizationInfo> m_cache;
    quint64 m_cacheGeneration = 0;
    bool m_normalizationEnabled = true;
    qreal m_iconScale = 1.0;
    IconDiagnostics *m_diagnostics = nullptr;

    // Worker threads only touch this cache; QIcon and QIconLoader never leave
    // the GUI thread.
    QMutex m_imageCacheMutex;
    QCache<QString, QImage> m_imageCache;
    QSet<QString> m_pendingImageKeys;
    static constexpr int kImageCacheMaxCost = 16 * 1024 * 1024;
    static constexpr int kMaxPendingImageRequests = 256;
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    bool m_performanceDiagnosticsEnabled = false;
    QMutex m_performanceMutex;
    QSet<QString> m_intervalImageUrls;
    QSet<QString> m_lifetimeImageUrls;
    quint64 m_intervalRequests = 0;
    quint64 m_intervalNormalizationHits = 0;
    quint64 m_intervalNormalizationMisses = 0;
    quint64 m_intervalOutputBytes = 0;
    quint64 m_intervalRequestedBytes = 0;
    quint64 m_intervalRequestNanos = 0;
    qint64 m_intervalMaxRequestNanos = 0;
    bool m_intervalUrlSetSaturated = false;
    bool m_lifetimeUrlSetSaturated = false;
#endif

    // QML image providers are created per DockView, while DockModel is shared.
    // Keep only a bounded number of opaque raw sources for all providers and
    // replace entries atomically when a source is re-registered.
    static QMutex s_rawIconsMutex;
    static QCache<QString, QIcon> s_rawIcons;
    static constexpr int kRawIconCacheCapacity = 256;

    static constexpr int kAlphaThreshold = 25;
    static constexpr qreal kMinContentRatio = 0.92;
    static constexpr qreal kMaxEffectiveScale = 1.5;
    static constexpr qreal kMinMarginRatio = 0.06;
    static constexpr qreal kEdgeToEdgeFill = 0.88;
};

} // namespace kdockw
