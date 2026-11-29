// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#include "config/applicationconfig.h"

#include <catch2/catch_test_macros.hpp>

#include <KConfigGroup>

#include <QDir>
#include <QFileInfo>
#include <QTemporaryDir>

namespace
{
class ScopedEnvironmentVariable
{
public:
    ScopedEnvironmentVariable(const char *name, const QByteArray &value)
        : m_name(name)
        , m_wasSet(qEnvironmentVariableIsSet(name))
        , m_previous(qgetenv(name))
    {
        qputenv(name, value);
    }

    ~ScopedEnvironmentVariable()
    {
        if (m_wasSet) {
            qputenv(m_name.constData(), m_previous);
        } else {
            qunsetenv(m_name.constData());
        }
    }

private:
    QByteArray m_name;
    bool m_wasSet;
    QByteArray m_previous;
};
} // namespace

TEST_CASE("Diagnostic startup uses explicit config and never replaces XDG paths", "[settings][diagnostic][environment]")
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    const QString diagnosticHome = directory.filePath(QStringLiteral("diagnostic"));
    const QString productionConfigHome = directory.filePath(QStringLiteral("production-config"));
    const QString productionDataHome = directory.filePath(QStringLiteral("production-data"));
    const QString productionCacheHome = directory.filePath(QStringLiteral("production-cache"));
    const QString diagnosticConfig = diagnosticHome + QStringLiteral("/kdockwrc");
    REQUIRE(QDir().mkpath(diagnosticHome));
    REQUIRE(QDir().mkpath(productionConfigHome));
    REQUIRE(QDir().mkpath(productionDataHome));
    REQUIRE(QDir().mkpath(productionCacheHome));

    ScopedEnvironmentVariable diagnosticConfigVariable("KDOCKW_DIAGNOSTIC_CONFIG", diagnosticConfig.toUtf8());
    ScopedEnvironmentVariable geometryTrace("KDOCKW_GEOMETRY_TRACE", QByteArrayLiteral("1"));
    ScopedEnvironmentVariable previewCapture("KDOCKW_PREVIEW_CAPTURE_MODE", QByteArrayLiteral("auto"));
    ScopedEnvironmentVariable mediaDiagnostics("KDOCKW_MEDIA_DIAGNOSTICS", QByteArrayLiteral("1"));
    ScopedEnvironmentVariable objectCensus("KDOCKW_OBJECT_CENSUS", QByteArrayLiteral("1"));
    ScopedEnvironmentVariable configHome("XDG_CONFIG_HOME", productionConfigHome.toUtf8());
    ScopedEnvironmentVariable dataHome("XDG_DATA_HOME", productionDataHome.toUtf8());
    ScopedEnvironmentVariable cacheHome("XDG_CACHE_HOME", productionCacheHome.toUtf8());
    ScopedEnvironmentVariable dataDirs("XDG_DATA_DIRS", QByteArrayLiteral("/custom/share:/usr/share"));
    ScopedEnvironmentVariable customValue("KDOCKW_CUSTOM_USER_SWITCH", QByteArrayLiteral("internal"));
    ScopedEnvironmentVariable userValue("MY_CUSTOM_USER_VARIABLE", QByteArrayLiteral("keep-me"));

    const QProcessEnvironment launchEnvironment = kdockw::applicationLaunchEnvironment();
    CHECK(launchEnvironment.value(QStringLiteral("XDG_CONFIG_HOME")) == productionConfigHome);
    CHECK(launchEnvironment.value(QStringLiteral("XDG_DATA_HOME")) == productionDataHome);
    CHECK(launchEnvironment.value(QStringLiteral("XDG_DATA_DIRS")) == QLatin1String("/custom/share:/usr/share"));
    CHECK_FALSE(launchEnvironment.contains(QStringLiteral("KDOCKW_GEOMETRY_TRACE")));
    CHECK_FALSE(launchEnvironment.contains(QStringLiteral("KDOCKW_DIAGNOSTIC_CONFIG")));

    // Bootstrap flags are cached before the first external launch.
    CHECK(kdockw::diagnosticConfigPath() == diagnosticConfig);
    CHECK(kdockw::diagnosticMediaLoggingEnabled());
    CHECK(kdockw::diagnosticObjectCensusEnabled());
    CHECK(kdockw::applicationConfig()->name() == diagnosticConfig);

    kdockw::clearDiagnosticLaunchEnvironment();

    CHECK_FALSE(qEnvironmentVariableIsSet("KDOCKW_DIAGNOSTIC_CONFIG"));
    CHECK_FALSE(qEnvironmentVariableIsSet("KDOCKW_GEOMETRY_TRACE"));
    CHECK_FALSE(qEnvironmentVariableIsSet("KDOCKW_PREVIEW_CAPTURE_MODE"));
    CHECK_FALSE(qEnvironmentVariableIsSet("KDOCKW_MEDIA_DIAGNOSTICS"));
    CHECK_FALSE(qEnvironmentVariableIsSet("KDOCKW_OBJECT_CENSUS"));
    CHECK_FALSE(qEnvironmentVariableIsSet("KDOCKW_CUSTOM_USER_SWITCH"));
    CHECK(qEnvironmentVariable("MY_CUSTOM_USER_VARIABLE") == QLatin1String("keep-me"));

    CHECK(qEnvironmentVariable("XDG_CONFIG_HOME") == productionConfigHome);
    CHECK(qEnvironmentVariable("XDG_DATA_HOME") == productionDataHome);
    CHECK(qEnvironmentVariable("XDG_CACHE_HOME") == productionCacheHome);
    CHECK(qEnvironmentVariable("XDG_DATA_DIRS") == QLatin1String("/custom/share:/usr/share"));

    // Cached values remain usable after the inherited environment is cleaned.
    CHECK(kdockw::diagnosticConfigPath() == diagnosticConfig);
    CHECK(kdockw::diagnosticMediaLoggingEnabled());
    CHECK(kdockw::diagnosticObjectCensusEnabled());
    CHECK(kdockw::applicationConfig()->name() == diagnosticConfig);

    // Diagnostic settings must be written only to the explicit config file.
    const auto config = kdockw::applicationConfig();
    config->group(QStringLiteral("General")).writeEntry(QStringLiteral("Language"), QStringLiteral("ru"));
    config->sync();
    CHECK_FALSE(QFileInfo::exists(productionConfigHome + QStringLiteral("/kdockwrc")));
    CHECK(QFileInfo::exists(diagnosticConfig));
#else
    SUCCEED("Diagnostic environment routing is compiled only in diagnostic builds");
#endif
}
