// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QJsonArray>
#include <QStringList>
#include <QUrlQuery>
#include "update/updatecheckschedule.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QUrl>

#include <optional>

class KDockWSettings;
class QNetworkReply;

namespace kdockw
{

enum class UpdateChannel : int {
    Stable = 0,
    Beta = 1,
};

/// True for a valid SemVer prerelease that is a public beta.N or rc.N release.
[[nodiscard]] bool isPublicPrereleaseVersion(const QString &version);
/// True when the version is a stable or public beta/RC release without build
/// metadata, i.e. a version that may have a KDockW GitHub release tag.
[[nodiscard]] bool isAllowedReleaseVersion(const QString &version, UpdateChannel channel);
/// Prefix a version with ``v`` for display; empty input stays empty.
[[nodiscard]] QString releaseDisplayVersion(const QString &version);

struct StableRelease {
    QString version;
    QUrl url;
};

struct ReleaseCatalogResult {
    bool valid = false;
    std::optional<StableRelease> latest;
    QString error;
};

/// Parse a SemVer version (optional ``v`` prefix, prerelease and build
/// metadata) and compare by SemVer 2.0.0 precedence. The internal ``-dev``
/// suffix sorts below every public prerelease. Build metadata is ignored.
[[nodiscard]] bool isValidInstalledVersion(const QString &version);
[[nodiscard]] std::optional<int> compareVersions(const QString &left, const QString &right);

/// Validate a GitHub Releases API array and select the newest KDockW release
/// allowed by @p channel, regardless of the order returned by GitHub. Drafts,
/// malformed/arbitrary tags, and releases whose prerelease flag disagrees with
/// the tag are ignored. Stable accepts only stable tags; Beta accepts stable,
/// beta.N and rc.N tags.
[[nodiscard]] ReleaseCatalogResult parseReleaseCatalog(const QByteArray &json,
                                                       UpdateChannel channel = UpdateChannel::Stable);
[[nodiscard]] QUrl canonicalReleaseUrl(const QString &version);

class ReleaseUpdateChecker final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool automaticChecksEnabled READ automaticChecksEnabled WRITE setAutomaticChecksEnabled NOTIFY automaticChecksEnabledChanged)
    Q_PROPERTY(bool notificationsEnabled READ notificationsEnabled WRITE setNotificationsEnabled NOTIFY notificationsEnabledChanged)
    Q_PROPERTY(bool checking READ checking NOTIFY statusChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusChanged)
    Q_PROPERTY(QString statusDetail READ statusDetail NOTIFY statusChanged)
    Q_PROPERTY(QString installedVersion READ installedVersion CONSTANT)
    Q_PROPERTY(QString latestReleaseVersion READ latestReleaseVersion NOTIFY releaseChanged)
    Q_PROPERTY(QUrl latestReleaseUrl READ latestReleaseUrl NOTIFY releaseChanged)
    Q_PROPERTY(bool updateAvailable READ updateAvailable NOTIFY releaseChanged)
    Q_PROPERTY(QString latestReleaseDisplayVersion READ latestReleaseDisplayVersion NOTIFY releaseChanged)
    Q_PROPERTY(bool latestReleasePrerelease READ latestReleasePrerelease NOTIFY releaseChanged)
    Q_PROPERTY(int updateChannel READ updateChannel WRITE setUpdateChannel NOTIFY updateChannelChanged)
    Q_PROPERTY(QString lastSuccessfulCheck READ lastSuccessfulCheck NOTIFY lastSuccessfulCheckChanged)
    Q_PROPERTY(bool diagnosticMode READ diagnosticMode CONSTANT)
    Q_PROPERTY(QString diagnosticReleaseVersion READ diagnosticReleaseVersion NOTIFY diagnosticReleaseVersionChanged)
    Q_PROPERTY(QString diagnosticFirstReleaseVersion READ diagnosticFirstReleaseVersion CONSTANT)
    Q_PROPERTY(QString diagnosticNextReleaseVersion READ diagnosticNextReleaseVersion CONSTANT)
    Q_PROPERTY(QString diagnosticReleaseOpenLogPath READ diagnosticReleaseOpenLogPath CONSTANT)

