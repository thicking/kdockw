// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#include "kdockw.h"
#include "update/releaseupdatechecker.h"
#include "update/updatecheckschedule.h"

#include <catch2/catch_test_macros.hpp>

#include <KSharedConfig>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include <QTemporaryDir>
#include <QTcpServer>
#include <QTcpSocket>
#include <QSignalSpy>
#include <QtTest/QTest>

#include <functional>

using namespace std::chrono_literals;

namespace
{

QJsonObject release(const QString &version, bool draft = false, bool prerelease = false, QString url = {})
{
    if (url.isEmpty()) {
        url = kdockw::canonicalReleaseUrl(version).toString();
    }
    return {
        {QStringLiteral("tag_name"), QStringLiteral("kdockw-v%1").arg(version)},
        {QStringLiteral("draft"), draft},
        {QStringLiteral("prerelease"), prerelease},
        {QStringLiteral("html_url"), url},
    };
}

class TemporarySettings
{
public:
    TemporarySettings()
        : config(KSharedConfig::openConfig(directory.filePath(QStringLiteral("kdockwrc")), KConfig::SimpleConfig))
    {
        settings.setSharedConfig(config);
        settings.load();
    }

    QTemporaryDir directory;
    KSharedConfig::Ptr config;
    KDockWSettings settings;
};

class LocalApi final : public QObject
{
public:
    using Response = std::function<QByteArray(const QByteArray &request, int requestIndex)>;

    LocalApi()
    {
        QObject::connect(&server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = server.nextPendingConnection()) {
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                    auto &buffer = buffers[socket];
                    buffer.append(socket->readAll());
                    if (!buffer.contains(QByteArrayLiteral("\r\n\r\n"))) {
                        return;
                    }
                    const QByteArray response = responseFactory ? responseFactory(buffer, requestCount++) : QByteArray{};
                    if (!response.isEmpty()) {
                        socket->write(response);
                        socket->flush();
                    }
                    buffers.remove(socket);
                    QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                    if (!response.isEmpty()) {
                        socket->disconnectFromHost();
                    }
                });
            }
        });
        REQUIRE(server.listen(QHostAddress::LocalHost));
    }

    QUrl url() const
    {
        return QUrl(QStringLiteral("http://127.0.0.1:%1/repos/thicking/kdockw/releases").arg(server.serverPort()));
    }

    static QByteArray httpResponse(int status, const QByteArray &body = {}, const QList<QPair<QByteArray, QByteArray>> &headers = {})
    {
        const QByteArray reason = status == 200 ? QByteArrayLiteral("OK")
            : status == 304                         ? QByteArrayLiteral("Not Modified")
            : status == 403                         ? QByteArrayLiteral("Forbidden")
            : status == 429                         ? QByteArrayLiteral("Too Many Requests")
                                                  : QByteArrayLiteral("Error");
        QByteArray response = QByteArrayLiteral("HTTP/1.1 ") + QByteArray::number(status) + ' ' + reason + QByteArrayLiteral("\r\n");
        response += QByteArrayLiteral("Content-Type: application/json\r\nContent-Length: ") + QByteArray::number(body.size()) + QByteArrayLiteral("\r\nConnection: close\r\n");
        for (const auto &[name, value] : headers) {
            response += name + QByteArrayLiteral(": ") + value + QByteArrayLiteral("\r\n");
        }
        response += QByteArrayLiteral("\r\n") + body;
        return response;
    }

    QTcpServer server;
    Response responseFactory;
    int requestCount = 0;

private:
    QHash<QTcpSocket *, QByteArray> buffers;
};

QByteArray jsonArray(const QJsonArray &array)
{
    return QJsonDocument(array).toJson(QJsonDocument::Compact);
}

#ifdef KDOCKW_DIAGNOSTIC_BUILD
QByteArray requestHeader(const QByteArray &request, const QByteArray &name)
{
    const QList<QByteArray> lines = request.split('\n');
    for (const QByteArray &line : lines) {
        const qsizetype separator = line.indexOf(':');
        if (separator > 0 && line.first(separator).trimmed().compare(name, Qt::CaseInsensitive) == 0) {
            return line.mid(separator + 1).trimmed();
        }
    }
    return {};
}
#endif

} // namespace

TEST_CASE("Release versions are compared numerically and recognize development builds", "[updates][version]")
{
    CHECK(kdockw::compareVersions(QStringLiteral("0.3.1"), QStringLiteral("0.3.0")) == 1);
    CHECK(kdockw::compareVersions(QStringLiteral("0.4.0"), QStringLiteral("0.3.9")) == 1);
    CHECK(kdockw::compareVersions(QStringLiteral("1.0.0"), QStringLiteral("0.99.99")) == 1);
    CHECK(kdockw::compareVersions(QStringLiteral("0.3.0"), QStringLiteral("0.3.0")) == 0);
    CHECK(kdockw::compareVersions(QStringLiteral("0.3.0"), QStringLiteral("0.3.0-dev")) == 1);
    CHECK(kdockw::compareVersions(QStringLiteral("0.3.0-dev"), QStringLiteral("0.3.0")) == -1);
    CHECK_FALSE(kdockw::compareVersions(QStringLiteral("0.3"), QStringLiteral("0.3.0")));
    CHECK_FALSE(kdockw::isValidInstalledVersion(QStringLiteral("01.2.3")));
    CHECK(kdockw::isValidInstalledVersion(QStringLiteral("0.3.0-dev")));
    CHECK(kdockw::canonicalReleaseUrl(QStringLiteral("0.3.0-dev")).isEmpty());
}

