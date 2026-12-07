// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#include "releaseupdatechecker.h"

#include "config/applicationconfig.h"
#include "kdockw.h"
#include "updatecheckschedule.h"

#include <KConfigGroup>
#include <KLocalizedString>

#include <QDBusConnection>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLocale>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTimeZone>

#include <algorithm>
#include <array>

namespace kdockw
{
namespace
{

constexpr qsizetype kMaximumResponseSize = 1024 * 1024;
constexpr qsizetype kMaximumCatalogResponseSize = 5 * 1024 * 1024;
constexpr int kMaximumReleasePages = 5;
constexpr int kTransferTimeoutMs = 15000;
// Qt timers use a monotonic clock. Re-evaluating at least hourly bounds the
// delay after a wall-clock jump without polling the network.
constexpr qint64 kMaximumScheduleTimerMs = 60 * 60 * 1000;
const QRegularExpression kVersionCorePattern(QStringLiteral(R"(^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$)"));
const QRegularExpression kVersionIdentifierPattern(QStringLiteral(R"(^[0-9A-Za-z-]+$)"));
const QRegularExpression kReleaseLinkPattern(QStringLiteral(R"(<([^>]+)>\s*;\s*rel="next")"));

bool isNumericIdentifier(const QString &identifier);

struct ParsedVersion {
    std::array<QString, 3> components;
    QStringList prerelease;
    bool development = false;
    bool hasBuildMetadata = false;
};

std::optional<ParsedVersion> parseVersion(const QString &input)
{
    QString version = input.trimmed();
    if (version.startsWith(QLatin1Char('v')) && version.size() > 1 && version.at(1).isDigit()) {
        version.remove(0, 1);
    }

    QString coreAndPrerelease = version;
    bool hasBuildMetadata = false;
    const int plus = version.indexOf(QLatin1Char('+'));
    if (plus >= 0) {
        const QString build = version.mid(plus + 1);
        const QStringList buildIdentifiers = build.split(QLatin1Char('.'));
        if (build.isEmpty()) {
            return std::nullopt;
        }
        for (const QString &identifier : buildIdentifiers) {
            if (!kVersionIdentifierPattern.match(identifier).hasMatch()) {
                return std::nullopt;
            }
        }
        hasBuildMetadata = true;
        coreAndPrerelease = version.left(plus);
    }

    const int dash = coreAndPrerelease.indexOf(QLatin1Char('-'));
    const QString core = dash >= 0 ? coreAndPrerelease.left(dash) : coreAndPrerelease;
    const auto coreMatch = kVersionCorePattern.match(core);
    if (!coreMatch.hasMatch()) {
        return std::nullopt;
    }

    ParsedVersion parsed;
    parsed.components = {coreMatch.captured(1), coreMatch.captured(2), coreMatch.captured(3)};
    parsed.hasBuildMetadata = hasBuildMetadata;

    if (dash >= 0) {
        const QString prerelease = coreAndPrerelease.mid(dash + 1);
        if (prerelease.isEmpty()) {
            return std::nullopt;
        }
        const QStringList identifiers = prerelease.split(QLatin1Char('.'));
        for (const QString &identifier : identifiers) {
            if (!kVersionIdentifierPattern.match(identifier).hasMatch()) {
                return std::nullopt;
            }
            if (isNumericIdentifier(identifier) && identifier.size() > 1 && identifier.startsWith(QLatin1Char('0'))) {
                return std::nullopt;
            }
            parsed.prerelease.append(identifier);
        }
    }

    parsed.development = parsed.prerelease.size() == 1 && parsed.prerelease.first() == QLatin1String("dev");
    return parsed;
}

bool isNumericIdentifier(const QString &identifier)
{
    return !identifier.isEmpty()
        && std::all_of(identifier.cbegin(), identifier.cend(), [](QChar character) {
               return character >= QLatin1Char('0') && character <= QLatin1Char('9');
           });
}

int compareNumericComponent(const QString &left, const QString &right)
{
    if (left.size() != right.size()) {
        return left.size() < right.size() ? -1 : 1;
    }
    const int lexical = QString::compare(left, right, Qt::CaseSensitive);
    return lexical < 0 ? -1 : (lexical > 0 ? 1 : 0);
}

int comparePrereleaseIdentifiers(const QString &left, const QString &right)
{
    const bool leftNumeric = isNumericIdentifier(left);
    const bool rightNumeric = isNumericIdentifier(right);
    if (leftNumeric && rightNumeric) {
        return compareNumericComponent(left, right);
    }
    if (leftNumeric != rightNumeric) {
        return leftNumeric ? -1 : 1;
    }
    const int lexical = QString::compare(left, right, Qt::CaseSensitive);
    return lexical < 0 ? -1 : (lexical > 0 ? 1 : 0);
}

bool isSafeApiEndpoint(const QUrl &url)
{
    if (url == ReleaseUpdateChecker::releasesApiUrl()) {
        return true;
    }
    // Loopback endpoints are accepted only so automated tests can exercise
    // the real asynchronous HTTP client without contacting an external host.
    return url.scheme() == QLatin1String("http") && (url.host() == QLatin1String("127.0.0.1") || url.host() == QLatin1String("::1"));
}

bool isSameReleaseEndpoint(const QUrl &candidate, const QUrl &base)
{
    return candidate.isValid() && candidate.scheme() == base.scheme() && candidate.host() == base.host()
        && candidate.port() == base.port() && candidate.path() == base.path();
}

std::optional<QUrl> parseReleaseUrl(const QString &value, const QString &version)
{
    const QUrl url(value, QUrl::StrictMode);
    const QUrl expected = canonicalReleaseUrl(version);
    if (!url.isValid() || expected.isEmpty() || url != expected || !url.query().isEmpty() || !url.fragment().isEmpty()) {
        return std::nullopt;
    }
    return expected;
}

std::optional<QString> releaseVersionFromTag(const QString &tag)
{
    static const QString prefix = QStringLiteral("kdockw-v");
    if (!tag.startsWith(prefix)) {
        return std::nullopt;
    }
    const QString version = tag.mid(prefix.size());
    if (!isAllowedReleaseVersion(version, UpdateChannel::Beta)) {
        return std::nullopt;
    }
    return version;
}

QByteArray headerValue(QNetworkReply *reply, const QByteArray &name)
{
    return reply->rawHeader(name).trimmed();
}

bool isRateLimitResponse(int statusCode, QNetworkReply *reply, const QByteArray &body)
{
    if (statusCode == 429) {
        return true;
    }
    if (statusCode != 403) {
        return false;
    }
    if (headerValue(reply, QByteArrayLiteral("X-RateLimit-Remaining")) == QByteArrayLiteral("0")) {
        return true;
    }
    if (!headerValue(reply, QByteArrayLiteral("Retry-After")).isEmpty()) {
        return true;
    }
    bool resetOk = false;
    const qint64 reset = headerValue(reply, QByteArrayLiteral("X-RateLimit-Reset")).toLongLong(&resetOk);
    if (resetOk && reset > QDateTime::currentDateTimeUtc().toSecsSinceEpoch()) {
        return true;
    }
    const QByteArray lowered = body.toLower();
    return lowered.contains(QByteArrayLiteral("rate limit")) || lowered.contains(QByteArrayLiteral("abuse detection"));
}

/// Parse Retry-After seconds or an HTTP-date, then X-RateLimit-Reset, and keep
/// the latest usable server deadline. Invalid values are ignored.
std::optional<QDateTime> parseServerRetryDeadline(QNetworkReply *reply, const QDateTime &now)
{
    std::optional<QDateTime> deadline;
    const auto consider = [&deadline, &now](const QDateTime &candidate) {
        if (!candidate.isValid() || candidate <= now) {
            return;
        }
        if (now.secsTo(candidate) > kMaximumServerRetryHorizonSeconds) {
            return;
        }
        if (!deadline || candidate > *deadline) {
            deadline = candidate.toUTC();
        }
    };

    const QByteArray retryAfter = headerValue(reply, QByteArrayLiteral("Retry-After"));
    bool isSeconds = false;
    const qint64 seconds = retryAfter.toLongLong(&isSeconds);
    if (isSeconds) {
        consider(now.addSecs(seconds));
    } else if (!retryAfter.isEmpty()) {
        // HTTP-date uses the IMF-fixdate form with a literal "GMT" zone.
        // Qt's RFC 2822 parser expects a numeric zone, so normalize only that
        // suffix before parsing.
        QString retryDate = QString::fromLatin1(retryAfter);
        if (retryDate.endsWith(QLatin1String(" GMT"), Qt::CaseInsensitive)) {
            retryDate.chop(4);
            retryDate += QLatin1String(" +0000");
        }
        consider(QDateTime::fromString(retryDate, Qt::RFC2822Date).toUTC());
    }

    bool resetOk = false;
    const qint64 reset = headerValue(reply, QByteArrayLiteral("X-RateLimit-Reset")).toLongLong(&resetOk);
    if (resetOk) {
        consider(QDateTime::fromSecsSinceEpoch(reset, QTimeZone::UTC));
    }
    return deadline;
}

} // namespace

bool isPublicPrereleaseVersion(const QString &version)
{
    const auto parsed = parseVersion(version);
    if (!parsed || parsed->hasBuildMetadata || parsed->prerelease.size() != 2) {
        return false;
    }
    const QString kind = parsed->prerelease.at(0);
    const QString number = parsed->prerelease.at(1);
    return (kind == QLatin1String("beta") || kind == QLatin1String("rc")) && isNumericIdentifier(number);
}

bool isAllowedReleaseVersion(const QString &version, UpdateChannel channel)
{
    const auto parsed = parseVersion(version);
    if (!parsed || parsed->hasBuildMetadata) {
        return false;
    }
    if (parsed->prerelease.isEmpty()) {
        return true;
    }
    if (parsed->development || !isPublicPrereleaseVersion(version)) {
        return false;
    }
    return channel == UpdateChannel::Beta;
}

QString releaseDisplayVersion(const QString &version)
{
    if (version.isEmpty() || version.startsWith(QLatin1Char('v'))) {
        return version;
    }
    return QLatin1Char('v') + version;
}

bool isValidInstalledVersion(const QString &version)
{
    return parseVersion(version).has_value();
}

std::optional<int> compareVersions(const QString &left, const QString &right)
{
    const auto lhs = parseVersion(left);
    const auto rhs = parseVersion(right);
    if (!lhs || !rhs) {
        return std::nullopt;
    }
    for (size_t i = 0; i < lhs->components.size(); ++i) {
        const int comparison = compareNumericComponent(lhs->components[i], rhs->components[i]);
        if (comparison != 0) {
            return comparison;
        }
    }

    if (lhs->prerelease.isEmpty() || rhs->prerelease.isEmpty()) {
        if (lhs->prerelease.isEmpty() && rhs->prerelease.isEmpty()) {
            return 0;
        }
        return lhs->prerelease.isEmpty() ? 1 : -1;
    }
    if (lhs->development != rhs->development) {
        return lhs->development ? -1 : 1;
    }

    const qsizetype count = std::min(lhs->prerelease.size(), rhs->prerelease.size());
    for (qsizetype i = 0; i < count; ++i) {
        const int comparison = comparePrereleaseIdentifiers(lhs->prerelease.at(i), rhs->prerelease.at(i));
        if (comparison != 0) {
            return comparison;
        }
    }
    if (lhs->prerelease.size() == rhs->prerelease.size()) {
        return 0;
    }
    return lhs->prerelease.size() < rhs->prerelease.size() ? -1 : 1;
}

QUrl canonicalReleaseUrl(const QString &version)
{
    if (!isAllowedReleaseVersion(version, UpdateChannel::Beta)) {
        return {};
    }
    QString normalized = version;
    if (normalized.startsWith(QLatin1Char('v'))) {
        normalized.remove(0, 1);
    }
    return QUrl(QStringLiteral("https://github.com/thicking/kdockw/releases/tag/kdockw-v%1").arg(normalized));
}

ReleaseCatalogResult parseReleaseCatalog(const QByteArray &json, UpdateChannel channel)
{
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isArray()) {
        return {false, std::nullopt, QStringLiteral("Invalid JSON release catalog")};
    }