public:
    enum Status {
        NotChecked,
        Checking,
        UpToDate,
        UpdateAvailable,
        Failed,
    };
    Q_ENUM(Status)

    explicit ReleaseUpdateChecker(KDockWSettings *settings,
                                  QString installedVersion = QStringLiteral(KDOCKW_VERSION_STRING),
                                  QUrl apiEndpoint = releasesApiUrl(),
                                  QObject *parent = nullptr,
                                  int transferTimeoutMs = 15000,
                                  bool diagnosticTestMode = false,
                                  QString diagnosticReleaseOpenLogPath = {});
    ~ReleaseUpdateChecker() override;

    [[nodiscard]] static QUrl releasesApiUrl();
    [[nodiscard]] bool automaticChecksEnabled() const;
    void setAutomaticChecksEnabled(bool enabled);
    [[nodiscard]] bool notificationsEnabled() const;
    void setNotificationsEnabled(bool enabled);
    [[nodiscard]] bool checking() const;
    [[nodiscard]] Status status() const;
    [[nodiscard]] QString statusMessage() const;
    [[nodiscard]] QString statusDetail() const;
    [[nodiscard]] QString installedVersion() const;
    [[nodiscard]] QString latestReleaseVersion() const;
    [[nodiscard]] QUrl latestReleaseUrl() const;
    [[nodiscard]] bool updateAvailable() const;
    [[nodiscard]] QString latestReleaseDisplayVersion() const;
    [[nodiscard]] bool latestReleasePrerelease() const;
    [[nodiscard]] int updateChannel() const;
    void setUpdateChannel(int channel);
    [[nodiscard]] QString lastSuccessfulCheck() const;
    [[nodiscard]] bool diagnosticMode() const;
    [[nodiscard]] QString diagnosticReleaseVersion() const;
    [[nodiscard]] QString diagnosticFirstReleaseVersion() const;
    [[nodiscard]] QString diagnosticNextReleaseVersion() const;
    [[nodiscard]] QString diagnosticReleaseOpenLogPath() const;

    Q_INVOKABLE void checkManually();
    Q_INVOKABLE void openReleasePage();
    void openReleasePageForVersion(const QString &version, const QUrl &url);
    Q_INVOKABLE void setDiagnosticReleaseVersion(const QString &version);

    /// Re-evaluates the automatic schedule. Called at startup and after system
    /// resume; also arms the single-shot timer that keeps checks running while
    /// the dock stays open.
    void checkAutomaticallyIfDue();

    /// The earliest time an automatic check may run, or a null value when
    /// automatic checks are disabled or a request is in flight. Exposed for
    /// deterministic scheduling tests and diagnostics.
    [[nodiscard]] QDateTime nextAutomaticCheckAt() const;

Q_SIGNALS:
    void automaticChecksEnabledChanged();
    void notificationsEnabledChanged();
    void statusChanged();
    void releaseChanged();
    void updateChannelChanged();
    void lastSuccessfulCheckChanged();
    void diagnosticReleaseVersionChanged();
    void newReleaseAvailable(const QString &version, const QUrl &url);

private:
    enum class CheckOrigin {
        Automatic,
        Manual,
        ChannelChange,
    };

    void startCheck(CheckOrigin origin);
    void requestNextPage(bool firstPage);
    void scheduleAutomaticCheck();
    void scheduleTimerUntil(const QDateTime &dueAt);
    void consumeReplyData();
    void finishReply();
    void setStatus(Status status);
    void setStatusDetail(QString detail);
    void reportFailure(const QString &detail = {});
    void reportRateLimit(const QDateTime &retryAt);
    void acceptSuccessfulCheck(const std::optional<StableRelease> &release, const QByteArray &etag);
    void setCachedRelease(const std::optional<StableRelease> &release);
    void revalidateCachedRelease();
    [[nodiscard]] UpdateChannel effectiveUpdateChannel() const;
    [[nodiscard]] bool releaseAllowedForChannel(const QString &version) const;
    [[nodiscard]] QUrl releaseListRequestUrl() const;
    void maybeNotifyAboutRelease();
    void openValidatedReleasePage(const QUrl &url);
    [[nodiscard]] std::optional<QDateTime> storedDateTime(const QString &value) const;
    [[nodiscard]] std::optional<QDateTime> retryDeadline() const;
    void persistRetryAfter(QNetworkReply *reply);
    void persistRateLimitReset(QNetworkReply *reply);

private Q_SLOTS:
    void handlePrepareForSleep(bool sleeping);

private:
    KDockWSettings *m_settings;
    const QString m_installedVersion;
    const QUrl m_apiEndpoint;
    const bool m_diagnosticTestMode;
    const QString m_diagnosticReleaseOpenLogPath;
    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_reply;
    QTimer m_scheduleTimer;
    QByteArray m_response;
    QJsonArray m_catalogPages;
    QByteArray m_catalogETag;
    QUrl m_nextPageUrl;
    int m_pagesFetched = 0;
    qsizetype m_totalResponseBytes = 0;
    bool m_responseTooLarge = false;
    qint64 m_automaticIntervalSeconds = kAutomaticCheckIntervalSeconds;
    qint64 m_transientRetrySeconds = kTransientRetryIntervalSeconds;
    Status m_status = NotChecked;
    QString m_statusDetail;
    QString m_latestVersion;
    QUrl m_latestUrl;
    QString m_diagnosticReleaseVersion = QStringLiteral("0.3.1");
    QString m_diagnosticFirstReleaseVersion = QStringLiteral("0.3.1");
    QString m_diagnosticNextReleaseVersion = QStringLiteral("0.3.2");
};

} // namespace kdockw
