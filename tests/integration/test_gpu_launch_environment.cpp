// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

// Integration check for the dock's GPU environment guard.
//
// The dock changes DRI_PRIME / NVIDIA offload variables for its own process.
// Applications started from the dock must receive the session's original
// values. This test launches a real child process through
// KIO::ApplicationLauncherJob with the same GpuEnvironmentGuard placement as
// ApplicationCatalog::launchService() and DesktopActions, then reads the
// child's environment. It does not need a compositor or a real GPU: the
// topology and the launch plan are synthetic and deterministic.

#include "config/applicationconfig.h"
#include "platform/gpuseselection.h"

#include <KIO/ApplicationLauncherJob>
#include <KJob>
#include <KLocalizedString>
#include <KService>

#include <catch2/catch_message.hpp>
#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>

#include <cstdio>

namespace
{
constexpr int kLaunchTimeoutMs = 10000;

kdockw::GraphicsTopology syntheticHybridTopology()
{
    kdockw::GraphicsDevice integrated;
    integrated.cardName = QStringLiteral("card1");
    integrated.renderNode = QStringLiteral("/dev/dri/renderD128");
    integrated.pciAddress = QStringLiteral("0000:00:02.0");
    integrated.driver = QStringLiteral("i915");
    integrated.vendorId = 0x8086;
    integrated.deviceId = 0x46a6;
    integrated.vendorName = QStringLiteral("Intel Corporation");
    integrated.deviceName = QStringLiteral("Alder Lake-P GT2 [Iris Xe Graphics]");
    integrated.bootVga = true;
    integrated.enabled = true;
    integrated.connectedOutput = true;
    integrated.integrated = true;

    kdockw::GraphicsDevice discrete;
    discrete.cardName = QStringLiteral("card2");
    discrete.renderNode = QStringLiteral("/dev/dri/renderD129");
    discrete.pciAddress = QStringLiteral("0000:01:00.0");
    discrete.driver = QStringLiteral("nvidia");
    discrete.vendorId = 0x10de;
    discrete.deviceId = 0x28e0;
    discrete.vendorName = QStringLiteral("NVIDIA Corporation");
    discrete.deviceName = QStringLiteral("AD107M [GeForce RTX 4050 Max-Q / Mobile]");
    discrete.enabled = true;
    discrete.integrated = false;

    kdockw::GraphicsTopology topology;
    topology.devices = {integrated, discrete};
    topology.reliable = true;
    return topology;
}

void setSessionGpuEnvironment()
{
    // A typical hybrid-session environment where the login session renders
    // through the NVIDIA offload path.
    qputenv("DRI_PRIME", "1");
    qputenv("__NV_PRIME_RENDER_OFFLOAD", "1");
    qputenv("__GLX_VENDOR_LIBRARY_NAME", "nvidia");
    qputenv("__VK_LAYER_NV_optimus", "NVIDIA_only");
}

bool writeDesktopFixture(const QString &directory, const QString &scriptPath,
                         QString *desktopPath)
{
    const QString path = directory + QStringLiteral("/org.kdockw.GpuLaunchFixture.desktop");
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }
    const QString content = QStringLiteral(
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=KDockW GPU launch fixture\n"
        "Exec=/bin/sh \"%1\"\n"
        "Icon=system-run\n"
        "Categories=Utility;\n")
                                .arg(scriptPath);
    const QByteArray bytes = content.toUtf8();
    if (file.write(bytes) != bytes.size()) {
        return false;
    }
    file.close();
    // KService only trusts an owner-writable desktop file that is also
    // executable by its owner.
    if (!QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                     | QFileDevice::ExeOwner)) {
        return false;
    }
    *desktopPath = path;
    return true;
}

bool writeDumpScript(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }
    const QByteArray script =
        "#!/bin/sh\n"
        "if [ -z \"$KDOCKW_GPU_LAUNCH_DUMP\" ]; then\n"
        "  echo 'KDOCKW_GPU_LAUNCH_DUMP is not set' >&2\n"
        "  exit 3\n"
        "fi\n"
        "/usr/bin/env > \"$KDOCKW_GPU_LAUNCH_DUMP\"\n"
        "exit 0\n";
    if (file.write(script) != script.size()) {
        return false;
    }
    file.close();
    return QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                        | QFileDevice::ExeOwner);
}

bool waitForDump(const QString &path, int timeoutMs = 5000)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (QFileInfo::exists(path) && QFileInfo(path).size() > 0) {
            return true;
        }
        QThread::msleep(20);
    }
    return QFileInfo::exists(path) && QFileInfo(path).size() > 0;
}

QMap<QString, QString> readEnvironmentDump(const QString &path)
{
    QMap<QString, QString> values;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return values;
    }
    const QStringList lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const qsizetype separator = line.indexOf(QLatin1Char('='));
        if (separator <= 0) {
            continue;
        }
        values.insert(line.left(separator), line.mid(separator + 1));
    }
    return values;
}

