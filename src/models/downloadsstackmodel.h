// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#pragma once

#include <QAbstractListModel>
#include <QCollator>
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QHash>
#include <QMimeDatabase>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include <memory>

class QDirIterator;
class QFileInfo;

namespace kdockw
{

class DownloadProgressSource;

/**
 * Watches the XDG download directory and presents completed downloads.
 *
 * Temporary browser files (.crdownload, .part, …) are used only as an
 * activity signal. They are never shown as completed files. A download is
 * reported as finished only when such a temporary file disappears and the
 * matching final file exists. Unity LauncherEntry progress is accepted only
 * for known browser applications and only while temporary activity exists;
 * its percentage is presented as aggregate browser progress, never as the
 * progress of a specific file.
 */
class DownloadsStackModel final : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString directoryPath READ directoryPath WRITE setDirectoryPath NOTIFY directoryPathChanged)
    Q_PROPERTY(bool directoryExists READ directoryExists NOTIFY directoryExistsChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool activeDownload READ activeDownload NOTIFY downloadStateChanged)
    Q_PROPERTY(int activeDownloadCount READ activeDownloadCount NOTIFY downloadStateChanged)
    Q_PROPERTY(bool progressKnown READ progressKnown NOTIFY downloadStateChanged)
    /// Aggregate browser progress in the 0..1 range. Valid only while
    /// progressKnown is true.
    Q_PROPERTY(qreal progress READ progress NOTIFY downloadStateChanged)
    /// Human-readable browser name for aggregate progress, when known.
    Q_PROPERTY(QString progressSource READ progressSource NOTIFY downloadStateChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool truncated READ truncated NOTIFY itemsChanged)
    Q_PROPERTY(int sortMode READ sortMode WRITE setSortMode NOTIFY sortModeChanged)
    /// Up to three newest items for the Stack icon. Each entry contains
    /// display, fileUrl, iconName, thumbnailUrl, isDirectory and mimeType.
    Q_PROPERTY(QVariantList stackItems READ stackItems NOTIFY itemsChanged)

public:
    enum Role {
        NameRole = Qt::UserRole + 1,
        FileUrlRole,
        IconNameRole,
        IsDirectoryRole,
        IsImageRole,
        MimeTypeRole,
        ModifiedTimeRole,
        AddedTimeRole,
        AddedTimeReliableRole,
        SizeRole,
        ThumbnailUrlRole,
    };
    Q_ENUM(Role)

    enum SortMode {
        AddedFirst = 0,
        Name = 1,
        ModifiedFirst = 2,
        Type = 3,
    };
    Q_ENUM(SortMode)

    explicit DownloadsStackModel(DownloadProgressSource *progressSource = nullptr, QObject *parent = nullptr);
    ~DownloadsStackModel() override;

    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] QString directoryPath() const;
    [[nodiscard]] bool directoryExists() const;
    [[nodiscard]] bool loading() const;
    [[nodiscard]] bool activeDownload() const;
    [[nodiscard]] int activeDownloadCount() const;
    [[nodiscard]] bool progressKnown() const;
    [[nodiscard]] qreal progress() const;
    [[nodiscard]] QString progressSource() const;
    [[nodiscard]] QString errorMessage() const;
    [[nodiscard]] int count() const;
    [[nodiscard]] bool truncated() const;
    [[nodiscard]] int sortMode() const;
    [[nodiscard]] QVariantList stackItems() const;

    void setDirectoryPath(const QString &path);
    void setSortMode(int mode);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool openItem(int row);
    Q_INVOKABLE bool openContainingFolder(int row);
    Q_INVOKABLE bool openDownloadsFolder();
    Q_INVOKABLE void clearError();
    /// Roles for one row as a map, for compact JS-driven layouts such as Fan.
    Q_INVOKABLE QVariantMap itemData(int row) const;

Q_SIGNALS:
    void directoryPathChanged();
    void directoryExistsChanged();
    void loadingChanged();
    void downloadStateChanged();
    void errorMessageChanged();
    void countChanged();
    void sortModeChanged();
    void itemsChanged();
    void itemOpenFailed(const QString &message);
    /// Emitted at most once per detected finished download, never during the
    /// initial scan, and never for a cancelled temporary file.
    void downloadCompleted(const QString &fileName);

private:
    struct Item {
        QString name;
        QUrl url;
        QString iconName;
        QString mimeType;
        bool isDirectory = false;
        bool isImage = false;
        QDateTime modifiedTime;
        QDateTime addedTime;
        bool addedTimeReliable = false;
        qint64 size = 0;
    };

    void setDirectoryExists(bool exists);
    void setLoading(bool loading);
    void setErrorMessage(const QString &message);
    void updateWatcher();
    void scheduleScan();
    void startScan();
    void processScanBatch();
    void finishScan();
    void finishMissingDirectory();
    void sortItems(QVector<Item> &items) const;
    [[nodiscard]] int compareNames(const QString &left, const QString &right) const;
    void recomputeDownloadState();
    void openUrl(const QUrl &url, const QString &mimeType);
    [[nodiscard]] QVariantMap itemMap(const Item &item) const;
    [[nodiscard]] QString thumbnailUrl(const Item &item) const;
    [[nodiscard]] static bool isTemporaryDownload(const QString &name);
    [[nodiscard]] static QString finalNameForTemporary(const QString &name);
    [[nodiscard]] static bool itemsEqual(const QVector<Item> &left, const QVector<Item> &right);
    [[nodiscard]] static QString systemDownloadPath();

private Q_SLOTS:
    void handleProgressRevisionChanged();

private:
    QString m_directoryPath;
    QFileSystemWatcher m_watcher;
    QTimer m_rescanTimer;
    QTimer m_scanTimer;
    QTimer m_watchFallbackTimer;
    std::unique_ptr<QDirIterator> m_scanIterator;
    QVector<Item> m_scanItems;
    QSet<QString> m_scanTemporaryFiles;
    QSet<QString> m_scanStableNames;
    bool m_scanTruncated = false;
    bool m_restartScan = false;
    QVector<Item> m_items;
    QSet<QString> m_previousStableFiles;
    QSet<QString> m_previousTemporaryFiles;
    QSet<QString> m_announcedCompletions;
    QHash<QString, QDateTime> m_firstSeen;
    QMimeDatabase m_mimeDatabase;
    QCollator m_collator;
    DownloadProgressSource *m_progressProvider = nullptr;
    QPointer<QObject> m_progressNotifier;
    int m_sortMode = AddedFirst;
    bool m_directoryExists = false;
    bool m_loading = false;
    bool m_activeDownload = false;
    int m_activeDownloadCount = 0;
    bool m_progressKnown = false;
    qreal m_progress = 0.0;
    QString m_progressSource;
    QString m_errorMessage;
    bool m_truncated = false;
    bool m_hasScanned = false;
};

} // namespace kdockw
