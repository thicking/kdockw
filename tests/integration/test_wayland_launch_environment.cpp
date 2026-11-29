// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

// Live regression test for the diagnostic environment refactoring.
//
// A real Wayland surface makes KIO request an activation token asynchronously.
// The child is therefore forked after ApplicationLauncherJob::start() returns,
// which is exactly the path that leaked the old global XDG overrides. The test
// proves that the normal user environment survives and that KDOCKW_* bootstrap
// switches are removed before the launch.
//
// This test opens a small real window and launches a helper. It is opt-in:
// set KDOCKW_WAYLAND_INTEGRATION=1 and run it inside the active Plasma Wayland
// session. Without that variable it exits with 77 (CTest SKIP).

#include "config/applicationconfig.h"

#include <KIO/ApplicationLauncherJob>
#include <KService>

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThread>
#include <QWindow>

#include <cstdio>

namespace
{
constexpr int skipped = 77;

QString readValue(const QByteArray &contents, const QByteArray &key)
{
    for (const QByteArray &line : contents.split('\n')) {
        const int equals = line.indexOf('=');
        if (equals < 0) {
            continue;
        }
        if (line.left(equals) == key) {
            return QString::fromUtf8(line.mid(equals + 1));
        }
    }
    return {};
}

bool expectEqual(const QByteArray &contents, const QByteArray &key, const QString &expected)
{
    const QString actual = readValue(contents, key);
    if (actual != expected) {
        std::fprintf(stderr, "FAIL: %s expected '%s', got '%s'\n", key.constData(), qPrintable(expected), qPrintable(actual));
        return false;
    }
    return true;
}

bool expectEmpty(const QByteArray &contents, const QByteArray &key)
{
    const QString actual = readValue(contents, key);
    if (!actual.isEmpty()) {
        std::fprintf(stderr, "FAIL: %s leaked into the child: '%s'\n", key.constData(), qPrintable(actual));
        return false;
    }
    return true;
}
} // namespace