/// Runs one real child launch with the production guard placement. The guard
/// covers only job->start(), exactly like ApplicationCatalog and
/// DesktopActions; the result is awaited after the guard is gone.
bool launchFixture(const KService::Ptr &service, QString *error)
{
    KIO::ApplicationLauncherJob job(service);
    QEventLoop loop;
    bool finished = false;
    QObject::connect(&job, &KJob::result, &loop, [&](KJob *finishedJob) {
        finished = true;
        if (finishedJob->error()) {
            *error = finishedJob->errorString();
        }
        loop.quit();
    });
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, [&] {
        *error = QStringLiteral("launch timed out");
        loop.quit();
    });
    timeout.start(kLaunchTimeoutMs);

    {
        kdockw::GpuEnvironmentGuard guard;
        job.start();
    }
    loop.exec();
    return finished && error->isEmpty();
}
} // namespace

TEST_CASE("A launched application receives the session GPU environment, not the dock override",
          "[gpu][application-launcher][integration]")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    const QString scriptPath = directory.filePath(QStringLiteral("dump-environment.sh"));
    REQUIRE(writeDumpScript(scriptPath));
    QString desktopPath;
    REQUIRE(writeDesktopFixture(directory.path(), scriptPath, &desktopPath));
    const KService::Ptr service(new KService(desktopPath));
    REQUIRE(service->isValid());

    const QString dumpPath = directory.filePath(QStringLiteral("child-environment.txt"));
    qputenv("KDOCKW_GPU_LAUNCH_DUMP", dumpPath.toLocal8Bit());

    setSessionGpuEnvironment();
    const kdockw::GraphicsTopology topology = syntheticHybridTopology();
    const kdockw::GpuLaunchPlan plan =
        kdockw::planGpuSelection(kdockw::GpuPreference::Integrated, topology);
    REQUIRE(plan.changesEnvironment());
    REQUIRE(plan.setVariables.size() == 1);
    CHECK(plan.setVariables.first().first == QStringLiteral("DRI_PRIME"));
    CHECK(plan.setVariables.first().second == QByteArray("pci-0000_00_02_0"));
    CHECK(plan.unsetVariables.contains(QStringLiteral("__NV_PRIME_RENDER_OFFLOAD")));
    CHECK(plan.unsetVariables.contains(QStringLiteral("__GLX_VENDOR_LIBRARY_NAME")));
    CHECK(plan.unsetVariables.contains(QStringLiteral("__VK_LAYER_NV_optimus")));

    kdockw::applyStartupGpuSelection(plan, topology);
    CHECK(qgetenv("DRI_PRIME") == QByteArray("pci-0000_00_02_0"));
    CHECK(!qEnvironmentVariableIsSet("__NV_PRIME_RENDER_OFFLOAD"));

    QString error;
    const bool launched = launchFixture(service, &error);
    CAPTURE(error);
    REQUIRE(launched);
    REQUIRE(waitForDump(dumpPath));
    const QMap<QString, QString> child = readEnvironmentDump(dumpPath);

    // The child must see the session values, even though the dock process had
    // already replaced them before the launch.
    CHECK(child.value(QStringLiteral("DRI_PRIME")) == QStringLiteral("1"));
    CHECK(child.value(QStringLiteral("__NV_PRIME_RENDER_OFFLOAD")) == QStringLiteral("1"));
    CHECK(child.value(QStringLiteral("__GLX_VENDOR_LIBRARY_NAME")) == QStringLiteral("nvidia"));
    CHECK(child.value(QStringLiteral("__VK_LAYER_NV_optimus")) == QStringLiteral("NVIDIA_only"));
    CHECK(child.value(QStringLiteral("DRI_PRIME")) != QStringLiteral("pci-0000_00_02_0"));

    // The guard must re-apply the dock's own choice after the launch so the
    // dock keeps rendering on the selected device.
    CHECK(qgetenv("DRI_PRIME") == QByteArray("pci-0000_00_02_0"));
    CHECK(!qEnvironmentVariableIsSet("__NV_PRIME_RENDER_OFFLOAD"));

    // The QProcess-based paths (media backends) use the same sanitized view.
    const QProcessEnvironment launchEnvironment = kdockw::applicationLaunchEnvironment();
    CHECK(launchEnvironment.value(QStringLiteral("DRI_PRIME")) == QStringLiteral("1"));
    CHECK(launchEnvironment.contains(QStringLiteral("__NV_PRIME_RENDER_OFFLOAD")));
    CHECK(launchEnvironment.value(QStringLiteral("__GLX_VENDOR_LIBRARY_NAME"))
          == QStringLiteral("nvidia"));

    kdockw::resetGpuSelectionForTesting();
}