    std::optional<StableRelease> latest;
    for (const QJsonValue &value : document.array()) {
        if (!value.isObject()) {
            return {false, std::nullopt, QStringLiteral("Unexpected release entry")};
        }
        const QJsonObject object = value.toObject();
        const QString tag = object.value(QStringLiteral("tag_name")).toString();
        const auto version = releaseVersionFromTag(tag);
        if (!version) {
            continue; // Historical Krema tags, unrelated test tags and arbitrary suffixes.
        }

        const QJsonValue draftValue = object.value(QStringLiteral("draft"));
        const QJsonValue prereleaseValue = object.value(QStringLiteral("prerelease"));
        const QJsonValue htmlUrlValue = object.value(QStringLiteral("html_url"));
        if (!draftValue.isBool() || !prereleaseValue.isBool() || !htmlUrlValue.isString()) {
            return {false, std::nullopt, QStringLiteral("Release entry is missing required fields")};
        }
        if (draftValue.toBool()) {
            continue;
        }

        const bool isPrerelease = isPublicPrereleaseVersion(*version);
        if (isPrerelease != prereleaseValue.toBool()) {
            // The GitHub flag and the SemVer tag must agree. A beta mistakenly
            // published as a stable release is never offered by either channel.
            continue;
        }
        if (channel == UpdateChannel::Stable && isPrerelease) {
            continue;
        }

        const auto validatedUrl = parseReleaseUrl(htmlUrlValue.toString(), *version);
        if (!validatedUrl) {
            return {false, std::nullopt, QStringLiteral("Release URL does not match the KDockW release tag")};
        }

        if (!latest || compareVersions(*version, latest->version).value_or(-1) > 0) {
            latest = StableRelease{*version, *validatedUrl};
        }
    }
    return {true, latest, {}};
}

