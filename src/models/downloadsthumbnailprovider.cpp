// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#include "downloadsthumbnailprovider.h"

#include <KIO/PreviewJob>
#include <KJob>

#include <QFileInfo>
#include <QLoggingCategory>
#include <QMimeDatabase>
#include <QPixmap>
#include <QTimer>
#include <QUrl>

#include <algorithm>

Q_LOGGING_CATEGORY(lcDownloadsThumbnail, "kdockw.downloadsthumbnail")

namespace kdockw
{
namespace
{

constexpr int kMaxActiveJobs = 3;
constexpr qint64 kCacheBudgetBytes = 32 * 1024 * 1024;

class CachedThumbnailResponse final : public QQuickImageResponse
{
public:
    explicit CachedThumbnailResponse(const QImage &image)
        : m_image(image)
    {
        QTimer::singleShot(0, this, [this] {
            Q_EMIT finished();
        });
    }

    QQuickTextureFactory *textureFactory() const override
    {
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }

private:
    QImage m_image;
};

QUrl urlFromProviderId(const QString &id)
{
    QString encoded = id;
    const qsizetype queryIndex = encoded.indexOf(QLatin1Char('?'));
    if (queryIndex >= 0) {
        encoded.truncate(queryIndex);
    }
    const QUrl url(QUrl::fromPercentEncoding(encoded.toUtf8()));
    if (!url.isValid() || !url.isLocalFile() || !url.host().isEmpty()
        || !url.path().startsWith(QLatin1Char('/'))) {
        return {};
    }
    return url;
}

} // namespace

class DownloadsThumbnailResponse final : public QQuickImageResponse
{
    Q_OBJECT

public:
    DownloadsThumbnailResponse(QString cacheKey, QUrl url, QSize size)
        : m_cacheKey(std::move(cacheKey))
        , m_url(std::move(url))
        , m_size(size)
    {
    }

    QQuickTextureFactory *textureFactory() const override
    {
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }

    QString errorString() const override
    {
        return m_error;
    }

    void start()
    {
        if (m_started || m_finished) {
            return;
        }
        m_started = true;
        if (!m_url.isValid()) {
            finish({});
            return;
        }

        QMimeDatabase database;
        const QMimeType mime = database.mimeTypeForFile(QFileInfo(m_url.toLocalFile()), QMimeDatabase::MatchExtension);
        const KFileItem item(m_url, mime.name(), KFileItem::Unknown);
        KIO::PreviewJob *job = KIO::filePreview({item}, m_size);
        if (!job) {
            finish({});
            return;
        }
        m_job = job;
        job->setScaleType(KIO::PreviewJob::ScaledAndCached);
        connect(job, &KIO::PreviewJob::gotPreview, this, [this](const KFileItem &, const QPixmap &preview) {
            finish(preview.toImage());
        });
        connect(job, &KIO::PreviewJob::failed, this, [this](const KFileItem &) {
            finish({});
        });
        connect(job, &KJob::result, this, [this](KJob *job) {
            if (!m_finished) {
                m_error = job->error() != KJob::NoError ? job->errorString() : QString{};
                finish({});
            }
        });
    }

    void cancel() override
    {
        if (m_finished) {
            return;
        }
        if (m_job) {
            m_job->kill(KJob::Quietly);
        }
        finish({});
    }

    [[nodiscard]] bool wasStarted() const
    {
        return m_started;
    }

    [[nodiscard]] bool wasRunning() const
    {
        return m_started && !m_finished;
    }

Q_SIGNALS:
    void finishedWith(const QString &cacheKey, const QImage &image, DownloadsThumbnailResponse *response);

private:
    void finish(const QImage &image)
    {
        if (m_finished) {
            return;
        }
        m_finished = true;
        m_image = image;
        if (m_image.isNull()) {
            m_error = m_error.isEmpty() ? QStringLiteral("No preview available") : m_error;
        }
        Q_EMIT finishedWith(m_cacheKey, m_image, this);
        Q_EMIT finished();
    }

    QString m_cacheKey;
    QUrl m_url;
    QSize m_size;
    QPointer<KIO::PreviewJob> m_job;
    QImage m_image;
    QString m_error;
    bool m_started = false;
    bool m_finished = false;
};

DownloadsThumbnailProvider::DownloadsThumbnailProvider()
{
    m_cache.setMaxCost(kCacheBudgetBytes);
}

DownloadsThumbnailProvider::~DownloadsThumbnailProvider() = default;

QQuickImageResponse *DownloadsThumbnailProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    if (QImage *cached = m_cache.object(id)) {
        return new CachedThumbnailResponse(*cached);
    }

    const QUrl url = urlFromProviderId(id);
    QSize size = requestedSize.isValid() ? requestedSize : QSize(256, 256);
    size.setWidth(std::clamp(size.width(), 32, 512));
    size.setHeight(std::clamp(size.height(), 32, 512));

    auto *response = new DownloadsThumbnailResponse(id, url, size);
    m_queue.append(response);
    connect(response, &DownloadsThumbnailResponse::finishedWith, this,
            [this](const QString &cacheKey, const QImage &image, DownloadsThumbnailResponse *finishedResponse) {
                responseFinished(cacheKey, image, finishedResponse);
            });
    startNext();
    return response;
}

void DownloadsThumbnailProvider::responseFinished(const QString &cacheKey, const QImage &image,
                                                  DownloadsThumbnailResponse *response)
{
    if (!image.isNull()) {
        const qint64 cost = image.sizeInBytes();
        if (cost > 0 && cost <= m_cache.maxCost()) {
            m_cache.insert(cacheKey, new QImage(image), static_cast<int>(cost));
        }
    }
    if (response && response->wasStarted() && m_active > 0) {
        --m_active;
    }
    for (qsizetype i = 0; i < m_queue.size(); ++i) {
        if (m_queue.at(i) == response) {
            m_queue.removeAt(i);
            break;
        }
    }
    // Do not recurse from a job that can finish synchronously.
    QTimer::singleShot(0, this, &DownloadsThumbnailProvider::startNext);
}

void DownloadsThumbnailProvider::startNext()
{
    while (m_active < kMaxActiveJobs) {
        DownloadsThumbnailResponse *next = nullptr;
        for (const QPointer<DownloadsThumbnailResponse> &response : std::as_const(m_queue)) {
            if (response && !response->wasStarted()) {
                next = response;
                break;
            }
        }
        if (!next) {
            break;
        }
        ++m_active;
        next->start();
    }
}

} // namespace kdockw

#include "downloadsthumbnailprovider.moc"