TEST_CASE("Semantic version precedence covers prereleases and build metadata", "[updates][version][semver]")
{
    struct Row {
        const char *left;
        const char *right;
        int expected;
    };
    const Row rows[] = {
        {"0.8.0-beta.1", "0.8.0-beta.2", -1},
        {"0.8.0-beta.2", "0.8.0-beta.10", -1},
        {"0.8.0-beta.2", "0.8.0-beta.999999999999999999999", -1},
        {"0.8.0-beta.10", "0.8.0-rc.1", -1},
        {"0.8.0-rc.1", "0.8.0-rc.2", -1},
        {"0.8.0-rc.2", "0.8.0", -1},
        {"0.8.0", "0.8.1-beta.1", -1},
        {"0.8.1-beta.1", "0.8.1", -1},
        {"0.8.0-dev", "0.8.0-beta.1", -1},
        {"0.8.0-alpha.1", "0.8.0-beta.1", -1},
        {"0.8.0-beta", "0.8.0-beta.1", -1},
        {"v0.8.0", "0.8.0", 0},
        {"0.8.0+linux", "0.8.0", 0},
        {"1.0.0", "0.99.99", 1},
        {"0.8.0-beta.2", "0.8.0-beta.2", 0},
    };
    for (const Row &row : rows) {
        INFO(row.left << " vs " << row.right);
        const auto comparison = kdockw::compareVersions(QString::fromLatin1(row.left), QString::fromLatin1(row.right));
        REQUIRE(comparison);
        CHECK(*comparison == row.expected);
    }

    for (const char *invalid : {"0.8", "0.8.0.1", "01.8.0", "0.8.0-", "0.8.0-beta.", "0.8.0-beta.01", "0.8.0+", "0.8.0-beta..1", "v"}) {
        INFO(invalid);
        CHECK_FALSE(kdockw::isValidInstalledVersion(QString::fromLatin1(invalid)));
        CHECK_FALSE(kdockw::compareVersions(QString::fromLatin1(invalid), QStringLiteral("0.8.0")));
    }

    CHECK(kdockw::isValidInstalledVersion(QStringLiteral("0.8.0-beta.1")));
    CHECK(kdockw::isValidInstalledVersion(QStringLiteral("0.8.0+metadata")));
    CHECK(kdockw::isPublicPrereleaseVersion(QStringLiteral("0.8.0-beta.2")));
    CHECK(kdockw::isPublicPrereleaseVersion(QStringLiteral("0.8.0-rc.1")));
    CHECK_FALSE(kdockw::isPublicPrereleaseVersion(QStringLiteral("0.8.0-alpha.1")));
    CHECK_FALSE(kdockw::isPublicPrereleaseVersion(QStringLiteral("0.8.0-dev")));
    CHECK(kdockw::isAllowedReleaseVersion(QStringLiteral("0.8.0"), kdockw::UpdateChannel::Stable));
    CHECK_FALSE(kdockw::isAllowedReleaseVersion(QStringLiteral("0.8.0-beta.1"), kdockw::UpdateChannel::Stable));
    CHECK(kdockw::isAllowedReleaseVersion(QStringLiteral("0.8.0-beta.1"), kdockw::UpdateChannel::Beta));
    CHECK_FALSE(kdockw::isAllowedReleaseVersion(QStringLiteral("0.8.0-dev"), kdockw::UpdateChannel::Beta));
    CHECK(kdockw::canonicalReleaseUrl(QStringLiteral("v0.8.0-beta.1"))
          == QUrl(QStringLiteral("https://github.com/thicking/kdockw/releases/tag/kdockw-v0.8.0-beta.1")));
}

TEST_CASE("Channel selection never offers a downgrade or a disallowed prerelease", "[updates][channel][matrix]")
{
    struct Row {
        const char *installed;
        kdockw::UpdateChannel channel;
        const char *available;
        bool expectedUpdate;
    };
    const Row rows[] = {
        {"0.7.2", kdockw::UpdateChannel::Stable, "0.8.0-beta.1", false},
        {"0.7.2", kdockw::UpdateChannel::Beta, "0.8.0-beta.1", true},
        {"0.8.0-beta.1", kdockw::UpdateChannel::Beta, "0.8.0-beta.2", true},
        {"0.8.0-beta.2", kdockw::UpdateChannel::Beta, "0.8.0-beta.10", true},
        {"0.8.0-beta.2", kdockw::UpdateChannel::Beta, "0.8.0-rc.1", true},
        {"0.8.0-beta.2", kdockw::UpdateChannel::Stable, "0.7.2", false},
        {"0.8.0-beta.2", kdockw::UpdateChannel::Stable, "0.8.0", true},
        {"0.8.0-rc.1", kdockw::UpdateChannel::Beta, "0.8.0", true},
        {"0.8.0", kdockw::UpdateChannel::Beta, "0.8.0-rc.1", false},
        {"0.8.0", kdockw::UpdateChannel::Beta, "0.8.1-beta.1", true},
        {"0.8.0", kdockw::UpdateChannel::Stable, "0.8.1-beta.1", false},
        {"0.8.0", kdockw::UpdateChannel::Stable, "0.8.1", true},
    };
    for (const Row &row : rows) {
        INFO(row.installed << " / " << static_cast<int>(row.channel) << " / " << row.available);
        const bool allowed = kdockw::isAllowedReleaseVersion(QString::fromLatin1(row.available), row.channel);
        const auto comparison = kdockw::compareVersions(QString::fromLatin1(row.available), QString::fromLatin1(row.installed));
        REQUIRE(comparison);
        CHECK((allowed && *comparison > 0) == row.expectedUpdate);
    }
}

TEST_CASE("Release catalog selects the newest version allowed by each channel", "[updates][catalog][channel]")
{
    const QByteArray body = jsonArray({
        release(QStringLiteral("0.7.2")),
        release(QStringLiteral("0.8.0-beta.1"), false, true),
        release(QStringLiteral("0.8.0-beta.2"), false, true),
        release(QStringLiteral("0.8.0-rc.1"), false, true),
        release(QStringLiteral("0.8.0")),
        release(QStringLiteral("0.8.1-beta.1"), false, true),
        release(QStringLiteral("0.9.0-dev"), false, true),
        release(QStringLiteral("0.9.0"), true, false),
    });

    const auto stable = kdockw::parseReleaseCatalog(body, kdockw::UpdateChannel::Stable);
    REQUIRE(stable.valid);
    REQUIRE(stable.latest);
    CHECK(stable.latest->version == QLatin1String("0.8.0"));

    const auto beta = kdockw::parseReleaseCatalog(body, kdockw::UpdateChannel::Beta);
    REQUIRE(beta.valid);
    REQUIRE(beta.latest);
    CHECK(beta.latest->version == QLatin1String("0.8.1-beta.1"));

    const auto onlyPrereleases = kdockw::parseReleaseCatalog(
        jsonArray({release(QStringLiteral("0.8.0-beta.2"), false, true)}), kdockw::UpdateChannel::Stable);
    REQUIRE(onlyPrereleases.valid);
    CHECK_FALSE(onlyPrereleases.latest);

    const auto inconsistentBeta = kdockw::parseReleaseCatalog(
        jsonArray({release(QStringLiteral("0.8.2-beta.1"), false, false)}), kdockw::UpdateChannel::Beta);
    REQUIRE(inconsistentBeta.valid);
    CHECK_FALSE(inconsistentBeta.latest);

    const auto inconsistentStable = kdockw::parseReleaseCatalog(
        jsonArray({release(QStringLiteral("0.8.2"), false, true)}), kdockw::UpdateChannel::Beta);
    REQUIRE(inconsistentStable.valid);
    CHECK_FALSE(inconsistentStable.latest);

    const QJsonObject arbitraryEntry{
        {QStringLiteral("tag_name"), QStringLiteral("kdockw-v0.9.0-nightly.1")},
        {QStringLiteral("draft"), false},
        {QStringLiteral("prerelease"), true},
        {QStringLiteral("html_url"), QStringLiteral("https://github.com/thicking/kdockw/releases/tag/kdockw-v0.9.0-nightly.1")},
    };
    const auto arbitrary = kdockw::parseReleaseCatalog(jsonArray({arbitraryEntry}), kdockw::UpdateChannel::Beta);
    REQUIRE(arbitrary.valid);
    CHECK_FALSE(arbitrary.latest);
}

