// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#include "downloadsstackmodel.h"

#include "utils/launchenvironment.h"

#include "config/applicationconfig.h"
#include "downloadprogresssource.h"

#include <KIO/Global>
#include <KIO/OpenFileManagerWindowJob>
#include <KIO/OpenUrlJob>
#include <KIO/PreviewJob>
#include <KJob>
#include <KLocalizedString>

#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QMimeType>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrlQuery>

#include <algorithm>
#include <cmath>

Q_LOGGING_CATEGORY(lcDownloadsStack, "kdockw.downloadsstack")

namespace kdockw
{
namespace
{

constexpr int kScanBatchSize = 48;
constexpr qint64 kScanBatchBudgetMs = 8;
constexpr int kMaxVisibleItems = 800;
constexpr int kMaxScannedEntries = 20000;
constexpr int kWatchFallbackIntervalMs = 12000;
// A hidden Yandex temp file is only activity while it is being written. Old
// interrupted temp files must not leave the progress indicator active forever.
constexpr qint64 kHiddenTemporaryFreshnessSeconds = 3600;

struct BrowserProgress {
    QString appId;
    QString name;
    int percent = 0;
};

QStringList temporarySuffixes()
{
    return {
        QStringLiteral(".crdownload"),
        QStringLiteral(".part"),
        QStringLiteral(".partial"),
        QStringLiteral(".download"),
        QStringLiteral(".opdownload"),
        QStringLiteral(".aria2"),
        QStringLiteral(".!ut"),
        QStringLiteral(".~"),
    };
}

bool isKnownBrowser(const QString &appId)
{
    static const QStringList markers{
        QStringLiteral("yandex-browser"),
        QStringLiteral("ru.yandex.desktop.browser"),
        QStringLiteral("firefox"),
        QStringLiteral("chromium"),
        QStringLiteral("google-chrome"),
        QStringLiteral("chrome"),
        QStringLiteral("opera"),
        QStringLiteral("brave"),
        QStringLiteral("vivaldi"),
        QStringLiteral("microsoft-edge"),
        QStringLiteral("epiphany"),
        QStringLiteral("falkon"),
    };
    const QString id = appId.toLower();
    return std::any_of(markers.cbegin(), markers.cend(), [&id](const QString &marker) {
        return id.contains(marker);
    });
}

bool isHiddenBrowserTemporary(const QString &name)
{
    if (!name.startsWith(QLatin1Char('.'))) {
        return false;
    }
    // Yandex Browser writes ".<desktop-file-base>.<6 random chars>" in the
    // destination directory and renames it to the final name on completion.
    // The desktop base does not contain a download suffix, so the suffix list
    // alone cannot recognize this activity.
    static const QRegularExpression pattern(QStringLiteral(R"(^\.(?<app>[A-Za-z0-9._-]+)\.[A-Za-z0-9]{6}$)"),
                                            QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = pattern.match(name);
    return match.hasMatch() && isKnownBrowser(match.captured(QStringLiteral("app")));
}

bool isOpaqueBrowserTemporary(const QString &name)
{
    // Chromium's localized "Unconfirmed <id>.~" file also hides the final
    // name until the download is confirmed and renamed.
    return isHiddenBrowserTemporary(name)
        || name.endsWith(QLatin1String(".~"), Qt::CaseInsensitive);
}

bool isPreviewableMimeType(const QString &mimeType)
{    if (mimeType.isEmpty() || mimeType == QLatin1String("inode/directory")) {
        return false;
    }
    static const QStringList supported = KIO::PreviewJob::supportedMimeTypes();
    for (const QString &pattern : supported) {
        if (pattern.endsWith(QLatin1String("/*"))) {
            if (mimeType.startsWith(pattern.left(pattern.size() - 1))) {
                return true;
            }
        } else if (mimeType == pattern) {
            return true;
        }
    }
    return false;
}

} // namespace

DownloadsStackModel::DownloadsStackModel(DownloadProgressSource *progressSource, QObject *parent)
    : QAbstractListModel(parent)
    , m_progressProvider(progressSource)
    , m_progressNotifier(progressSource ? progressSource->progressNotifier() : nullptr)
{
    m_collator.setCaseSensitivity(Qt::CaseInsensitive);
    m_collator.setNumericMode(true);

    m_directoryPath = systemDownloadPath();

    m_rescanTimer.setSingleShot(true);
    m_rescanTimer.setInterval(250);
    connect(&m_rescanTimer, &QTimer::timeout, this, &DownloadsStackModel::startScan);

    m_scanTimer.setSingleShot(true);
    m_scanTimer.setInterval(0);
    connect(&m_scanTimer, &QTimer::timeout, this, &DownloadsStackModel::processScanBatch);

    m_watchFallbackTimer.setInterval(kWatchFallbackIntervalMs);
    connect(&m_watchFallbackTimer, &QTimer::timeout, this, [this] {
        if (!m_loading) {
            scheduleScan();
        }
    });

    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString &path) {
        if (path == m_directoryPath) {
            const bool exists = QFileInfo(m_directoryPath).isDir();
            if (exists != m_directoryExists) {
                setDirectoryExists(exists);
                updateWatcher();
            }
        } else if (path == QFileInfo(m_directoryPath).absolutePath() && !m_directoryExists) {
            // The download directory was recreated in a watched parent.
            updateWatcher();
        }
        scheduleScan();
    });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] {
        scheduleScan();
    });

    if (m_progressNotifier) {
        connect(m_progressNotifier, SIGNAL(revisionChanged()), this, SLOT(handleProgressRevisionChanged()));
    }

    updateWatcher();
    QTimer::singleShot(0, this, &DownloadsStackModel::startScan);
}