QUrl ReleaseUpdateChecker::releasesApiUrl()
{
    return QUrl(QStringLiteral("https://api.github.com/repos/thicking/kdockw/releases"));
}

ReleaseUpdateChecker::ReleaseUpdateChecker(KDockWSettings *settings,
                                           QString installedVersion,
                                           QUrl apiEndpoint,
                                           QObject *parent,
                                           int transferTimeoutMs,
                                           bool diagnosticTestMode,
                                           QString diagnosticReleaseOpenLogPath)
    : QObject(parent)
    , m_settings(settings)
    , m_installedVersion(std::move(installedVersion))
    , m_apiEndpoint(std::move(apiEndpoint))
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    , m_diagnosticTestMode(diagnosticTestMode)
    , m_diagnosticReleaseOpenLogPath(std::move(diagnosticReleaseOpenLogPath))
#else
    , m_diagnosticTestMode(false)
    , m_diagnosticReleaseOpenLogPath()
#endif
    , m_network(this)
{
#ifndef KDOCKW_DIAGNOSTIC_BUILD
    Q_UNUSED(diagnosticTestMode);
    Q_UNUSED(diagnosticReleaseOpenLogPath);
#endif
    Q_ASSERT(m_settings);
    Q_ASSERT(isValidInstalledVersion(m_installedVersion));
    Q_ASSERT(m_apiEndpoint.isEmpty() || isSafeApiEndpoint(m_apiEndpoint));
    m_network.setTransferTimeout(transferTimeoutMs > 0 ? transferTimeoutMs : kTransferTimeoutMs);

    m_scheduleTimer.setSingleShot(true);
    m_scheduleTimer.setTimerType(Qt::CoarseTimer);
    connect(&m_scheduleTimer, &QTimer::timeout, this, &ReleaseUpdateChecker::scheduleAutomaticCheck);
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    if (m_diagnosticTestMode
        && (m_apiEndpoint.host() == QLatin1String("127.0.0.1") || m_apiEndpoint.host() == QLatin1String("::1"))) {
        const int interval = diagnosticUpdateIntervalSeconds();
        const int retry = diagnosticUpdateRetrySeconds();
        if (interval > 0) {
            m_automaticIntervalSeconds = interval;
        }
        if (retry > 0) {
            m_transientRetrySeconds = retry;
        }
        if (m_automaticIntervalSeconds != kAutomaticCheckIntervalSeconds
            || m_transientRetrySeconds != kTransientRetryIntervalSeconds) {
            qInfo() << "KDockW diagnostic update schedule:" << m_automaticIntervalSeconds << "s interval,"
                    << m_transientRetrySeconds << "s transient retry; loopback mock only";
        }
    }
#endif
    if (m_diagnosticTestMode) {
        if (const auto parsed = parseVersion(m_installedVersion)) {
            const qint64 patch = parsed->components[2].toLongLong();
            m_diagnosticFirstReleaseVersion = QStringLiteral("%1.%2.%3")
                                                  .arg(parsed->components[0], parsed->components[1], QString::number(patch + 1));
            m_diagnosticReleaseVersion = m_diagnosticFirstReleaseVersion;
            m_diagnosticNextReleaseVersion = QStringLiteral("%1.%2.%3")
                                                 .arg(parsed->components[0], parsed->components[1], QString::number(patch + 2));
        }
    }
    if (QDBusConnection::systemBus().isConnected()) {
        QDBusConnection::systemBus().connect(QStringLiteral("org.freedesktop.login1"),
                                             QStringLiteral("/org/freedesktop/login1"),
                                             QStringLiteral("org.freedesktop.login1.Manager"),
                                             QStringLiteral("PrepareForSleep"),
                                             this,
                                             SLOT(handlePrepareForSleep(bool)));
    }

    const QString cachedVersion = m_settings->cachedReleaseVersion();
    const QUrl cachedUrl = canonicalReleaseUrl(cachedVersion);
    if (!cachedUrl.isEmpty() && releaseAllowedForChannel(cachedVersion)) {
        m_latestVersion = cachedVersion;
        m_latestUrl = cachedUrl;
        if (updateAvailable()) {
            m_status = UpdateAvailable;
        } else {
            m_status = UpToDate;
        }
    }
}