TEST_CASE("Update channel defaults and persistence follow stable, beta and dev builds", "[updates][settings][channel]")
{
    auto makeChecker = [](TemporarySettings &config, const QString &installedVersion) {
        config.settings.setCheckForUpdatesAutomatically(false);
        config.settings.save();
        return std::make_unique<kdockw::ReleaseUpdateChecker>(&config.settings, installedVersion);
    };

    {
        TemporarySettings config;
        auto checker = makeChecker(config, QStringLiteral("0.7.2"));
        CHECK(checker->updateChannel() == static_cast<int>(kdockw::UpdateChannel::Stable));
    }
    {
        TemporarySettings config;
        auto checker = makeChecker(config, QStringLiteral("0.8.0-beta.1"));
        CHECK(checker->updateChannel() == static_cast<int>(kdockw::UpdateChannel::Beta));
    }
    {
        TemporarySettings config;
        auto checker = makeChecker(config, QStringLiteral("0.8.0-dev"));
        CHECK(checker->updateChannel() == static_cast<int>(kdockw::UpdateChannel::Stable));
    }
    {
        TemporarySettings config;
        config.settings.config()->group(QStringLiteral("General")).writeEntry(QStringLiteral("UpdateChannel"), 99);
        config.settings.save();
        auto checker = makeChecker(config, QStringLiteral("0.7.2"));
        CHECK(checker->updateChannel() == static_cast<int>(kdockw::UpdateChannel::Stable));
    }
    {
        TemporarySettings config;
        auto checker = makeChecker(config, QStringLiteral("0.7.2"));
        QSignalSpy channelSpy(checker.get(), &kdockw::ReleaseUpdateChecker::updateChannelChanged);
        checker->setUpdateChannel(static_cast<int>(kdockw::UpdateChannel::Beta));
        CHECK(channelSpy.count() == 1);
        CHECK(config.settings.updateChannel() == 1);
        KDockWSettings restarted;
        restarted.setSharedConfig(KSharedConfig::openConfig(config.directory.filePath(QStringLiteral("kdockwrc")), KConfig::SimpleConfig));
        restarted.load();
        CHECK(restarted.updateChannel() == 1);
        kdockw::ReleaseUpdateChecker afterRestart(&restarted, QStringLiteral("0.7.2"));
        CHECK(afterRestart.updateChannel() == static_cast<int>(kdockw::UpdateChannel::Beta));
    }
    {
        TemporarySettings config;
        auto checker = makeChecker(config, QStringLiteral("0.8.0-beta.1"));
        CHECK(checker->updateChannel() == static_cast<int>(kdockw::UpdateChannel::Beta));
        checker->setUpdateChannel(static_cast<int>(kdockw::UpdateChannel::Stable));
        CHECK(config.settings.updateChannel() == 0);
        KDockWSettings restarted;
        restarted.setSharedConfig(KSharedConfig::openConfig(config.directory.filePath(QStringLiteral("kdockwrc")), KConfig::SimpleConfig));
        restarted.load();
        CHECK(restarted.updateChannel() == 0);
        kdockw::ReleaseUpdateChecker afterRestart(&restarted, QStringLiteral("0.8.0-beta.1"));
        CHECK(afterRestart.updateChannel() == static_cast<int>(kdockw::UpdateChannel::Stable));
    }
    {
        TemporarySettings config;
        auto checker = makeChecker(config, QStringLiteral("0.8.0-beta.1"));
        config.settings.setCachedReleaseVersion(QStringLiteral("0.8.0-beta.1"));
        config.settings.setCachedReleaseUrl(kdockw::canonicalReleaseUrl(QStringLiteral("0.8.0-beta.1")).toString(QUrl::FullyEncoded));
        config.settings.save();
        checker->setUpdateChannel(static_cast<int>(kdockw::UpdateChannel::Stable));
        CHECK(checker->latestReleaseVersion().isEmpty());
        CHECK(checker->status() == kdockw::ReleaseUpdateChecker::NotChecked);
    }
}

TEST_CASE("Release catalog filters tags and chooses the greatest stable version", "[updates][catalog]")
{
    const QByteArray body = jsonArray({
        release(QStringLiteral("1.0.0")),
        QJsonObject{{QStringLiteral("tag_name"), QStringLiteral("v0.12.0")}}, // Historical Krema tag.
        release(QStringLiteral("0.4.0"), false, true),
        release(QStringLiteral("0.9.0"), true, false),
        release(QStringLiteral("0.3.1")),
    });
    const auto result = kdockw::parseReleaseCatalog(body);
    REQUIRE(result.valid);
    REQUIRE(result.latest);
    CHECK(result.latest->version == QLatin1String("1.0.0"));
    CHECK(result.latest->url == kdockw::canonicalReleaseUrl(QStringLiteral("1.0.0")));
}

TEST_CASE("Release catalog accepts empty results and rejects malformed KDockW records", "[updates][catalog]")
{
    CHECK(kdockw::parseReleaseCatalog(QByteArrayLiteral("[]")).valid);
    const auto malformedJson = kdockw::parseReleaseCatalog(QByteArrayLiteral("{"));
    CHECK_FALSE(malformedJson.valid);
    const auto malformedRelease = kdockw::parseReleaseCatalog(jsonArray({release(QStringLiteral("0.3.1"), false, false, QStringLiteral("https://evil.example/release"))}));
    CHECK_FALSE(malformedRelease.valid);
    const auto missingFields = kdockw::parseReleaseCatalog(QByteArrayLiteral(R"([{"tag_name":"kdockw-v0.3.1"}])"));
    CHECK_FALSE(missingFields.valid);
}