DownloadsStackModel::~DownloadsStackModel() = default;

QString DownloadsStackModel::systemDownloadPath()
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    // Visual/automated review may point the widget at a temporary directory
    // without changing the owner's XDG user directories.
    const QString diagnosticOverride = diagnosticDownloadsDirectory();
    if (!diagnosticOverride.isEmpty()) {
        return diagnosticOverride;
    }
#endif
    const QString path = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    return path.isEmpty() ? QString{} : QDir::cleanPath(path);
}

QString DownloadsStackModel::directoryPath() const
{
    return m_directoryPath;
}

bool DownloadsStackModel::directoryExists() const
{
    return m_directoryExists;
}

bool DownloadsStackModel::loading() const
{
    return m_loading;
}

bool DownloadsStackModel::activeDownload() const
{
    return m_activeDownload;
}

int DownloadsStackModel::activeDownloadCount() const
{
    return m_activeDownloadCount;
}

bool DownloadsStackModel::progressKnown() const
{
    return m_progressKnown;
}

qreal DownloadsStackModel::progress() const
{
    return m_progress;
}

QString DownloadsStackModel::progressSource() const
{
    return m_progressSource;
}

QString DownloadsStackModel::errorMessage() const
{
    return m_errorMessage;
}

int DownloadsStackModel::count() const
{
    return m_items.size();
}

bool DownloadsStackModel::truncated() const
{
    return m_truncated;
}

int DownloadsStackModel::sortMode() const
{
    return m_sortMode;
}

int DownloadsStackModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_items.size();
}

QVariant DownloadsStackModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }

    const Item &item = m_items.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return item.name;
    case FileUrlRole:
        return item.url;
    case IconNameRole:
        return item.iconName;
    case IsDirectoryRole:
        return item.isDirectory;
    case IsImageRole:
        return item.isImage;
    case MimeTypeRole:
        return item.mimeType;
    case ModifiedTimeRole:
        return item.modifiedTime;
    case AddedTimeRole:
        return item.addedTime;
    case AddedTimeReliableRole:
        return item.addedTimeReliable;
    case SizeRole:
        return item.size;
    case ThumbnailUrlRole:
        return thumbnailUrl(item);
    default:
        return {};
    }
}

QHash<int, QByteArray> DownloadsStackModel::roleNames() const
{
    return {
        {Qt::DisplayRole, "display"},
        {NameRole, "name"},
        {FileUrlRole, "fileUrl"},
        {IconNameRole, "iconName"},
        {IsDirectoryRole, "isDirectory"},
        {IsImageRole, "isImage"},
        {MimeTypeRole, "mimeType"},
        {ModifiedTimeRole, "modifiedTime"},
        {AddedTimeRole, "addedTime"},
        {AddedTimeReliableRole, "addedTimeReliable"},
        {SizeRole, "size"},
        {ThumbnailUrlRole, "thumbnailUrl"},
    };
}