ReleaseUpdateChecker::~ReleaseUpdateChecker()
{
    m_scheduleTimer.stop();
    if (m_reply) {
        m_reply->abort();
    }
}

bool ReleaseUpdateChecker::automaticChecksEnabled() const
{
    return m_settings->checkForUpdatesAutomatically();
}

void ReleaseUpdateChecker::setAutomaticChecksEnabled(bool enabled)
{
    if (enabled == automaticChecksEnabled()) {
        return;
    }
    m_settings->setCheckForUpdatesAutomatically(enabled);
    Q_EMIT automaticChecksEnabledChanged();
    scheduleAutomaticCheck();
}

bool ReleaseUpdateChecker::notificationsEnabled() const
{
    return m_settings->notifyAboutUpdates();
}

void ReleaseUpdateChecker::setNotificationsEnabled(bool enabled)
{
    if (enabled == notificationsEnabled()) {
        return;
    }
    m_settings->setNotifyAboutUpdates(enabled);
    Q_EMIT notificationsEnabledChanged();
    if (enabled) {
        maybeNotifyAboutRelease();
    }
}

bool ReleaseUpdateChecker::checking() const
{
    return !m_reply.isNull();
}

ReleaseUpdateChecker::Status ReleaseUpdateChecker::status() const
{
    return m_status;
}

QString ReleaseUpdateChecker::statusMessage() const
{
    switch (m_status) {
    case Checking:
        return i18n("Checking…");
    case UpToDate:
        return i18n("You are using the latest version");
    case UpdateAvailable:
        return i18n("Version %1 is available", latestReleaseDisplayVersion());
    case Failed:
        return i18n("Could not check for updates");
    case NotChecked:
    default:
        return i18n("Update check has not been run");
    }
}

QString ReleaseUpdateChecker::statusDetail() const
{
    return m_statusDetail;
}

QString ReleaseUpdateChecker::installedVersion() const
{
    return m_installedVersion;
}

QString ReleaseUpdateChecker::latestReleaseVersion() const
{
    return m_latestVersion;
}

QUrl ReleaseUpdateChecker::latestReleaseUrl() const
{
    return m_latestUrl;
}

bool ReleaseUpdateChecker::updateAvailable() const
{
    const auto comparison = compareVersions(m_latestVersion, m_installedVersion);
    return comparison && *comparison > 0;
}

QString ReleaseUpdateChecker::latestReleaseDisplayVersion() const
{
    return releaseDisplayVersion(m_latestVersion);
}

