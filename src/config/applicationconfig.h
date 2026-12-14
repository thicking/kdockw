// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#pragma once

#include <KSharedConfig>

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>

#include "platform/gpuseselection.h"
#include <QUrl>

namespace kdockw
{

inline QString diagnosticConfigPath()
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    static const QString path = [] {
        const QString value = qEnvironmentVariable("KDOCKW_DIAGNOSTIC_CONFIG");
        return !value.isEmpty() && QFileInfo(value).isAbsolute() ? value : QString{};
    }();
    return path;
#endif
    return {};
}

inline QString diagnosticPlasmaConfigHome()
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    static const QString path = [] {
        const QString value = qEnvironmentVariable("KDOCKW_PLASMA_CONFIG_HOME");
        return !value.isEmpty() && QFileInfo(value).isAbsolute() ? value : QString{};
    }();
    return path;
#else
    return {};
#endif
}

inline bool diagnosticMediaLoggingEnabled()
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    static const bool enabled = qEnvironmentVariableIsSet("KDOCKW_MEDIA_DIAGNOSTICS");
    return enabled;
#else
    return false;
#endif
}

inline bool diagnosticObjectCensusEnabled()
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    static const bool enabled = qEnvironmentVariable("KDOCKW_OBJECT_CENSUS") == QLatin1String("1");
    return enabled;
#else
    return false;
#endif
}

inline bool diagnosticTaskLoggingEnabled()
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    if (const auto *app = QCoreApplication::instance()) {
        return app->property("kdockw.taskDiagnosticsEnabled").toBool();
    }
    return qEnvironmentVariableIntValue("KDOCKW_TASK_DIAGNOSTICS") == 1;
#else
    return false;
#endif
}

inline bool diagnosticReleaseMockModeEnabled()
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    static const bool enabled = qEnvironmentVariableIntValue("KDOCKW_DIAGNOSTIC_RELEASE_MOCK") == 1;
    return enabled;
#else
    return false;
#endif
}

inline QUrl diagnosticReleaseMockApiUrl()
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    static const QUrl url = [] {
        const QUrl candidate(qEnvironmentVariable("KDOCKW_DIAGNOSTIC_RELEASE_API_URL"), QUrl::StrictMode);
        const bool loopback = candidate.host() == QLatin1String("127.0.0.1") || candidate.host() == QLatin1String("::1");
        if (!candidate.isValid() || candidate.scheme() != QLatin1String("http") || !loopback || candidate.port(-1) < 1
            || !candidate.userInfo().isEmpty() || !candidate.query().isEmpty() || !candidate.fragment().isEmpty()
            || candidate.path() != QLatin1String("/repos/thicking/kdockw/releases")) {
            return QUrl{};
        }
        return candidate;
    }();
    return url;
#else
    return {};
#endif
}

inline QString diagnosticDownloadsDirectory()
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    static const QString path = [] {
        const QString value = qEnvironmentVariable("KDOCKW_DIAGNOSTIC_DOWNLOADS_DIR");
        return !value.isEmpty() && QFileInfo(value).isAbsolute() ? QDir::cleanPath(value) : QString{};
    }();
    return path;
#else
    return {};
#endif
}

inline QString diagnosticReleaseOpenLogPath()
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    static const QString path = [] {
        const QString value = qEnvironmentVariable("KDOCKW_DIAGNOSTIC_RELEASE_OPEN_LOG");
        return QFileInfo(value).isAbsolute() ? value : QString{};
    }();
    return path;
#else
    return {};
#endif
}

inline int diagnosticUpdateIntervalSeconds()
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    static const int seconds = [] {
        const int value = qEnvironmentVariableIntValue("KDOCKW_DIAGNOSTIC_UPDATE_INTERVAL_SECONDS");
        return value >= 10 && value <= 24 * 60 * 60 ? value : 0;
    }();
    return seconds;
#else
    return 0;
#endif
}

inline int diagnosticUpdateRetrySeconds()
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    static const int seconds = [] {
        const int value = qEnvironmentVariableIntValue("KDOCKW_DIAGNOSTIC_UPDATE_RETRY_SECONDS");
        return value >= 5 && value <= 60 * 60 ? value : 0;
    }();
    return seconds;
#else
    return 0;
#endif
}

/**
 * Environment for direct QProcess children that are not launched through KIO.
 * Standard XDG values are preserved; internal KDOCKW_* bootstrap switches are
 * not passed to external programs.
 */
inline QProcessEnvironment applicationLaunchEnvironment()
{
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    const QStringList keys = environment.keys();
    for (const QString &key : keys) {
        if (key.startsWith(QLatin1String("KDOCKW_"))) {
            environment.remove(key);
        }
    }
    // KDockW's GPU choice is for its own renderer only; launched applications
    // keep the session's GPU environment.
    removeGpuSelectionOverrides(environment);
    return environment;
}

inline void clearDiagnosticLaunchEnvironment()
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    // All startup consumers have read their diagnostic flags by the time this
    // runs. KDockW-prefixed variables are internal switches, so remove them
    // before the event loop can launch an external application. Standard XDG
    // paths are never touched.
    const QStringList keys = QProcessEnvironment::systemEnvironment().keys();
    for (const QString &key : keys) {
        if (key.startsWith(QLatin1String("KDOCKW_"))) {
            qunsetenv(key.toUtf8().constData());
        }
    }
#endif
}

/**
 * Open KDockW's settings. Diagnostic builds may redirect only this file via
 * KDOCKW_DIAGNOSTIC_CONFIG; the Plasma/XDG environment remains untouched.
 */
inline KSharedConfig::Ptr applicationConfig()
{
    const QString path = diagnosticConfigPath();
    if (!path.isEmpty()) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        return KSharedConfig::openConfig(path, KConfig::SimpleConfig);
    }
    return KSharedConfig::openConfig(QStringLiteral("kdockwrc"));
}

} // namespace kdockw