void DownloadsStackModel::setDirectoryPath(const QString &path)
{
    const QString normalized = path.isEmpty() ? QString{} : QDir::cleanPath(path);
    if (m_directoryPath == normalized) {
        return;
    }

    m_rescanTimer.stop();
    m_scanTimer.stop();
    m_scanIterator.reset();
    m_restartScan = false;
    m_scanItems.clear();
    m_scanTemporaryFiles.clear();
    m_scanStableNames.clear();
    m_scanTruncated = false;
    m_hasScanned = false;
    m_previousStableFiles.clear();
    m_previousTemporaryFiles.clear();
    m_announcedCompletions.clear();
    m_firstSeen.clear();

    if (!m_items.isEmpty()) {
        beginResetModel();
        m_items.clear();
        endResetModel();
        Q_EMIT countChanged();
        Q_EMIT itemsChanged();
    }
    m_truncated = false;

    m_directoryPath = normalized;
    Q_EMIT directoryPathChanged();

    setLoading(false);
    updateWatcher();
    scheduleScan();
}

void DownloadsStackModel::setSortMode(int mode)
{
    if (mode < AddedFirst || mode > Type || mode == m_sortMode) {
        return;
    }
    m_sortMode = mode;
    Q_EMIT sortModeChanged();
    if (m_items.isEmpty()) {
        return;
    }
    QVector<Item> sorted = m_items;
    sortItems(sorted);
    if (itemsEqual(sorted, m_items)) {
        return;
    }
    beginResetModel();
    m_items = std::move(sorted);
    endResetModel();
    Q_EMIT itemsChanged();
}

QVariantList DownloadsStackModel::stackItems() const
{
    QVariantList result;
    const qsizetype count = std::min<qsizetype>(3, m_items.size());
    result.reserve(count);
    for (qsizetype i = 0; i < count; ++i) {
        result.append(itemMap(m_items.at(i)));
    }
    return result;
}

void DownloadsStackModel::refresh()
{
    scheduleScan();
}

bool DownloadsStackModel::openItem(int row)
{
    if (row < 0 || row >= m_items.size()) {
        return false;
    }
    openUrl(m_items.at(row).url, m_items.at(row).mimeType);
    return true;
}

bool DownloadsStackModel::openContainingFolder(int row)
{
    if (row < 0 || row >= m_items.size()) {
        return false;
    }
    auto *job = KIO::highlightInFileManager({m_items.at(row).url});
    connect(job, &KJob::result, this, [this, job](KJob *) {
        if (job->error() != KJob::NoError) {
            setErrorMessage(i18n("Could not open the file manager"));
        }
    });
    return true;
}

bool DownloadsStackModel::openDownloadsFolder()
{
    if (!m_directoryExists || m_directoryPath.isEmpty()) {
        setErrorMessage(i18n("The Downloads folder is not available"));
        return false;
    }
    openUrl(QUrl::fromLocalFile(m_directoryPath), QStringLiteral("inode/directory"));
    return true;
}

void DownloadsStackModel::clearError()
{
    setErrorMessage({});
}

QVariantMap DownloadsStackModel::itemData(int row) const
{
    if (row < 0 || row >= m_items.size()) {
        return {};
    }
    return itemMap(m_items.at(row));
}

void DownloadsStackModel::setDirectoryExists(bool exists)
{
    if (m_directoryExists == exists) {
        return;
    }
    m_directoryExists = exists;
    Q_EMIT directoryExistsChanged();
}

void DownloadsStackModel::setLoading(bool loading)
{
    if (m_loading == loading) {
        return;
    }
    m_loading = loading;
    Q_EMIT loadingChanged();
}

void DownloadsStackModel::setErrorMessage(const QString &message)
{
    if (m_errorMessage == message) {
        return;
    }
    m_errorMessage = message;
    Q_EMIT errorMessageChanged();
}

