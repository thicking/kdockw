// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#include "utils/launchenvironment.h"

#include <QByteArray>
#include <QFile>
#include <QProcessEnvironment>
#include <QTemporaryDir>

#include <cstdio>

namespace
{

bool check(bool condition, const char *message)
{
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
    }
    return condition;
}

QByteArray value(const char *name)
{
    return qgetenv(name);
}

} // namespace

int main()
{
    QTemporaryDir directory;
    if (!check(directory.isValid(), "temporary directory")) {
        return 1;
    }
    const QString environmentFile = directory.filePath(QStringLiteral("production-environment"));
    QFile file(environmentFile);
    if (!check(file.open(QIODevice::WriteOnly | QIODevice::Text), "write production environment file")) {
        return 1;
    }
    file.write("XDG_CONFIG_HOME=/prod/config\n"
               "unset:XDG_DATA_HOME\n"
               "XDG_CACHE_HOME=/prod/cache\n"
               "XDG_DATA_DIRS=/prod/share:/usr/share\n"
               "XDG_RUNTIME_DIR=/run/user/1000\n"
               "unset:QT_LOGGING_RULES\n"
               "unset:QT_QUICK_CONTROLS_STYLE\n"
               "unset:QT_MESSAGE_PATTERN\n"
               "unset:WAYLAND_DEBUG\n"
               "unset:LD_PRELOAD\n");
    file.close();

    qputenv("KDOCKW_DIAGNOSTIC_CONFIG", directory.filePath(QStringLiteral("kdockwrc")).toUtf8());
    qputenv("KDOCKW_DIAGNOSTIC_PRODUCTION_ENV_FILE", environmentFile.toUtf8());
    qputenv("XDG_CONFIG_HOME", "/diag/config");
    qputenv("XDG_DATA_HOME", "/diag/data");
    qputenv("XDG_CACHE_HOME", "/diag/cache");
    qputenv("XDG_DATA_DIRS", "/diag/share");
    qputenv("XDG_RUNTIME_DIR", "/run/user/1000");
    qputenv("KDOCKW_GEOMETRY_TRACE", "1");
    qputenv("KDOCKW_PREVIEW_CAPTURE_MODE", "cpu-only");
    qputenv("QT_LOGGING_RULES", "kf.notifications.debug=true");

    kdockw::LaunchEnvironment::initialize();

    const QProcessEnvironment application = kdockw::LaunchEnvironment::forApplication();
    if (!check(application.value(QStringLiteral("XDG_CONFIG_HOME")) == QLatin1String("/prod/config"), "production config home")) {
        return 1;
    }
    if (!check(!application.contains(QStringLiteral("XDG_DATA_HOME")), "original absence of data home")) {
        return 1;
    }
    if (!check(application.value(QStringLiteral("XDG_CACHE_HOME")) == QLatin1String("/prod/cache"), "production cache home")) {
        return 1;
    }
    if (!check(application.value(QStringLiteral("XDG_DATA_DIRS")) == QLatin1String("/prod/share:/usr/share"), "production data dirs")) {
        return 1;
    }
    if (!check(application.value(QStringLiteral("XDG_RUNTIME_DIR")) == QLatin1String("/run/user/1000"), "runtime dir preserved")) {
        return 1;
    }
    if (!check(!application.contains(QStringLiteral("KDOCKW_GEOMETRY_TRACE")), "diagnostic geometry variable removed")) {
        return 1;
    }
    if (!check(!application.contains(QStringLiteral("KDOCKW_PREVIEW_CAPTURE_MODE")), "diagnostic preview variable removed")) {
        return 1;
    }
    if (!check(!application.contains(QStringLiteral("QT_LOGGING_RULES")), "diagnostic logging rules removed")) {
        return 1;
    }

    {
        kdockw::LaunchEnvironment::ScopedProduction guard;
        if (!check(value("XDG_CONFIG_HOME") == QByteArray("/prod/config"), "scoped production config")) {
            return 1;
        }
        if (!check(!qEnvironmentVariableIsSet("XDG_DATA_HOME"), "scoped absence of data home")) {
            return 1;
        }
        if (!check(!qEnvironmentVariableIsSet("KDOCKW_GEOMETRY_TRACE"), "scoped removal of diagnostic variable")) {
            return 1;
        }
        {
            kdockw::LaunchEnvironment::ScopedProduction nested;
            if (!check(value("XDG_CONFIG_HOME") == QByteArray("/prod/config"), "nested scoped production config")) {
                return 1;
            }
        }
        if (!check(value("XDG_CONFIG_HOME") == QByteArray("/prod/config"), "nested guard restored too early")) {
            return 1;
        }
    }
    if (!check(value("XDG_CONFIG_HOME") == QByteArray("/diag/config"), "diagnostic config restored")) {
        return 1;
    }
    if (!check(value("XDG_DATA_HOME") == QByteArray("/diag/data"), "diagnostic data restored")) {
        return 1;
    }
    if (!check(value("KDOCKW_GEOMETRY_TRACE") == QByteArray("1"), "diagnostic variable restored")) {
        return 1;
    }
    if (!check(value("QT_LOGGING_RULES") == QByteArray("kf.notifications.debug=true"), "logging rules restored")) {
        return 1;
    }

    std::puts("Launch environment tests passed.");
    return 0;
}