TEST_CASE("System Default keeps the session GPU environment and changes nothing",
          "[gpu][application-launcher][integration]")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const QString scriptPath = directory.filePath(QStringLiteral("dump-environment.sh"));
    REQUIRE(writeDumpScript(scriptPath));
    QString desktopPath;
    REQUIRE(writeDesktopFixture(directory.path(), scriptPath, &desktopPath));
    const KService::Ptr service(new KService(desktopPath));
    REQUIRE(service->isValid());

    const QString dumpPath = directory.filePath(QStringLiteral("child-environment.txt"));
    qputenv("KDOCKW_GPU_LAUNCH_DUMP", dumpPath.toLocal8Bit());

    setSessionGpuEnvironment();
    const kdockw::GraphicsTopology topology = syntheticHybridTopology();
    const kdockw::GpuLaunchPlan plan =
        kdockw::planGpuSelection(kdockw::GpuPreference::SystemDefault, topology);
    REQUIRE_FALSE(plan.changesEnvironment());
    kdockw::applyStartupGpuSelection(plan, topology);

    QString error;
    const bool launched = launchFixture(service, &error);
    CAPTURE(error);
    REQUIRE(launched);
    REQUIRE(waitForDump(dumpPath));
    const QMap<QString, QString> child = readEnvironmentDump(dumpPath);

    CHECK(child.value(QStringLiteral("DRI_PRIME")) == QStringLiteral("1"));
    CHECK(child.value(QStringLiteral("__NV_PRIME_RENDER_OFFLOAD")) == QStringLiteral("1"));
    CHECK(child.value(QStringLiteral("__GLX_VENDOR_LIBRARY_NAME")) == QStringLiteral("nvidia"));
    CHECK(child.value(QStringLiteral("__VK_LAYER_NV_optimus")) == QStringLiteral("NVIDIA_only"));

    CHECK(qgetenv("DRI_PRIME") == QByteArray("1"));
    CHECK(qgetenv("__GLX_VENDOR_LIBRARY_NAME") == QByteArray("nvidia"));

    kdockw::resetGpuSelectionForTesting();
}

TEST_CASE("A missing selected GPU falls back to the session environment without failing the launch",
          "[gpu][application-launcher][integration]")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const QString scriptPath = directory.filePath(QStringLiteral("dump-environment.sh"));
    REQUIRE(writeDumpScript(scriptPath));
    QString desktopPath;
    REQUIRE(writeDesktopFixture(directory.path(), scriptPath, &desktopPath));
    const KService::Ptr service(new KService(desktopPath));
    REQUIRE(service->isValid());

    const QString dumpPath = directory.filePath(QStringLiteral("child-environment.txt"));
    qputenv("KDOCKW_GPU_LAUNCH_DUMP", dumpPath.toLocal8Bit());

    setSessionGpuEnvironment();
    kdockw::GraphicsTopology topology = syntheticHybridTopology();
    // Only integrated graphics exist: an explicit Discrete request cannot be
    // fulfilled and must keep the session choice instead of inventing one.
    topology.devices.removeLast();
    const kdockw::GpuLaunchPlan plan =
        kdockw::planGpuSelection(kdockw::GpuPreference::Discrete, topology);
    CHECK(plan.effective == kdockw::GpuPreference::SystemDefault);
    REQUIRE_FALSE(plan.changesEnvironment());
    kdockw::applyStartupGpuSelection(plan, topology);

    // The dock still starts and can launch applications.
    QString error;
    const bool launched = launchFixture(service, &error);
    CAPTURE(error);
    REQUIRE(launched);
    REQUIRE(waitForDump(dumpPath));
    const QMap<QString, QString> child = readEnvironmentDump(dumpPath);

    CHECK(child.value(QStringLiteral("DRI_PRIME")) == QStringLiteral("1"));
    CHECK(child.value(QStringLiteral("__NV_PRIME_RENDER_OFFLOAD")) == QStringLiteral("1"));
    CHECK(qgetenv("DRI_PRIME") == QByteArray("1"));

    kdockw::resetGpuSelectionForTesting();
}

TEST_CASE("Real topology and launch plan are reported for this machine",
          "[gpu][application-launcher][integration]")
{
    const kdockw::GraphicsTopology topology = kdockw::detectGraphicsTopology();
    const kdockw::GpuLaunchPlan plan =
        kdockw::planGpuSelection(kdockw::GpuPreference::Automatic, topology);
    std::fprintf(stderr,
                 "[gpu-integration] reliable=%d devices=%lld requested=%s effective=%s device=%s reason=%s\n",
                 topology.reliable ? 1 : 0,
                 static_cast<long long>(topology.devices.size()),
                 qPrintable(kdockw::gpuPreferenceKey(plan.requested)),
                 qPrintable(kdockw::gpuPreferenceKey(plan.effective)),
                 qPrintable(plan.deviceCardName + QLatin1Char(' ') + plan.deviceName),
                 qPrintable(plan.reason));
    CHECK(topology.reliable);
}

int main(int argc, char *argv[])
{
    QCoreApplication application(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("kdockw"));
    KLocalizedString::setApplicationDomain(QByteArrayLiteral("kdockw"));
    return Catch::Session().run(argc, argv);
}