bool ReleaseUpdateChecker::latestReleasePrerelease() const
{
    return isPublicPrereleaseVersion(m_latestVersion);
}

UpdateChannel ReleaseUpdateChecker::effectiveUpdateChannel() const
{
    const KConfigGroup group(m_settings->config(), QStringLiteral("General"));
    if (!group.hasKey(QStringLiteral("UpdateChannel"))) {
        return isPublicPrereleaseVersion(m_installedVersion) ? UpdateChannel::Beta : UpdateChannel::Stable;
    }
    return group.readEntry(QStringLiteral("UpdateChannel"), 0) == 1 ? UpdateChannel::Beta : UpdateChannel::Stable;
}

int ReleaseUpdateChecker::updateChannel() const
{
    return static_cast<int>(effectiveUpdateChannel());
}

void ReleaseUpdateChecker::setUpdateChannel(int channel)
{
    const UpdateChannel requested = channel == static_cast<int>(UpdateChannel::Beta)
        ? UpdateChannel::Beta
        : UpdateChannel::Stable;
    KConfigGroup group(m_settings->config(), QStringLiteral("General"));
    const bool hadStoredChannel = group.hasKey(QStringLiteral("UpdateChannel"));
    if (hadStoredChannel
        && group.readEntry(QStringLiteral("UpdateChannel"), 0) == static_cast<int>(requested)) {
        return;
    }

    m_settings->setUpdateChannel(static_cast<int>(requested));
    // KConfigXT treats an explicit Stable value equal to the schema default as
    // unchanged on a public beta build, whose implicit default is Beta. Persist
    // the key explicitly so Stable remains selected after a restart.
    if (!hadStoredChannel) {
        group.writeEntry(QStringLiteral("UpdateChannel"), static_cast<int>(requested));
    }
    // The cached ETag belongs to a catalog selected for the previous channel.
    // A 304 would otherwise skip the different channel's releases.
    m_settings->setReleasesApiETag({});
    m_settings->save();
    Q_EMIT updateChannelChanged();

    revalidateCachedRelease();
    if (automaticChecksEnabled() && !checking() && !retryDeadline()) {
        startCheck(CheckOrigin::ChannelChange);
    }
}

bool ReleaseUpdateChecker::releaseAllowedForChannel(const QString &version) const
{
    return isAllowedReleaseVersion(version, effectiveUpdateChannel());
}

QUrl ReleaseUpdateChecker::releaseListRequestUrl() const
{
    QUrl url = m_apiEndpoint;
    QUrlQuery query(url);
    query.addQueryItem(QStringLiteral("per_page"), QStringLiteral("100"));
    url.setQuery(query);
    return url;
}

void ReleaseUpdateChecker::revalidateCachedRelease()
{
    const QString cachedVersion = m_settings->cachedReleaseVersion();
    if (cachedVersion.isEmpty() || releaseAllowedForChannel(cachedVersion)) {
        return;
    }

    setCachedRelease(std::nullopt);
    m_settings->setReleasesApiETag({});
    m_settings->save();
    setStatusDetail({});
    setStatus(NotChecked);
}

QString ReleaseUpdateChecker::lastSuccessfulCheck() const
{
    const auto dateTime = storedDateTime(m_settings->lastSuccessfulUpdateCheck());
    if (!dateTime) {
        return i18n("Never");
    }
    return QLocale().toString(dateTime->toLocalTime(), QLocale::ShortFormat);
}

bool ReleaseUpdateChecker::diagnosticMode() const
{
    return m_diagnosticTestMode;
}

QString ReleaseUpdateChecker::diagnosticReleaseVersion() const
{
    return m_diagnosticReleaseVersion;
}

QString ReleaseUpdateChecker::diagnosticFirstReleaseVersion() const
{
    return m_diagnosticFirstReleaseVersion;
}

QString ReleaseUpdateChecker::diagnosticNextReleaseVersion() const
{
    return m_diagnosticNextReleaseVersion;
}

QString ReleaseUpdateChecker::diagnosticReleaseOpenLogPath() const
{
    return m_diagnosticReleaseOpenLogPath;
}

void ReleaseUpdateChecker::setDiagnosticReleaseVersion(const QString &version)
{
    if (!m_diagnosticTestMode
        || (version != m_diagnosticFirstReleaseVersion && version != m_diagnosticNextReleaseVersion)
        || version == m_diagnosticReleaseVersion) {
        return;
    }
    m_diagnosticReleaseVersion = version;
    Q_EMIT diagnosticReleaseVersionChanged();
}

void ReleaseUpdateChecker::checkManually()
{
    if (checking()) {
        return;
    }
    if (const auto retryAt = retryDeadline()) {
        reportRateLimit(*retryAt);
        scheduleAutomaticCheck();
        return;
    }
    startCheck(CheckOrigin::Manual);
}

void ReleaseUpdateChecker::checkAutomaticallyIfDue()
{
    maybeNotifyAboutRelease();
    scheduleAutomaticCheck();
}