void DownloadsStackModel::updateWatcher()
{
    const QStringList watchedFiles = m_watcher.files();
    const QStringList watchedDirectories = m_watcher.directories();
    if (!watchedFiles.isEmpty()) {
        m_watcher.removePaths(watchedFiles);
    }
    if (!watchedDirectories.isEmpty()) {
        m_watcher.removePaths(watchedDirectories);
    }

    bool watched = false;
    if (m_directoryPath.isEmpty()) {
        m_watchFallbackTimer.stop();
        return;
    }

    const QFileInfo directoryInfo(m_directoryPath);
    if (directoryInfo.isDir()) {
        watched = m_watcher.addPath(m_directoryPath);
        setDirectoryExists(true);
    } else {
        setDirectoryExists(false);
        const QFileInfo parentInfo(directoryInfo.absolutePath());
        if (parentInfo.isDir()) {
            watched = m_watcher.addPath(parentInfo.absoluteFilePath());
        }
    }

    if (watched) {
        m_watchFallbackTimer.stop();
    } else {
        // Some inotify configurations cannot watch this path. The fallback
        // only exists for that failure mode and for a missing directory.
        m_watchFallbackTimer.start();
    }
}

void DownloadsStackModel::scheduleScan()
{
    if (m_directoryPath.isEmpty()) {
        return;
    }
    if (m_scanIterator) {
        m_restartScan = true;
        return;
    }
    m_rescanTimer.start();
}

void DownloadsStackModel::startScan()
{
    if (m_scanIterator) {
        m_restartScan = true;
        return;
    }
    if (m_directoryPath.isEmpty()) {
        finishMissingDirectory();
        setErrorMessage(i18n("The Downloads folder could not be found"));
        return;
    }

    const QFileInfo directoryInfo(m_directoryPath);
    const bool exists = directoryInfo.isDir();
    setDirectoryExists(exists);
    if (!exists) {
        updateWatcher();
        finishMissingDirectory();
        return;
    }

    setErrorMessage({});
    setLoading(true);
    m_scanItems.clear();
    m_scanTemporaryFiles.clear();
    m_scanStableNames.clear();
    m_scanTruncated = false;
    m_restartScan = false;
    m_scanIterator = std::make_unique<QDirIterator>(m_directoryPath,
                                                    QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Readable | QDir::Hidden,
                                                    QDirIterator::NoIteratorFlags);
    m_scanTimer.start();
}

void DownloadsStackModel::processScanBatch()
{
    if (!m_scanIterator) {
        return;
    }

    QElapsedTimer budget;
    budget.start();
    int processed = 0;
    int scanned = 0;

    while (m_scanIterator->hasNext()) {
        const QString path = m_scanIterator->next();
        ++scanned;
        ++processed;
        const QFileInfo info(path);
        const QString name = info.fileName();
        bool temporary = isTemporaryDownload(name);
        if (temporary && isOpaqueBrowserTemporary(name)) {
            const qint64 age = info.lastModified().toUTC()
                .secsTo(QDateTime::currentDateTimeUtc());
            if (age > kHiddenTemporaryFreshnessSeconds) {
                temporary = false;
            }
        }
        if (temporary) {
            m_scanTemporaryFiles.insert(name);
            const QString finalName = finalNameForTemporary(name);
            if (!finalName.isEmpty()) {
                m_announcedCompletions.remove(finalName);
            }
        } else {
            m_scanStableNames.insert(name);
            if (!name.startsWith(QLatin1Char('.')) && m_scanItems.size() < kMaxVisibleItems) {
                Item item;
                item.name = name;
                item.url = QUrl::fromLocalFile(path);
                item.isDirectory = info.isDir();
                const QMimeType mime = info.isDir()
                    ? QMimeType()
                    : m_mimeDatabase.mimeTypeForFile(info, QMimeDatabase::MatchExtension);
                item.mimeType = info.isDir() ? QStringLiteral("inode/directory") : mime.name();
                if (item.isDirectory) {
                    item.iconName = KIO::iconNameForUrl(item.url);
                    if (item.iconName.isEmpty()) {
                        item.iconName = QStringLiteral("inode-directory");
                    }
                } else {
                    item.iconName = !mime.isValid() || mime.genericIconName().isEmpty()
                        ? QStringLiteral("application-octet-stream") : mime.genericIconName();
                }
                item.isImage = !item.isDirectory && item.mimeType.startsWith(QLatin1String("image/"));
                item.modifiedTime = info.lastModified();
                item.size = info.size();

                const QDateTime birthTime = info.birthTime();
                const bool reliableBirthTime = birthTime.isValid()
                    && birthTime.date().year() > 1970;
                if (!m_hasScanned) {
                    item.addedTime = reliableBirthTime ? birthTime : item.modifiedTime;
                    item.addedTimeReliable = reliableBirthTime;
                } else {
                    const auto firstSeen = m_firstSeen.constFind(name);
                    if (firstSeen != m_firstSeen.cend()) {
                        item.addedTime = *firstSeen;
                        item.addedTimeReliable = true;
                    } else if (!m_previousStableFiles.contains(name)) {
                        // A new name normally means a new download. Prefer the
                        // filesystem creation time when it is trustworthy so a
                        // rename does not look like a fresh download; fall back
                        // to first observation only when btime is unavailable.
                        const QDateTime observed = reliableBirthTime
                            ? birthTime : QDateTime::currentDateTimeUtc();
                        m_firstSeen.insert(name, observed);
                        item.addedTime = observed;
                        item.addedTimeReliable = true;
                    } else {
                        item.addedTime = reliableBirthTime ? birthTime : item.modifiedTime;
                        item.addedTimeReliable = reliableBirthTime;
                    }
                }
                if (!m_firstSeen.contains(name)) {
                    m_firstSeen.insert(name, item.addedTime);
                }
                m_scanItems.append(item);
            } else if (!name.startsWith(QLatin1Char('.'))) {
                m_scanTruncated = true;
            }
        }

        if (processed >= kScanBatchSize || budget.elapsed() >= kScanBatchBudgetMs || scanned >= kMaxScannedEntries) {
            break;
        }
    }

    if (scanned >= kMaxScannedEntries) {
        m_scanTruncated = true;
        m_scanIterator.reset();
        finishScan();
        return;
    }

    if (m_scanIterator->hasNext()) {
        m_scanTimer.start();
    } else {
        m_scanIterator.reset();
        finishScan();
    }
}