TEST_CASE("Update checker handles GitHub HTTP response, ETag cache, and notification deduplication", "[updates][http]")
{
    TemporarySettings config;
    LocalApi api;
    const QByteArray catalog = jsonArray({release(QStringLiteral("0.3.1")), release(QStringLiteral("0.3.0"))});
    api.responseFactory = [&catalog](const QByteArray &request, int index) {
        if (index == 0) {
            CHECK_FALSE(request.contains(QByteArrayLiteral("Authorization:")));
            return LocalApi::httpResponse(200, catalog, {{QByteArrayLiteral("ETag"), QByteArrayLiteral("\"v3\"")}});
        }
        CHECK(request.contains(QByteArrayLiteral("If-None-Match: \"v3\"")));
        return LocalApi::httpResponse(304);
    };

    kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.3.0"), api.url());
    QSignalSpy notificationSpy(&checker, &kdockw::ReleaseUpdateChecker::newReleaseAvailable);
    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(checker.status(), kdockw::ReleaseUpdateChecker::UpdateAvailable, 5000);
    CHECK(checker.latestReleaseVersion() == QLatin1String("0.3.1"));
    CHECK(checker.updateAvailable());
    CHECK(checker.latestReleaseUrl() == kdockw::canonicalReleaseUrl(QStringLiteral("0.3.1")));
    CHECK(config.settings.releasesApiETag() == QLatin1String("\"v3\""));
    CHECK(notificationSpy.count() == 1);

    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(api.requestCount, 2, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(checker.status(), kdockw::ReleaseUpdateChecker::UpdateAvailable, 5000);
    CHECK(notificationSpy.count() == 1);
    CHECK_FALSE(checker.lastSuccessfulCheck().isEmpty());

    KDockWSettings restarted;
    restarted.setSharedConfig(KSharedConfig::openConfig(config.directory.filePath(QStringLiteral("kdockwrc")), KConfig::SimpleConfig));
    restarted.load();
    CHECK(restarted.cachedReleaseVersion() == QLatin1String("0.3.1"));
    CHECK(restarted.cachedReleaseUrl() == kdockw::canonicalReleaseUrl(QStringLiteral("0.3.1")).toString(QUrl::FullyEncoded));
    CHECK(restarted.releasesApiETag() == QLatin1String("\"v3\""));
    CHECK_FALSE(restarted.lastSuccessfulUpdateCheck().isEmpty());
    CHECK(restarted.lastNotifiedReleaseVersion() == QLatin1String("0.3.1"));
    kdockw::ReleaseUpdateChecker afterRestart(&restarted, QStringLiteral("0.3.0"), api.url());
    CHECK(afterRestart.status() == kdockw::ReleaseUpdateChecker::UpdateAvailable);
    QSignalSpy afterRestartNotification(&afterRestart, &kdockw::ReleaseUpdateChecker::newReleaseAvailable);
    afterRestart.checkAutomaticallyIfDue();
    CHECK(afterRestartNotification.count() == 0);
}

TEST_CASE("Changing the update channel revalidates and checks once", "[updates][channel][http]")
{
    TemporarySettings config;
    LocalApi api;
    const QByteArray catalog = jsonArray({
        release(QStringLiteral("0.8.0")),
        release(QStringLiteral("0.8.1-beta.1"), false, true),
    });
    api.responseFactory = [&catalog](const QByteArray &, int) {
        return LocalApi::httpResponse(200, catalog, {{QByteArrayLiteral("ETag"), QByteArrayLiteral("\"channels\"")}});
    };
    config.settings.setCheckForUpdatesAutomatically(true);
    config.settings.save();

    kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.7.2"), api.url());
    QSignalSpy notificationSpy(&checker, &kdockw::ReleaseUpdateChecker::newReleaseAvailable);
    CHECK(checker.updateChannel() == static_cast<int>(kdockw::UpdateChannel::Stable));

    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(checker.latestReleaseVersion(), QStringLiteral("0.8.0"), 5000);
    CHECK(checker.latestReleaseDisplayVersion() == QLatin1String("v0.8.0"));
    CHECK_FALSE(checker.latestReleasePrerelease());
    CHECK(notificationSpy.count() == 1);

    checker.setUpdateChannel(static_cast<int>(kdockw::UpdateChannel::Beta));
    QTRY_COMPARE_WITH_TIMEOUT(checker.latestReleaseVersion(), QStringLiteral("0.8.1-beta.1"), 5000);
    CHECK(checker.latestReleaseDisplayVersion() == QLatin1String("v0.8.1-beta.1"));
    CHECK(checker.latestReleasePrerelease());
    CHECK(checker.updateChannel() == static_cast<int>(kdockw::UpdateChannel::Beta));
    CHECK(api.requestCount == 2);
    CHECK(notificationSpy.count() == 2);

    checker.setUpdateChannel(static_cast<int>(kdockw::UpdateChannel::Stable));
    QTRY_COMPARE_WITH_TIMEOUT(checker.latestReleaseVersion(), QStringLiteral("0.8.0"), 5000);
    CHECK(api.requestCount == 3);
    CHECK(checker.updateAvailable());
}

TEST_CASE("Release catalog follows GitHub pagination without losing the ETag", "[updates][catalog][pagination]")
{
    TemporarySettings config;
    LocalApi api;
    const QByteArray firstPage = jsonArray({release(QStringLiteral("0.7.2"))});
    const QByteArray secondPage = jsonArray({release(QStringLiteral("0.8.0"))});
    const QString nextUrl = api.url().toString() + QStringLiteral("?per_page=100&page=2");
    api.responseFactory = [&firstPage, &secondPage, &nextUrl](const QByteArray &request, int index) {
        if (index == 0) {
            CHECK(request.startsWith(QByteArrayLiteral("GET /repos/thicking/kdockw/releases?per_page=100")));
            return LocalApi::httpResponse(200, firstPage,
                                          {{QByteArrayLiteral("ETag"), QByteArrayLiteral("\"first\"")},
                                           {QByteArrayLiteral("Link"), ('<' + nextUrl.toUtf8() + QByteArrayLiteral(">; rel=\"next\""))}});
        }
        CHECK(request.contains(QByteArrayLiteral("page=2")));
        return LocalApi::httpResponse(200, secondPage);
    };

    kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.7.2"), api.url());
    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(checker.latestReleaseVersion(), QStringLiteral("0.8.0"), 5000);
    CHECK(api.requestCount == 2);
    CHECK(config.settings.releasesApiETag() == QLatin1String("\"first\""));
}

TEST_CASE("Update checker does not offer an equal or older stable version", "[updates][version][http]")
{
    for (const QString &availableVersion : {QStringLiteral("0.3.0"), QStringLiteral("0.2.9")}) {
        TemporarySettings config;
        LocalApi api;
        api.responseFactory = [availableVersion](const QByteArray &, int) {
            return LocalApi::httpResponse(200, jsonArray({release(availableVersion)}));
        };
        kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.3.0"), api.url());
        checker.checkManually();
        QTRY_COMPARE_WITH_TIMEOUT(checker.status(), kdockw::ReleaseUpdateChecker::UpToDate, 5000);
        CHECK_FALSE(checker.updateAvailable());
    }
}

TEST_CASE("Update checker stores 429 backoff and does not send another request before Retry-After", "[updates][http]")
{
    TemporarySettings config;
    LocalApi api;
    api.responseFactory = [](const QByteArray &, int) {
        return LocalApi::httpResponse(429, QByteArrayLiteral("{}"), {{QByteArrayLiteral("Retry-After"), QByteArrayLiteral("60")} });
    };

    kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.3.0"), api.url());
    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(checker.status(), kdockw::ReleaseUpdateChecker::Failed, 5000);
    CHECK_FALSE(config.settings.releaseApiRetryAfter().isEmpty());
    checker.checkManually();
    QTest::qWait(100);
    CHECK(api.requestCount == 1);
}

TEST_CASE("Update checker backs off after a rate-limited 403 response", "[updates][http]")
{
    TemporarySettings config;
    LocalApi api;
    api.responseFactory = [](const QByteArray &, int) {
        const qint64 reset = QDateTime::currentDateTimeUtc().toSecsSinceEpoch() + 60;
        return LocalApi::httpResponse(403, QByteArrayLiteral("{}"), {{QByteArrayLiteral("X-RateLimit-Reset"), QByteArray::number(reset)}});
    };

    kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.3.0"), api.url());
    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(checker.status(), kdockw::ReleaseUpdateChecker::Failed, 5000);
    CHECK_FALSE(config.settings.releaseApiRetryAfter().isEmpty());
    checker.checkManually();
    QTest::qWait(100);
    CHECK(api.requestCount == 1);
}

TEST_CASE("Update checker throttles automatic checks but keeps manual checks available", "[updates][settings]")
{
    TemporarySettings config;
    LocalApi api;
    api.responseFactory = [](const QByteArray &, int) { return LocalApi::httpResponse(200, QByteArrayLiteral("[]")); };
    config.settings.setLastAutomaticUpdateAttempt(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    config.settings.save();

    kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.3.0"), api.url());
    checker.checkAutomaticallyIfDue();
    QTest::qWait(50);
    CHECK(api.requestCount == 0);

    checker.setAutomaticChecksEnabled(false);
    CHECK_FALSE(checker.automaticChecksEnabled());
    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(checker.status(), kdockw::ReleaseUpdateChecker::UpToDate, 5000);
    CHECK(api.requestCount == 1);

    KDockWSettings restarted;
    restarted.setSharedConfig(KSharedConfig::openConfig(config.directory.filePath(QStringLiteral("kdockwrc")), KConfig::SimpleConfig));
    restarted.load();
    CHECK_FALSE(restarted.checkForUpdatesAutomatically());
    CHECK_FALSE(restarted.lastSuccessfulUpdateCheck().isEmpty());
}

TEST_CASE("Notification preference suppresses then announces a cached release once", "[updates][notifications]")
{
    TemporarySettings config;
    LocalApi api;
    api.responseFactory = [](const QByteArray &, int) {
        return LocalApi::httpResponse(200, jsonArray({release(QStringLiteral("0.3.1"))}));
    };
    config.settings.setNotifyAboutUpdates(false);
    kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.3.0"), api.url());
    QSignalSpy notificationSpy(&checker, &kdockw::ReleaseUpdateChecker::newReleaseAvailable);

    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(checker.status(), kdockw::ReleaseUpdateChecker::UpdateAvailable, 5000);
    CHECK(notificationSpy.count() == 0);
    CHECK(config.settings.lastNotifiedReleaseVersion().isEmpty());

    checker.setNotificationsEnabled(true);
    CHECK(notificationSpy.count() == 1);
    CHECK(config.settings.lastNotifiedReleaseVersion() == QLatin1String("0.3.1"));
    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(api.requestCount, 2, 5000);
    CHECK(notificationSpy.count() == 1);
}

TEST_CASE("Update checker announces a later release once after the previous version", "[updates][notifications]")
{
    TemporarySettings config;
    LocalApi api;
    api.responseFactory = [](const QByteArray &, int index) {
        const QString version = index == 0 ? QStringLiteral("0.3.1") : QStringLiteral("0.3.2");
        return LocalApi::httpResponse(200, jsonArray({release(version)}));
    };
    kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.3.0"), api.url());
    QSignalSpy notificationSpy(&checker, &kdockw::ReleaseUpdateChecker::newReleaseAvailable);

    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(checker.latestReleaseVersion(), QStringLiteral("0.3.1"), 5000);
    CHECK(notificationSpy.count() == 1);
    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(checker.latestReleaseVersion(), QStringLiteral("0.3.2"), 5000);
    CHECK(notificationSpy.count() == 2);
    CHECK(config.settings.lastNotifiedReleaseVersion() == QLatin1String("0.3.2"));
}

TEST_CASE("Update checker reports API failures without treating them as successful checks", "[updates][http]")
{
    TemporarySettings config;
    LocalApi api;
    api.responseFactory = [](const QByteArray &, int) { return LocalApi::httpResponse(200, QByteArrayLiteral("not json")); };
    kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.3.0"), api.url());
    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(checker.status(), kdockw::ReleaseUpdateChecker::Failed, 5000);
    CHECK(config.settings.lastSuccessfulUpdateCheck().isEmpty());
}

TEST_CASE("Update checker times out and safely cancels an outstanding request", "[updates][http]")
{
    TemporarySettings config;
    LocalApi api;
    api.responseFactory = [](const QByteArray &, int) { return QByteArray{}; };
    auto checker = std::make_unique<kdockw::ReleaseUpdateChecker>(&config.settings, QStringLiteral("0.3.0"), api.url(), nullptr, 100);
    checker->checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(checker->status(), kdockw::ReleaseUpdateChecker::Failed, 3000);
    checker->checkManually();
    CHECK(checker->checking());
    checker.reset(); // The pending QNetworkReply is aborted with the checker.
    QTest::qWait(50);
}

TEST_CASE("Update checker bounds response size", "[updates][http]")
{
    TemporarySettings config;
    LocalApi api;
    const QByteArray oversized(1024 * 1024 + 64, ' ');
    api.responseFactory = [&oversized](const QByteArray &, int) { return LocalApi::httpResponse(200, oversized); };
    kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.3.0"), api.url());
    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(checker.status(), kdockw::ReleaseUpdateChecker::Failed, 5000);
    CHECK(config.settings.lastSuccessfulUpdateCheck().isEmpty());
}

TEST_CASE("Diagnostic update mock selects 0.3.1 and 0.3.2 and records the safe release action", "[updates][diagnostic]")
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    TemporarySettings config;
    QTemporaryDir logDirectory;
    REQUIRE(logDirectory.isValid());
    const QString openLogPath = logDirectory.filePath(QStringLiteral("opened-release-urls.log"));
    LocalApi api;
    api.responseFactory = [](const QByteArray &request, int) {
        const QString version = QString::fromLatin1(requestHeader(request, QByteArrayLiteral("X-KDockW-Diagnostic-Release")));
        if (version != QLatin1String("0.3.1") && version != QLatin1String("0.3.2")) {
            return LocalApi::httpResponse(400);
        }
        const QByteArray etag = '"' + QByteArrayLiteral("mock-") + version.toUtf8() + '"';
        if (requestHeader(request, QByteArrayLiteral("If-None-Match")) == etag) {
            return LocalApi::httpResponse(304, {}, {{QByteArrayLiteral("ETag"), etag}});
        }
        return LocalApi::httpResponse(200, jsonArray({release(version)}), {{QByteArrayLiteral("ETag"), etag}});
    };

    kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.3.0"), api.url(), nullptr, 5000, true, openLogPath);
    QSignalSpy notificationSpy(&checker, &kdockw::ReleaseUpdateChecker::newReleaseAvailable);
    CHECK(checker.diagnosticMode());
    CHECK(checker.diagnosticReleaseVersion() == QLatin1String("0.3.1"));
    CHECK(checker.diagnosticFirstReleaseVersion() == QLatin1String("0.3.1"));
    CHECK(checker.diagnosticNextReleaseVersion() == QLatin1String("0.3.2"));

    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(checker.latestReleaseVersion(), QStringLiteral("0.3.1"), 5000);
    CHECK(notificationSpy.count() == 1);
    checker.openReleasePage();
    QFile openedLog(openLogPath);
    REQUIRE(openedLog.open(QIODevice::ReadOnly | QIODevice::Text));
    CHECK(QString::fromUtf8(openedLog.readAll()).contains(QStringLiteral("https://github.com/thicking/kdockw/releases/tag/kdockw-v0.3.1")));
    openedLog.close();

    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(api.requestCount, 2, 5000);
    CHECK(notificationSpy.count() == 1);

    checker.setDiagnosticReleaseVersion(QStringLiteral("0.3.2"));
    CHECK(checker.diagnosticReleaseVersion() == QLatin1String("0.3.2"));
    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(checker.latestReleaseVersion(), QStringLiteral("0.3.2"), 5000);
    CHECK(notificationSpy.count() == 2);
    checker.openReleasePage();
    REQUIRE(openedLog.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString lines = QString::fromUtf8(openedLog.readAll());
    CHECK(lines.count(QStringLiteral("https://github.com/thicking/kdockw/releases/tag/kdockw-v0.3.1")) == 1);
    CHECK(lines.count(QStringLiteral("https://github.com/thicking/kdockw/releases/tag/kdockw-v0.3.2")) == 1);
    checker.openReleasePageForVersion(QStringLiteral("0.3.2"), QUrl(QStringLiteral("https://example.org/")));
    CHECK(openedLog.size() == lines.toUtf8().size());

    KDockWSettings restarted;
    restarted.setSharedConfig(KSharedConfig::openConfig(config.directory.filePath(QStringLiteral("kdockwrc")), KConfig::SimpleConfig));
    restarted.load();
    CHECK(restarted.lastNotifiedReleaseVersion() == QLatin1String("0.3.2"));
    CHECK(restarted.releasesApiETag() == QLatin1String("\"mock-0.3.2\""));
#else
    TemporarySettings config;
    kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.3.0"));
    CHECK_FALSE(checker.diagnosticMode());
#endif
}

TEST_CASE("Diagnostic mock versions are computed above the installed version", "[updates][diagnostic]")
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    TemporarySettings config;
    kdockw::ReleaseUpdateChecker checker(&config.settings,
                                         QStringLiteral("0.8.0-dev"),
                                         QUrl(QStringLiteral("http://127.0.0.1:1/repos/thicking/kdockw/releases")),
                                         nullptr,
                                         5000,
                                         true,
                                         {});
    CHECK(checker.diagnosticFirstReleaseVersion() == QLatin1String("0.8.1"));
    CHECK(checker.diagnosticNextReleaseVersion() == QLatin1String("0.8.2"));
    CHECK(checker.diagnosticReleaseVersion() == QLatin1String("0.8.1"));

    checker.setDiagnosticReleaseVersion(QStringLiteral("0.8.2"));
    CHECK(checker.diagnosticReleaseVersion() == QLatin1String("0.8.2"));
    CHECK(checker.diagnosticFirstReleaseVersion() == QLatin1String("0.8.1"));

    checker.setDiagnosticReleaseVersion(QStringLiteral("0.8.1"));
    CHECK(checker.diagnosticReleaseVersion() == QLatin1String("0.8.1"));
    checker.setDiagnosticReleaseVersion(QStringLiteral("0.8.3"));
    CHECK(checker.diagnosticReleaseVersion() == QLatin1String("0.8.1"));
#else
    SUCCEED("Dynamic diagnostic versions are compiled only into diagnostic builds");
#endif
}

TEST_CASE("Production update checker cannot enable diagnostic mock mode", "[updates][diagnostic]")
{
#ifndef KDOCKW_DIAGNOSTIC_BUILD
    TemporarySettings config;
    kdockw::ReleaseUpdateChecker checker(&config.settings);
    CHECK_FALSE(checker.diagnosticMode());
    checker.setDiagnosticReleaseVersion(QStringLiteral("0.3.2"));
    CHECK(checker.diagnosticReleaseVersion() == QLatin1String("0.3.1"));
#else
    SUCCEED("Diagnostic mock controls are compiled only into diagnostic builds");
#endif
}

TEST_CASE("Automatic update scheduling uses successful checks and bounded retries", "[updates][schedule]")
{
    using kdockw::UpdateCheckAction;
    using kdockw::UpdateCheckInput;
    using kdockw::UpdateCheckReason;

    const QDateTime now = QDateTime::fromString(QStringLiteral("2026-11-29T12:00:00Z"), Qt::ISODate);
    REQUIRE(now.isValid());
    const auto ago = [&now](int seconds) { return now.addSecs(-seconds); };
    const auto fromNow = [&now](int seconds) { return now.addSecs(seconds); };

    auto input = [&now] {
        UpdateCheckInput value;
        value.now = now;
        return value;
    };

    {
        auto value = input();
        value.automaticChecksEnabled = false;
        const auto decision = kdockw::decideUpdateCheck(value);
        CHECK(decision.action == UpdateCheckAction::Disabled);
        CHECK(decision.reason == UpdateCheckReason::AutomaticChecksDisabled);
    }
    {
        auto value = input();
        value.checkInFlight = true;
        const auto decision = kdockw::decideUpdateCheck(value);
        CHECK(decision.action == UpdateCheckAction::Blocked);
        CHECK(decision.reason == UpdateCheckReason::CheckInFlight);
    }
    {
        const auto decision = kdockw::decideUpdateCheck(input());
        CHECK(decision.action == UpdateCheckAction::CheckNow);
        CHECK(decision.reason == UpdateCheckReason::NoHistory);
    }
    {
        auto value = input();
        value.lastSuccessfulCheck = ago(2 * 60 * 60 + 59 * 60);
        const auto decision = kdockw::decideUpdateCheck(value);
        CHECK(decision.action == UpdateCheckAction::Wait);
        CHECK(decision.reason == UpdateCheckReason::WaitingForInterval);
        CHECK(decision.dueAt == value.lastSuccessfulCheck->addSecs(kdockw::kAutomaticCheckIntervalSeconds));
    }
    {
        auto value = input();
        value.lastSuccessfulCheck = ago(3 * 60 * 60);
        const auto decision = kdockw::decideUpdateCheck(value);
        CHECK(decision.action == UpdateCheckAction::CheckNow);
    }
    {
        auto value = input();
        value.lastSuccessfulCheck = ago(4 * 60 * 60);
        value.lastAutomaticAttempt = ago(5 * 60);
        const auto decision = kdockw::decideUpdateCheck(value);
        CHECK(decision.action == UpdateCheckAction::Wait);
        CHECK(decision.reason == UpdateCheckReason::WaitingForTransientRetry);
        CHECK(decision.dueAt == value.lastAutomaticAttempt->addSecs(kdockw::kTransientRetryIntervalSeconds));
    }
    {
        auto value = input();
        value.lastSuccessfulCheck = ago(4 * 60 * 60);
        value.lastAutomaticAttempt = ago(16 * 60);
        const auto decision = kdockw::decideUpdateCheck(value);
        CHECK(decision.action == UpdateCheckAction::CheckNow);
    }
    {
        // A failed attempt never shortens the remaining successful interval.
        auto value = input();
        value.lastSuccessfulCheck = ago(60 * 60);
        value.lastAutomaticAttempt = ago(10 * 60);
        const auto decision = kdockw::decideUpdateCheck(value);
        CHECK(decision.action == UpdateCheckAction::Wait);
        CHECK(decision.reason == UpdateCheckReason::WaitingForInterval);
        CHECK(decision.dueAt == value.lastSuccessfulCheck->addSecs(kdockw::kAutomaticCheckIntervalSeconds));
    }
    {
        auto value = input();
        value.lastSuccessfulCheck = ago(4 * 60 * 60);
        value.retryAfter = fromNow(30 * 60);
        const auto decision = kdockw::decideUpdateCheck(value);
        CHECK(decision.action == UpdateCheckAction::Wait);
        CHECK(decision.reason == UpdateCheckReason::WaitingForRateLimit);
        CHECK(decision.dueAt == *value.retryAfter);
    }
    {
        // The later of the local retry and the server deadline wins.
        auto value = input();
        value.lastSuccessfulCheck = ago(4 * 60 * 60);
        value.lastAutomaticAttempt = ago(10 * 60);
        value.retryAfter = fromNow(20 * 60);
        const auto decision = kdockw::decideUpdateCheck(value);
        CHECK(decision.action == UpdateCheckAction::Wait);
        CHECK(decision.reason == UpdateCheckReason::WaitingForRateLimit);
        CHECK(decision.dueAt == *value.retryAfter);
    }
    {
        // Clock skew in either direction must not block checks indefinitely.
        auto value = input();
        value.lastSuccessfulCheck = fromNow(24 * 60 * 60);
        value.lastAutomaticAttempt = fromNow(60 * 60);
        value.retryAfter = fromNow(30 * 24 * 60 * 60);
        const auto decision = kdockw::decideUpdateCheck(value);
        CHECK(decision.action == UpdateCheckAction::CheckNow);
    }
    {
        // Diagnostic-only overrides still follow the same decision rules.
        auto value = input();
        value.lastSuccessfulCheck = ago(30);
        value.intervalSeconds = 60;
        const auto decision = kdockw::decideUpdateCheck(value);
        CHECK(decision.action == UpdateCheckAction::Wait);
        CHECK(decision.dueAt == value.lastSuccessfulCheck->addSecs(60));
    }
}

TEST_CASE("Automatic checks start at startup and reuse a recent successful check", "[updates][schedule][http]")
{
    TemporarySettings config;
    LocalApi api;
    api.responseFactory = [](const QByteArray &, int) { return LocalApi::httpResponse(200, QByteArrayLiteral("[]")); };

    kdockw::ReleaseUpdateChecker fresh(&config.settings, QStringLiteral("0.3.0"), api.url());
    fresh.checkAutomaticallyIfDue();
    QTRY_COMPARE_WITH_TIMEOUT(api.requestCount, 1, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(fresh.status(), kdockw::ReleaseUpdateChecker::UpToDate, 5000);
    CHECK_FALSE(config.settings.lastSuccessfulUpdateCheck().isEmpty());
    CHECK_FALSE(config.settings.lastAutomaticUpdateAttempt().isEmpty());

    TemporarySettings recent;
    recent.settings.setLastSuccessfulUpdateCheck(QDateTime::currentDateTimeUtc().addSecs(-2 * 60 * 60).toString(Qt::ISODateWithMs));
    recent.settings.save();
    kdockw::ReleaseUpdateChecker waiting(&recent.settings, QStringLiteral("0.3.0"), api.url());
    waiting.checkAutomaticallyIfDue();
    QTest::qWait(100);
    CHECK(api.requestCount == 1);
    const qint64 remaining = QDateTime::currentDateTimeUtc().secsTo(waiting.nextAutomaticCheckAt());
    CHECK(remaining > 59 * 60);
    CHECK(remaining <= 61 * 60);
}

TEST_CASE("A failed automatic check is retried after fifteen minutes and survives a restart", "[updates][schedule][http]")
{
    TemporarySettings config;
    LocalApi api;
    api.responseFactory = [](const QByteArray &, int) { return LocalApi::httpResponse(503, QByteArrayLiteral("{}")); };
    config.settings.setLastSuccessfulUpdateCheck(QDateTime::currentDateTimeUtc().addSecs(-4 * 60 * 60).toString(Qt::ISODateWithMs));
    config.settings.save();

    kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.3.0"), api.url());
    checker.checkAutomaticallyIfDue();
    QTRY_COMPARE_WITH_TIMEOUT(api.requestCount, 1, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(checker.status(), kdockw::ReleaseUpdateChecker::Failed, 5000);
    const qint64 retryIn = QDateTime::currentDateTimeUtc().secsTo(checker.nextAutomaticCheckAt());
    CHECK(retryIn > 13 * 60);
    CHECK(retryIn <= 15 * 60);

    // A second evaluation (startup or resume) must not bypass the persisted
    // backoff and create a request loop.
    checker.checkAutomaticallyIfDue();
    QTest::qWait(100);
    CHECK(api.requestCount == 1);

    KDockWSettings restarted;
    restarted.setSharedConfig(KSharedConfig::openConfig(config.directory.filePath(QStringLiteral("kdockwrc")), KConfig::SimpleConfig));
    restarted.load();
    CHECK_FALSE(restarted.lastAutomaticUpdateAttempt().isEmpty());
    kdockw::ReleaseUpdateChecker afterRestart(&restarted, QStringLiteral("0.3.0"), api.url());
    afterRestart.checkAutomaticallyIfDue();
    QTest::qWait(100);
    CHECK(api.requestCount == 1);
}

TEST_CASE("Manual checks respect server rate limits and show a clear reason", "[updates][schedule][manual]")
{
    TemporarySettings config;
    LocalApi api;
    api.responseFactory = [](const QByteArray &, int) { return LocalApi::httpResponse(200, QByteArrayLiteral("[]")); };
    const QDateTime retryAt = QDateTime::currentDateTimeUtc().addSecs(30 * 60);
    config.settings.setReleaseApiRetryAfter(retryAt.toString(Qt::ISODateWithMs));
    config.settings.save();

    kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.3.0"), api.url());
    checker.checkManually();
    QTest::qWait(100);
    CHECK(api.requestCount == 0);
    CHECK(checker.status() == kdockw::ReleaseUpdateChecker::Failed);
    CHECK_FALSE(checker.statusDetail().isEmpty());
    CHECK(checker.statusDetail().contains(QStringLiteral("GitHub")));
}

TEST_CASE("Successful manual checks update the three-hour automatic schedule", "[updates][schedule][manual]")
{
    TemporarySettings config;
    LocalApi api;
    api.responseFactory = [](const QByteArray &, int) { return LocalApi::httpResponse(200, QByteArrayLiteral("[]")); };
    config.settings.setLastSuccessfulUpdateCheck(QDateTime::currentDateTimeUtc().addSecs(-2 * 60 * 60).toString(Qt::ISODateWithMs));
    config.settings.save();

    kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.3.0"), api.url());
    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(checker.status(), kdockw::ReleaseUpdateChecker::UpToDate, 5000);
    const qint64 remaining = QDateTime::currentDateTimeUtc().secsTo(checker.nextAutomaticCheckAt());
    CHECK(remaining > 2 * 60 * 60 + 59 * 60);
    CHECK(remaining <= 3 * 60 * 60 + 5);
}

TEST_CASE("Ordinary 403 responses do not create a rate-limit deadline", "[updates][schedule][http]")
{
    TemporarySettings config;
    LocalApi api;
    api.responseFactory = [](const QByteArray &, int) { return LocalApi::httpResponse(403, QByteArrayLiteral("{}")); };
    kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.3.0"), api.url());
    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(checker.status(), kdockw::ReleaseUpdateChecker::Failed, 5000);
    CHECK(config.settings.releaseApiRetryAfter().isEmpty());
}

TEST_CASE("Rate-limit 403 and Retry-After dates are persisted", "[updates][schedule][http]")
{
    {
        TemporarySettings config;
        LocalApi api;
        api.responseFactory = [](const QByteArray &, int) {
            const qint64 reset = QDateTime::currentDateTimeUtc().toSecsSinceEpoch() + 120;
            return LocalApi::httpResponse(403,
                                          QByteArrayLiteral("{\"message\":\"API rate limit exceeded\"}"),
                                          {{QByteArrayLiteral("X-RateLimit-Remaining"), QByteArrayLiteral("0")},
                                           {QByteArrayLiteral("X-RateLimit-Reset"), QByteArray::number(reset)}});
        };
        kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.3.0"), api.url());
        checker.checkManually();
        QTRY_COMPARE_WITH_TIMEOUT(checker.status(), kdockw::ReleaseUpdateChecker::Failed, 5000);
        CHECK_FALSE(config.settings.releaseApiRetryAfter().isEmpty());
    }
    {
        TemporarySettings config;
        LocalApi api;
        api.responseFactory = [](const QByteArray &, int) {
            const QByteArray date = QDateTime::currentDateTimeUtc()
                                        .addSecs(90)
                                        .toString(QStringLiteral("ddd, dd MMM yyyy HH:mm:ss 'GMT'"))
                                        .toLatin1();
            return LocalApi::httpResponse(429, QByteArrayLiteral("{}"), {{QByteArrayLiteral("Retry-After"), date}});
        };
        kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.3.0"), api.url());
        checker.checkManually();
        QTRY_COMPARE_WITH_TIMEOUT(checker.status(), kdockw::ReleaseUpdateChecker::Failed, 5000);
        const QDateTime stored = QDateTime::fromString(config.settings.releaseApiRetryAfter(), Qt::ISODateWithMs);
        REQUIRE(stored.isValid());
        const qint64 seconds = QDateTime::currentDateTimeUtc().secsTo(stored);
        CHECK(seconds > 60);
        CHECK(seconds <= 95);
    }
}

TEST_CASE("A valid 304 refreshes the successful-check timestamp and the schedule", "[updates][schedule][http][etag]")
{
    TemporarySettings config;
    LocalApi api;
    api.responseFactory = [](const QByteArray &request, int) {
        CHECK(request.contains(QByteArrayLiteral("If-None-Match: \"v3\"")));
        return LocalApi::httpResponse(304);
    };
    const QString old = QDateTime::currentDateTimeUtc().addSecs(-60 * 60).toString(Qt::ISODateWithMs);
    config.settings.setCachedReleaseVersion(QStringLiteral("0.3.1"));
    config.settings.setCachedReleaseUrl(kdockw::canonicalReleaseUrl(QStringLiteral("0.3.1")).toString(QUrl::FullyEncoded));
    config.settings.setReleasesApiETag(QStringLiteral("\"v3\""));
    config.settings.setLastSuccessfulUpdateCheck(old);
    config.settings.setLastAutomaticUpdateAttempt(old);
    config.settings.save();

    kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.3.0"), api.url());
    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(checker.status(), kdockw::ReleaseUpdateChecker::UpdateAvailable, 5000);
    CHECK(config.settings.lastSuccessfulUpdateCheck() != old);
    const qint64 remaining = QDateTime::currentDateTimeUtc().secsTo(checker.nextAutomaticCheckAt());
    CHECK(remaining > 2 * 60 * 60 + 59 * 60);
}

TEST_CASE("Exhausted X-RateLimit-Remaining delays the next check", "[updates][schedule][http]")
{
    TemporarySettings config;
    LocalApi api;
    api.responseFactory = [](const QByteArray &, int) {
        const qint64 reset = QDateTime::currentDateTimeUtc().toSecsSinceEpoch() + 300;
        return LocalApi::httpResponse(200,
                                      QByteArrayLiteral("[]"),
                                      {{QByteArrayLiteral("X-RateLimit-Remaining"), QByteArrayLiteral("0")},
                                       {QByteArrayLiteral("X-RateLimit-Reset"), QByteArray::number(reset)}});
    };
    kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.3.0"), api.url());
    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(checker.status(), kdockw::ReleaseUpdateChecker::UpToDate, 5000);
    CHECK_FALSE(config.settings.releaseApiRetryAfter().isEmpty());
    // The successful check still starts a fresh three-hour interval; the
    // five-minute reset only matters when it is later than that interval.
    const qint64 remaining = QDateTime::currentDateTimeUtc().secsTo(checker.nextAutomaticCheckAt());
    CHECK(remaining > 2 * 60 * 60 + 59 * 60);
    CHECK(remaining <= 3 * 60 * 60 + 5);
}

TEST_CASE("Manual checks never create a second parallel request", "[updates][schedule][manual]")
{
    TemporarySettings config;
    LocalApi api;
    api.responseFactory = [](const QByteArray &, int) { return LocalApi::httpResponse(200, QByteArrayLiteral("[]")); };
    kdockw::ReleaseUpdateChecker checker(&config.settings, QStringLiteral("0.3.0"), api.url());
    checker.checkManually();
    checker.checkManually();
    QTRY_COMPARE_WITH_TIMEOUT(checker.status(), kdockw::ReleaseUpdateChecker::UpToDate, 5000);
    CHECK(api.requestCount == 1);
}