QDateTime ReleaseUpdateChecker::nextAutomaticCheckAt() const
{
    if (!automaticChecksEnabled() || checking()) {
        return {};
    }
    const auto now = QDateTime::currentDateTimeUtc();
    const auto decision = decideUpdateCheck({now,
                                             storedDateTime(m_settings->lastSuccessfulUpdateCheck()),
                                             storedDateTime(m_settings->lastAutomaticUpdateAttempt()),
                                             retryDeadline(),
                                             automaticChecksEnabled(),
                                             checking(),
                                             m_automaticIntervalSeconds,
                                             m_transientRetrySeconds});
    if (decision.action == UpdateCheckAction::CheckNow) {
        return now;
    }
    return decision.action == UpdateCheckAction::Wait ? decision.dueAt : QDateTime{};
}

void ReleaseUpdateChecker::scheduleAutomaticCheck()
{
    m_scheduleTimer.stop();
    if (!automaticChecksEnabled() || checking()) {
        return;
    }

    const auto now = QDateTime::currentDateTimeUtc();
    const auto decision = decideUpdateCheck({now,
                                             storedDateTime(m_settings->lastSuccessfulUpdateCheck()),
                                             storedDateTime(m_settings->lastAutomaticUpdateAttempt()),
                                             retryDeadline(),
                                             automaticChecksEnabled(),
                                             checking(),
                                             m_automaticIntervalSeconds,
                                             m_transientRetrySeconds});
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    if (m_diagnosticTestMode) {
        qInfo() << "update schedule decision" << static_cast<int>(decision.action) << static_cast<int>(decision.reason)
                << decision.dueAt << "now" << now;
    }
#endif
    if (decision.action == UpdateCheckAction::CheckNow) {
        startCheck(CheckOrigin::Automatic);
        if (!checking() && m_status == Failed) {
            // A synchronous refusal (for example an invalid endpoint) must not
            // spin the timer; apply the normal transient backoff instead.
            m_scheduleTimer.start(static_cast<int>(m_transientRetrySeconds * 1000));
        }
        return;
    }
    if (decision.action == UpdateCheckAction::Wait && decision.dueAt.isValid()) {
        scheduleTimerUntil(decision.dueAt);
    }
}

void ReleaseUpdateChecker::scheduleTimerUntil(const QDateTime &dueAt)
{
    const qint64 remaining = QDateTime::currentDateTimeUtc().msecsTo(dueAt);
    const qint64 bounded = std::clamp<qint64>(remaining, 0, kMaximumScheduleTimerMs);
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    if (m_diagnosticTestMode) {
        qInfo() << "update schedule timer" << bounded << "ms due" << dueAt;
    }
#endif
    m_scheduleTimer.start(static_cast<int>(bounded));
}

void ReleaseUpdateChecker::handlePrepareForSleep(bool sleeping)
{
    if (sleeping) {
        return;
    }
    // Re-evaluate exactly once after resume. A due check runs immediately; an
    // outstanding request is left alone and missed intervals do not queue up.
    scheduleAutomaticCheck();
}

void ReleaseUpdateChecker::startCheck(CheckOrigin origin)
{
    if (checking()) {
        return;
    }
    m_scheduleTimer.stop();
    if (m_apiEndpoint.isEmpty()) {
        reportFailure();
        return;
    }
    if (!isSafeApiEndpoint(m_apiEndpoint)) {
        reportFailure();
        return;
    }
    const auto now = QDateTime::currentDateTimeUtc();
    if (const auto retryAt = retryDeadline()) {
        reportRateLimit(*retryAt);
        return;
    }

    // Record every attempt for the persisted 15-minute transient backoff. This
    // keeps restarts from bypassing a retry that just failed, while the
    // three-hour interval itself is measured only from successful checks.
    m_settings->setLastAutomaticUpdateAttempt(now.toString(Qt::ISODateWithMs));
    m_settings->save();
    Q_UNUSED(origin);

    m_catalogPages = QJsonArray();
    m_catalogETag.clear();
    m_nextPageUrl = releaseListRequestUrl();
    m_pagesFetched = 0;
    m_totalResponseBytes = 0;
    setStatusDetail({});
    setStatus(Checking);
    requestNextPage(true);
}

void ReleaseUpdateChecker::requestNextPage(bool firstPage)
{
    if (!m_nextPageUrl.isValid()) {
        reportFailure();
        scheduleAutomaticCheck();
        return;
    }

    QNetworkRequest request(m_nextPageUrl);
    request.setRawHeader(QByteArrayLiteral("Accept"), QByteArrayLiteral("application/vnd.github+json"));
    request.setRawHeader(QByteArrayLiteral("User-Agent"), QByteArrayLiteral("KDockW/") + m_installedVersion.toUtf8());
    request.setRawHeader(QByteArrayLiteral("X-GitHub-Api-Version"), QByteArrayLiteral("2022-11-28"));
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    if (m_diagnosticTestMode) {
        if (m_apiEndpoint.host() != QLatin1String("127.0.0.1") && m_apiEndpoint.host() != QLatin1String("::1")) {
            setStatus(Failed);
            return;
        }
        request.setRawHeader(QByteArrayLiteral("X-KDockW-Diagnostic-Release"), m_diagnosticReleaseVersion.toUtf8());
    }
#endif
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    if (firstPage && !m_settings->releasesApiETag().isEmpty()) {
        request.setRawHeader(QByteArrayLiteral("If-None-Match"), m_settings->releasesApiETag().toUtf8());
    }

    m_response.clear();
    m_responseTooLarge = false;
    m_reply = m_network.get(request);
    connect(m_reply, &QIODevice::readyRead, this, &ReleaseUpdateChecker::consumeReplyData);
    connect(m_reply, &QNetworkReply::finished, this, &ReleaseUpdateChecker::finishReply);
}