int main(int argc, char **argv)
{
    if (qEnvironmentVariable("KDOCKW_WAYLAND_INTEGRATION") != QLatin1String("1")) {
        std::fprintf(stderr, "SKIP: set KDOCKW_WAYLAND_INTEGRATION=1 inside a Plasma Wayland session\n");
        return skipped;
    }
    if (qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")) {
        std::fprintf(stderr, "SKIP: WAYLAND_DISPLAY is not set\n");
        return skipped;
    }
    if (argc != 2) {
        std::fprintf(stderr, "Usage: %s <launch-fixture>\n", argv[0]);
        return 2;
    }

    // KWin grants a real activation token only to a client whose executable is
    // described by a desktop entry with the activation-feedback interface.
    // Install a temporary, uniquely named entry in the normal user data home
    // and remove it again after the check.
    const QString appDesktopId = QStringLiteral("kdockw-wayland-launch-environment-test.desktop");
    QString dataHome = qEnvironmentVariable("XDG_DATA_HOME");
    if (dataHome.isEmpty()) {
        dataHome = qEnvironmentVariable("HOME") + QStringLiteral("/.local/share");
    }
    const QString appDesktopPath = dataHome + QStringLiteral("/applications/") + appDesktopId;
    const QString testExecutable = QFileInfo(QStringLiteral("/proc/self/exe")).canonicalFilePath();
    const bool installAppDesktop = !testExecutable.isEmpty();
    if (installAppDesktop) {
        QDir().mkpath(QFileInfo(appDesktopPath).absolutePath());
        QFile desktop(appDesktopPath);
        if (desktop.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            QTextStream stream(&desktop);
            stream << "[Desktop Entry]\n"
                   << "Type=Application\n"
                   << "Name=KDockW Wayland Launch Environment Test\n"
                   << "NoDisplay=true\n"
                   << "Terminal=false\n"
                   << "Exec=" << testExecutable << "\n"
                   << "X-KDE-Wayland-Interfaces=org_kde_plasma_window_management,"
                      "org_kde_plasma_activation_feedback,zkde_screencast_unstable_v1\n";
            desktop.close();
            QFile::setPermissions(appDesktopPath,
                                  QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner
                                      | QFileDevice::ReadGroup | QFileDevice::ExeGroup
                                      | QFileDevice::ReadOther | QFileDevice::ExeOther);
            QProcess::execute(QStringLiteral("kbuildsycoca6"), {});
        }
    }
    const auto removeAppDesktop = [&] {
        if (installAppDesktop && QFile::exists(appDesktopPath)) {
            QFile::remove(appDesktopPath);
            QProcess::execute(QStringLiteral("kbuildsycoca6"), {});
        }
    };

    QGuiApplication app(argc, argv);
    if (app.platformName() != QLatin1String("wayland")) {
        std::fprintf(stderr, "SKIP: platform is '%s', not wayland\n", qPrintable(app.platformName()));
        removeAppDesktop();
        return skipped;
    }
    QGuiApplication::setDesktopFileName(QStringLiteral("kdockw-wayland-launch-environment-test"));

    // A mapped surface is required for KIO to request a real activation token.
    QWindow window;
    window.setTitle(QStringLiteral("KDockW launch environment integration test"));
    window.resize(48, 48);
    window.show();
    {
        QElapsedTimer exposure;
        exposure.start();
        while (!window.isExposed() && exposure.elapsed() < 3000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            QThread::msleep(10);
        }
    }
    if (!window.isExposed()) {
        std::fprintf(stderr, "SKIP: the Wayland surface was not exposed\n");
        removeAppDesktop();
        return skipped;
    }

    const QProcessEnvironment normal = QProcessEnvironment::systemEnvironment();
    const QString expectedConfigHome = normal.value(QStringLiteral("XDG_CONFIG_HOME"));
    const QString expectedDataHome = normal.value(QStringLiteral("XDG_DATA_HOME"));
    const QString expectedCacheHome = normal.value(QStringLiteral("XDG_CACHE_HOME"));
    const QString expectedDataDirs = normal.value(QStringLiteral("XDG_DATA_DIRS"));
    const QString expectedRuntimeDir = normal.value(QStringLiteral("XDG_RUNTIME_DIR"));

    QTemporaryDir directory;
    if (!directory.isValid()) {
        std::fprintf(stderr, "FAIL: cannot create the temporary fixture directory\n");
        removeAppDesktop();
        return 1;
    }
    const QString outputPath = directory.filePath(QStringLiteral("child-environment.txt"));
    const QString desktopPath = directory.filePath(QStringLiteral("launch-fixture.desktop"));
    {
        QFile desktop(desktopPath);
        if (!desktop.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            std::fprintf(stderr, "FAIL: cannot write the fixture desktop file\n");
            removeAppDesktop();
            return 1;
        }
        QTextStream stream(&desktop);
        stream << "[Desktop Entry]\n"
               << "Type=Application\n"
               << "Name=KDockW launch environment fixture\n"
               << "NoDisplay=true\n"
               << "Terminal=false\n"
               << "Exec=" << argv[1] << "\n";
    }
    // KService only trusts a non-root-owned desktop file when it is executable.
    QFile::setPermissions(desktopPath,
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner
                              | QFileDevice::ReadGroup | QFileDevice::ExeGroup
                              | QFileDevice::ReadOther | QFileDevice::ExeOther);

    // Simulate the diagnostic bootstrap flags. They are consumed during startup
    // and must be gone before the first external launch.
    qputenv("KDOCKW_GEOMETRY_TRACE", "1");
    qputenv("KDOCKW_PREVIEW_CAPTURE_MODE", "cpu-only");
    qputenv("KDOCKW_MEDIA_DIAGNOSTICS", "1");
    kdockw::clearDiagnosticLaunchEnvironment();

    if (qEnvironmentVariableIsSet("KDOCKW_GEOMETRY_TRACE") || qEnvironmentVariableIsSet("KDOCKW_PREVIEW_CAPTURE_MODE")
        || qEnvironmentVariableIsSet("KDOCKW_MEDIA_DIAGNOSTICS")) {
        std::fprintf(stderr, "FAIL: diagnostic bootstrap variables were not cleared before launch\n");
        return 1;
    }

    qputenv("TEST_FIXTURE_OUTPUT", outputPath.toUtf8());

    KService::Ptr service(new KService(desktopPath));
    if (!service->isValid()) {
        std::fprintf(stderr, "FAIL: the fixture desktop file is not a valid KService\n");
        removeAppDesktop();
        return 1;
    }

    int jobError = -1;
    auto *job = new KIO::ApplicationLauncherJob(service, &app);
    QObject::connect(job, &KJob::result, &app, [&jobError](KJob *finished) {
        jobError = finished->error();
    });
    job->start();

    QElapsedTimer deadline;
    deadline.start();
    while (deadline.elapsed() < 10000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        if (QFile::exists(outputPath)) {
            QFile output(outputPath);
            if (output.open(QIODevice::ReadOnly) && output.size() > 0) {
                break;
            }
        }
        QThread::msleep(20);
    }

    QFile output(outputPath);
    if (!output.open(QIODevice::ReadOnly)) {
        std::fprintf(stderr, "FAIL: the child did not report its environment (job error %d)\n", jobError);
        removeAppDesktop();
        return 1;
    }
    const QByteArray contents = output.readAll();
    if (contents.isEmpty()) {
        std::fprintf(stderr, "FAIL: the child environment report is empty (job error %d)\n", jobError);
        removeAppDesktop();
        return 1;
    }

    bool ok = true;
    ok = expectEqual(contents, "XDG_CONFIG_HOME", expectedConfigHome) && ok;
    ok = expectEqual(contents, "XDG_DATA_HOME", expectedDataHome) && ok;
    ok = expectEqual(contents, "XDG_CACHE_HOME", expectedCacheHome) && ok;
    ok = expectEqual(contents, "XDG_DATA_DIRS", expectedDataDirs) && ok;
    ok = expectEqual(contents, "XDG_RUNTIME_DIR", expectedRuntimeDir) && ok;
    ok = expectEmpty(contents, "KDOCKW_GEOMETRY_TRACE") && ok;
    ok = expectEmpty(contents, "KDOCKW_PREVIEW_CAPTURE_MODE") && ok;
    ok = expectEmpty(contents, "KDOCKW_MEDIA_DIAGNOSTICS") && ok;
    const QString token = readValue(contents, "XDG_ACTIVATION_TOKEN_VALUE");
    if (token.isEmpty() || !token.startsWith(QLatin1String("kwin-"))) {
        std::fprintf(stderr, "FAIL: the child did not receive a real KWin activation token: '%s'\n", qPrintable(token));
        ok = false;
    }

    removeAppDesktop();
    if (ok) {
        std::printf("PASS: asynchronous Wayland launch preserved the normal XDG environment and no KDOCKW_* leaked\n");
        return 0;
    }
    return 1;
}