void DownloadsStackModel::finishScan()
{
    QVector<Item> sorted = m_scanItems;
    sortItems(sorted);

    const QSet<QString> currentTemporaryFiles = m_scanTemporaryFiles;
    const QSet<QString> currentStableNames = m_scanStableNames;
    const bool truncated = m_scanTruncated;

    // A completed file can disappear later (moved, deleted, or overwritten).
    // Keeping its marker forever would suppress a future genuine download of
    // the same name, so drop markers for files that no longer exist.
    for (auto it = m_announcedCompletions.begin(); it != m_announcedCompletions.end();) {
        if (!currentStableNames.contains(*it)) {
            it = m_announcedCompletions.erase(it);
        } else {
            ++it;
        }
    }

    QHash<QString, Item> previousItems;
    for (const Item &item : std::as_const(m_items)) {
        previousItems.insert(item.name, item);
    }
    QHash<QString, Item> currentItems;
    for (const Item &item : std::as_const(sorted)) {
        currentItems.insert(item.name, item);
    }

    QStringList completedFiles;
    if (m_hasScanned) {
        for (const QString &temporaryName : m_previousTemporaryFiles) {
            if (currentTemporaryFiles.contains(temporaryName)) {
                continue;
            }
            const QString finalName = finalNameForTemporary(temporaryName);
            if (finalName.isEmpty() || !currentStableNames.contains(finalName)) {
                // The temporary file disappeared without a final file: a
                // cancelled or failed download. Do not report success.
                continue;
            }
            const auto previous = previousItems.constFind(finalName);
            const auto current = currentItems.constFind(finalName);
            if (previous != previousItems.cend() && current != currentItems.cend()
                && previous->size == current->size
                && previous->modifiedTime == current->modifiedTime) {
                // The final name already existed and did not change. A browser
                // may have written a temporary copy over an existing file and
                // then failed or cancelled; do not animate that as completion.
                continue;
            }
            if (!m_announcedCompletions.contains(finalName)) {
                m_announcedCompletions.insert(finalName);
                completedFiles.append(finalName);
            }
        }

        // Yandex's hidden temporary name does not encode the final filename.
        // Its disappearance together with a newly appeared stable file is the
        // rename that completes the download. A disappearance without a new
        // file stays a cancellation.
        bool hiddenTemporaryDisappeared = false;
        for (const QString &temporaryName : m_previousTemporaryFiles) {
            if (!currentTemporaryFiles.contains(temporaryName)
                && isOpaqueBrowserTemporary(temporaryName)) {
                hiddenTemporaryDisappeared = true;
                break;
            }
        }
        if (hiddenTemporaryDisappeared) {
            for (const QString &name : currentStableNames) {
                if (name.startsWith(QLatin1Char('.'))
                    || m_previousStableFiles.contains(name)
                    || m_announcedCompletions.contains(name)) {
                    continue;
                }
                const auto item = currentItems.constFind(name);
                if (item != currentItems.cend() && !item->isDirectory) {
                    m_announcedCompletions.insert(name);
                    completedFiles.append(name);
                }
            }
        }
    }

    for (const QString &temporaryName : currentTemporaryFiles) {
        const QString finalName = finalNameForTemporary(temporaryName);
        if (!finalName.isEmpty()) {
            m_announcedCompletions.remove(finalName);
        }
    }

    for (auto it = m_firstSeen.begin(); it != m_firstSeen.end();) {
        if (!currentStableNames.contains(it.key()) && !currentTemporaryFiles.contains(it.key())) {
            it = m_firstSeen.erase(it);
        } else {
            ++it;
        }
    }

    const bool itemsDiffer = !itemsEqual(sorted, m_items) || truncated != m_truncated;
    const bool countDiffers = sorted.size() != m_items.size();
    if (itemsDiffer) {
        beginResetModel();
        m_items = std::move(sorted);
        m_truncated = truncated;
        endResetModel();
        Q_EMIT itemsChanged();
    } else {
        m_items = std::move(sorted);
        m_truncated = truncated;
    }
    m_previousStableFiles = currentStableNames;
    m_previousTemporaryFiles = currentTemporaryFiles;
    m_scanItems.clear();
    m_scanTemporaryFiles.clear();
    m_scanStableNames.clear();

    if (countDiffers) {
        Q_EMIT countChanged();
    }

    m_hasScanned = true;
    setLoading(false);
    recomputeDownloadState();

    if (!completedFiles.isEmpty()) {
        qCDebug(lcDownloadsStack) << "Detected completed download" << completedFiles;
        Q_EMIT downloadCompleted(completedFiles.constFirst());
    }

    if (m_restartScan) {
        m_restartScan = false;
        QTimer::singleShot(0, this, &DownloadsStackModel::startScan);
    }
}