void ReleaseUpdateChecker::consumeReplyData()
{
    if (!m_reply) {
        return;
    }
    if (m_totalResponseBytes + m_response.size() + m_reply->bytesAvailable() > kMaximumCatalogResponseSize) {
        m_responseTooLarge = true;
        m_reply->abort();
        return;
    }
    const QByteArray chunk = m_reply->readAll();
    if (m_totalResponseBytes + m_response.size() + chunk.size() > kMaximumCatalogResponseSize) {
        m_responseTooLarge = true;
        m_reply->abort();
        return;
    }
    m_response.append(chunk);
}

void ReleaseUpdateChecker::finishReply()
{
    QPointer<QNetworkReply> reply = m_reply;
    if (!reply) {
        reportFailure();
        return;
    }
    consumeReplyData();
    m_reply = nullptr;

    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (m_responseTooLarge) {
        reportFailure();
    } else if (statusCode == 304) {
        if (m_pagesFetched != 0) {
            reportFailure();
        } else {
            const QString cachedVersion = m_settings->cachedReleaseVersion();
            const QUrl cachedUrl = canonicalReleaseUrl(cachedVersion);
            if (cachedUrl.isEmpty() && m_settings->lastSuccessfulUpdateCheck().isEmpty()) {
                reportFailure();
            } else if (cachedUrl.isEmpty() || !releaseAllowedForChannel(cachedVersion)) {
                acceptSuccessfulCheck(std::nullopt, {});
            } else {
                acceptSuccessfulCheck(StableRelease{cachedVersion, cachedUrl}, {});
                if (const QByteArray etag = reply->rawHeader(QByteArrayLiteral("ETag")); !etag.isEmpty()) {
                    m_settings->setReleasesApiETag(QString::fromUtf8(etag));
                    m_settings->save();
                }
            }
            persistRateLimitReset(reply);
        }
    } else if (statusCode == 403 || statusCode == 429) {
        if (isRateLimitResponse(statusCode, reply, m_response)) {
            persistRetryAfter(reply);
            if (const auto retryAt = retryDeadline()) {
                reportRateLimit(*retryAt);
            } else {
                reportFailure();
            }
        } else {
            reportFailure();
        }
    } else if (statusCode != 200 || reply->error() != QNetworkReply::NoError) {
        reportFailure();
    } else {
        QJsonParseError parseError;
        const QJsonDocument page = QJsonDocument::fromJson(m_response, &parseError);
        if (parseError.error != QJsonParseError::NoError || !page.isArray()) {
            reportFailure();
        } else {
            if (m_pagesFetched == 0) {
                m_catalogETag = reply->rawHeader(QByteArrayLiteral("ETag"));
            }
            m_totalResponseBytes += m_response.size();
            const QJsonArray entries = page.array();
            for (const QJsonValue &entry : entries) {
                m_catalogPages.append(entry);
            }
            ++m_pagesFetched;

            const QByteArray linkHeader = headerValue(reply, QByteArrayLiteral("Link"));
            const auto linkMatch = kReleaseLinkPattern.match(QString::fromLatin1(linkHeader));
            if (linkMatch.hasMatch() && m_pagesFetched < kMaximumReleasePages) {
                const QUrl next = m_nextPageUrl.resolved(QUrl(linkMatch.captured(1)));
                if (isSameReleaseEndpoint(next, m_apiEndpoint)) {
                    m_nextPageUrl = next;
                    m_response.clear();
                    reply->deleteLater();
                    requestNextPage(false);
                    return;
                }
            }

            const ReleaseCatalogResult catalog = parseReleaseCatalog(QJsonDocument(m_catalogPages).toJson(QJsonDocument::Compact),
                                                                     effectiveUpdateChannel());
            if (!catalog.valid) {
                reportFailure();
            } else {
                if (m_catalogETag.isEmpty()) {
                    m_settings->setReleasesApiETag(QString());
                }
                acceptSuccessfulCheck(catalog.latest, m_catalogETag);
                persistRateLimitReset(reply);
            }
        }
    }

    m_response.clear();
    m_catalogPages = QJsonArray();
    m_catalogETag.clear();
    m_nextPageUrl.clear();
    reply->deleteLater();
    scheduleAutomaticCheck();
}

void ReleaseUpdateChecker::setStatus(Status status)
{
    if (m_status == status) {
        return;
    }
    m_status = status;
    Q_EMIT statusChanged();
}

void ReleaseUpdateChecker::setStatusDetail(QString detail)
{
    if (m_statusDetail == detail) {
        return;
    }
    m_statusDetail = std::move(detail);
    Q_EMIT statusChanged();
}

void ReleaseUpdateChecker::reportFailure(const QString &detail)
{
    setStatusDetail(detail);
    setStatus(Failed);
}

