// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#pragma once

#include <QCache>
#include <QImage>
#include <QList>
#include <QPointer>
#include <QQuickImageProvider>
#include <QSize>

namespace kdockw
{

class DownloadsThumbnailResponse;

/**
 * Asynchronous, bounded image provider for Downloads Stack thumbnails.
 *
 * QML requests an image as:
 *   image://downloadsthumb/<percent-encoded file URL>?v=<modification time>
 *
 * Preview generation uses KIO::PreviewJob, which applies the user's KDE
 * thumbnail settings and the standard thumbnail plugin set. At most three
 * preview jobs run at once. A small in-memory cache complements KIO's own
 * scaled-preview cache and is bounded in bytes.
 */
class DownloadsThumbnailProvider final : public QQuickAsyncImageProvider
{
public:
    DownloadsThumbnailProvider();
    ~DownloadsThumbnailProvider() override;

    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

private:
    friend class DownloadsThumbnailResponse;

    void responseFinished(const QString &cacheKey, const QImage &image, DownloadsThumbnailResponse *response);
    void startNext();

    QCache<QString, QImage> m_cache;
    QList<QPointer<DownloadsThumbnailResponse>> m_queue;
    int m_active = 0;
};

} // namespace kdockw