void DownloadsStackModel::finishMissingDirectory()
{
    const bool hadItems = !m_items.isEmpty();
    if (hadItems) {
        beginResetModel();
        m_items.clear();
        endResetModel();
        Q_EMIT countChanged();
        Q_EMIT itemsChanged();
    }
    m_truncated = false;
    m_previousStableFiles.clear();
    m_previousTemporaryFiles.clear();
    m_announcedCompletions.clear();
    m_firstSeen.clear();
    m_hasScanned = true;
    setLoading(false);
    recomputeDownloadState();
}

int DownloadsStackModel::compareNames(const QString &left, const QString &right) const
{
    // QCollator's numeric mode is a no-op in the C locale used by test and
    // service environments. Compare digit runs explicitly so "2.txt" always
    // sorts before "10.txt", then delegate text runs to the locale collator.
    qsizetype leftIndex = 0;
    qsizetype rightIndex = 0;
    while (leftIndex < left.size() && rightIndex < right.size()) {
        const bool leftDigit = left.at(leftIndex).isDigit();
        const bool rightDigit = right.at(rightIndex).isDigit();
        if (leftDigit && rightDigit) {
            qsizetype leftEnd = leftIndex;
            while (leftEnd < left.size() && left.at(leftEnd).isDigit()) {
                ++leftEnd;
            }
            qsizetype rightEnd = rightIndex;
            while (rightEnd < right.size() && right.at(rightEnd).isDigit()) {
                ++rightEnd;
            }
            qsizetype leftSignificant = leftIndex;
            while (leftSignificant < leftEnd && left.at(leftSignificant) == QLatin1Char('0')) {
                ++leftSignificant;
            }
            qsizetype rightSignificant = rightIndex;
            while (rightSignificant < rightEnd && right.at(rightSignificant) == QLatin1Char('0')) {
                ++rightSignificant;
            }
            const qsizetype leftLength = leftEnd - leftSignificant;
            const qsizetype rightLength = rightEnd - rightSignificant;
            if (leftLength != rightLength) {
                return leftLength < rightLength ? -1 : 1;
            }
            const int digitCompare = QStringView(left).mid(leftSignificant, leftLength)
                                         .compare(QStringView(right).mid(rightSignificant, rightLength),
                                                  Qt::CaseSensitive);
            if (digitCompare != 0) {
                return digitCompare < 0 ? -1 : 1;
            }
            leftIndex = leftEnd;
            rightIndex = rightEnd;
            continue;
        }
        if (leftDigit != rightDigit) {
            return leftDigit ? -1 : 1;
        }
        qsizetype leftEnd = leftIndex;
        while (leftEnd < left.size() && !left.at(leftEnd).isDigit()) {
            ++leftEnd;
        }
        qsizetype rightEnd = rightIndex;
        while (rightEnd < right.size() && !right.at(rightEnd).isDigit()) {
            ++rightEnd;
        }
        const int textCompare = m_collator.compare(left.mid(leftIndex, leftEnd - leftIndex),
                                                   right.mid(rightIndex, rightEnd - rightIndex));
        if (textCompare != 0) {
            return textCompare;
        }
        leftIndex = leftEnd;
        rightIndex = rightEnd;
    }
    if (leftIndex < left.size()) {
        return 1;
    }
    if (rightIndex < right.size()) {
        return -1;
    }
    return 0;
}