void ReleaseUpdateChecker::reportRateLimit(const QDateTime &retryAt)
{
    setStatusDetail(i18n("GitHub temporarily limits update checks. Try again after %1.",
                         QLocale().toString(retryAt.toLocalTime(), QLocale::ShortFormat)));
    if (m_status != UpdateAvailable && m_status != UpToDate) {
        setStatus(Failed);
    }
}

void ReleaseUpdateChecker::acceptSuccessfulCheck(const std::optional<StableRelease> &release, const QByteArray &etag)
{
    setCachedRelease(release);
    if (!etag.isEmpty()) {
        m_settings->setReleasesApiETag(QString::fromUtf8(etag));
    }
    m_settings->setLastSuccessfulUpdateCheck(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    m_settings->setReleaseApiRetryAfter(QString());
    m_settings->save();
    setStatusDetail({});
    Q_EMIT lastSuccessfulCheckChanged();
    setStatus(updateAvailable() ? UpdateAvailable : UpToDate);
    maybeNotifyAboutRelease();
}

void ReleaseUpdateChecker::setCachedRelease(const std::optional<StableRelease> &release)
{
    const QString version = release ? release->version : QString();
    const QUrl url = release ? release->url : QUrl();
    if (version == m_latestVersion && url == m_latestUrl) {
        return;
    }
    m_latestVersion = version;
    m_latestUrl = url;
    m_settings->setCachedReleaseVersion(version);
    m_settings->setCachedReleaseUrl(url.toString(QUrl::FullyEncoded));
    Q_EMIT releaseChanged();
}

void ReleaseUpdateChecker::maybeNotifyAboutRelease()
{
    if (!notificationsEnabled() || !updateAvailable() || m_latestUrl != canonicalReleaseUrl(m_latestVersion)
        || m_settings->lastNotifiedReleaseVersion() == m_latestVersion) {
        return;
    }
    m_settings->setLastNotifiedReleaseVersion(m_latestVersion);
    m_settings->save();
    Q_EMIT newReleaseAvailable(m_latestVersion, m_latestUrl);
}

std::optional<QDateTime> ReleaseUpdateChecker::storedDateTime(const QString &value) const
{
    if (value.isEmpty()) {
        return std::nullopt;
    }
    QDateTime dateTime = QDateTime::fromString(value, Qt::ISODateWithMs);
    if (!dateTime.isValid()) {
        dateTime = QDateTime::fromString(value, Qt::ISODate);
    }
    if (!dateTime.isValid()) {
        return std::nullopt;
    }
    return dateTime.toUTC();
}

std::optional<QDateTime> ReleaseUpdateChecker::retryDeadline() const
{
    const auto retryAt = storedDateTime(m_settings->releaseApiRetryAfter());
    if (!retryAt) {
        return std::nullopt;
    }
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (*retryAt <= now || now.secsTo(*retryAt) > kMaximumServerRetryHorizonSeconds) {
        return std::nullopt;
    }
    return retryAt;
}

void ReleaseUpdateChecker::persistRetryAfter(QNetworkReply *reply)
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    std::optional<QDateTime> retryAt = parseServerRetryDeadline(reply, now);
    if (!retryAt) {
        // Existing policy for a rate-limit response without usable headers.
        retryAt = now.addSecs(60 * 60);
    }
    m_settings->setReleaseApiRetryAfter(retryAt->toString(Qt::ISODateWithMs));
    m_settings->save();
}

void ReleaseUpdateChecker::persistRateLimitReset(QNetworkReply *reply)
{
    if (headerValue(reply, QByteArrayLiteral("X-RateLimit-Remaining")) != QByteArrayLiteral("0")) {
        return;
    }
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (const auto retryAt = parseServerRetryDeadline(reply, now)) {
        m_settings->setReleaseApiRetryAfter(retryAt->toString(Qt::ISODateWithMs));
        m_settings->save();
    }
}

void ReleaseUpdateChecker::openReleasePage()
{
    const QUrl validated = canonicalReleaseUrl(m_latestVersion);
    if (updateAvailable() && !validated.isEmpty() && validated == m_latestUrl) {
        openValidatedReleasePage(validated);
    }
}

void ReleaseUpdateChecker::openReleasePageForVersion(const QString &version, const QUrl &url)
{
    const QUrl validated = canonicalReleaseUrl(version);
    if (!validated.isEmpty() && validated == url) {
        openValidatedReleasePage(validated);
    }
}

void ReleaseUpdateChecker::openValidatedReleasePage(const QUrl &validated)
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    if (m_diagnosticTestMode) {
        if (m_diagnosticReleaseOpenLogPath.isEmpty() || !QFileInfo(m_diagnosticReleaseOpenLogPath).isAbsolute()) {
            return;
        }
        QDir().mkpath(QFileInfo(m_diagnosticReleaseOpenLogPath).absolutePath());
        QFile log(m_diagnosticReleaseOpenLogPath);
        if (log.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
            const QByteArray line = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs).toUtf8() + ' '
                + validated.toString(QUrl::FullyEncoded).toUtf8() + '\n';
            log.write(line);
        }
        return;
    }
#endif
    QDesktopServices::openUrl(validated);
}

} // namespace kdockw