void DownloadsStackModel::sortItems(QVector<Item> &items) const
{
    const auto byName = [this](const Item &left, const Item &right) {
        return compareNames(left.name, right.name) < 0;
    };
    const auto byDateDescending = [](const QDateTime &left, const QDateTime &right) {
        if (left == right) {
            return false;
        }
        return left > right;
    };

    switch (m_sortMode) {
    case Name:
        std::stable_sort(items.begin(), items.end(), [&](const Item &left, const Item &right) {
            if (left.isDirectory != right.isDirectory) {
                return left.isDirectory;
            }
            return byName(left, right);
        });
        break;
    case ModifiedFirst:
        std::stable_sort(items.begin(), items.end(), [&](const Item &left, const Item &right) {
            if (left.modifiedTime != right.modifiedTime) {
                return byDateDescending(left.modifiedTime, right.modifiedTime);
            }
            return byName(left, right);
        });
        break;
    case Type:
        std::stable_sort(items.begin(), items.end(), [&](const Item &left, const Item &right) {
            if (left.isDirectory != right.isDirectory) {
                return left.isDirectory;
            }
            if (left.mimeType != right.mimeType) {
                return m_collator.compare(left.mimeType, right.mimeType) < 0;
            }
            return byName(left, right);
        });
        break;
    case AddedFirst:
    default:
        std::stable_sort(items.begin(), items.end(), [&](const Item &left, const Item &right) {
            if (left.addedTime != right.addedTime) {
                return byDateDescending(left.addedTime, right.addedTime);
            }
            return byName(left, right);
        });
        break;
    }
}

void DownloadsStackModel::handleProgressRevisionChanged()
{
    recomputeDownloadState();
}

void DownloadsStackModel::recomputeDownloadState()
{
    const QSet<QString> &temporaryFiles = m_previousTemporaryFiles;
    const bool active = !temporaryFiles.isEmpty() && m_directoryExists;

    QVector<BrowserProgress> browserProgress;
    if (active && m_progressProvider) {
        const QVariantList entries = m_progressProvider->visibleProgressEntries();
        for (const QVariant &value : entries) {
            const QVariantMap entry = value.toMap();
            const QString appId = entry.value(QStringLiteral("appId")).toString();
            if (!isKnownBrowser(appId)) {
                continue;
            }
            BrowserProgress progress;
            progress.appId = appId;
            progress.name = entry.value(QStringLiteral("name")).toString();
            progress.percent = std::clamp(entry.value(QStringLiteral("progress")).toInt(), 0, 100);
            browserProgress.append(progress);
        }
    }

    const bool progressKnown = active && browserProgress.size() == 1;
    qreal progress = 0.0;
    QString source;
    if (progressKnown) {
        progress = browserProgress.constFirst().percent / 100.0;
        source = browserProgress.constFirst().name;
        if (source.isEmpty()) {
            source = browserProgress.constFirst().appId;
        }
    }

    const int activeCount = active ? temporaryFiles.size() : 0;
    const bool changed = active != m_activeDownload || activeCount != m_activeDownloadCount
        || progressKnown != m_progressKnown || std::abs(progress - m_progress) > 0.0001
        || source != m_progressSource;
    m_activeDownload = active;
    m_activeDownloadCount = activeCount;
    m_progressKnown = progressKnown;
    m_progress = progress;
    m_progressSource = source;
    if (changed) {
        Q_EMIT downloadStateChanged();
    }
}

QVariantMap DownloadsStackModel::itemMap(const Item &item) const
{
    return {
        {QStringLiteral("display"), item.name},
        {QStringLiteral("name"), item.name},
        {QStringLiteral("fileUrl"), item.url},
        {QStringLiteral("iconName"), item.iconName},
        {QStringLiteral("thumbnailUrl"), thumbnailUrl(item)},
        {QStringLiteral("isDirectory"), item.isDirectory},
        {QStringLiteral("mimeType"), item.mimeType},
        {QStringLiteral("size"), item.size},
        {QStringLiteral("modifiedTime"), item.modifiedTime},
        {QStringLiteral("addedTime"), item.addedTime},
        {QStringLiteral("addedTimeReliable"), item.addedTimeReliable},
    };
}

QString DownloadsStackModel::thumbnailUrl(const Item &item) const
{
    if (item.isDirectory || !isPreviewableMimeType(item.mimeType)) {
        return {};
    }
    const QString encoded = QString::fromLatin1(QUrl::toPercentEncoding(item.url.toString(QUrl::FullyEncoded)));
    return QStringLiteral("image://downloadsthumb/%1?v=%2")
        .arg(encoded, QString::number(item.modifiedTime.toSecsSinceEpoch()));
}

bool DownloadsStackModel::itemsEqual(const QVector<Item> &left, const QVector<Item> &right)
{
    if (left.size() != right.size()) {
        return false;
    }
    for (qsizetype i = 0; i < left.size(); ++i) {
        const Item &a = left.at(i);
        const Item &b = right.at(i);
        if (a.name != b.name || a.url != b.url || a.iconName != b.iconName || a.mimeType != b.mimeType
            || a.isDirectory != b.isDirectory || a.isImage != b.isImage || a.modifiedTime != b.modifiedTime
            || a.addedTime != b.addedTime || a.addedTimeReliable != b.addedTimeReliable || a.size != b.size) {
            return false;
        }
    }
    return true;
}

bool DownloadsStackModel::isTemporaryDownload(const QString &name)
{
    if (isHiddenBrowserTemporary(name)) {
        return true;
    }
    const QStringList suffixes = temporarySuffixes();
    return std::any_of(suffixes.cbegin(), suffixes.cend(), [&name](const QString &suffix) {
        return name.endsWith(suffix, Qt::CaseInsensitive);
    });
}

QString DownloadsStackModel::finalNameForTemporary(const QString &name)
{
    const QStringList suffixes = temporarySuffixes();
    for (const QString &suffix : suffixes) {
        if (name.endsWith(suffix, Qt::CaseInsensitive) && name.size() > suffix.size()) {
            return name.left(name.size() - suffix.size());
        }
    }
    return {};
}

void DownloadsStackModel::openUrl(const QUrl &url, const QString &mimeType)
{
    if (!url.isValid() || !url.isLocalFile()) {
        setErrorMessage(i18n("Could not open this item"));
        Q_EMIT itemOpenFailed(m_errorMessage);
        return;
    }
    auto *job = new KIO::OpenUrlJob(url, mimeType, this);
    // Downloaded executables and .desktop files must never run implicitly.
    job->setRunExecutables(false);
    job->setShowOpenOrExecuteDialog(false);
    connect(job, &KJob::result, this, [this, job](KJob *) {
        if (job->error() != KJob::NoError) {
            setErrorMessage(i18n("Could not open this item"));
            Q_EMIT itemOpenFailed(m_errorMessage);
        }
    });
    {
        LaunchEnvironment::ScopedProduction environment;
        job->start();
    }
}

} // namespace kdockw
