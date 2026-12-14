// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

// GPU preference planning is pure and fixture-driven: these tests cover
// hybrid and single-GPU topologies without touching real DRM devices.
#include "config/applicationconfig.h"
#include "kdockw.h"
#include "platform/gpuseselection.h"

#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QTemporaryDir>

namespace
{

struct FakeGpu {
    QString pciAddress;
    int vendorId = 0;
    int deviceId = 0;
    QString driver;
    bool bootVga = false;
    bool connected = false;
    bool enabled = true;
    bool renderNode = true;
};

void writeTextFile(const QString &path, const QByteArray &content)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(content);
}

QString buildSysfs(const QString &root, const QList<FakeGpu> &gpus)
{
    const QString drmRoot = root + QStringLiteral("/class/drm");
    QDir().mkpath(drmRoot);
    int renderIndex = 128;
    for (int index = 0; index < gpus.size(); ++index) {
        const FakeGpu &gpu = gpus.at(index);
        const QString cardName = QStringLiteral("card%1").arg(index);
        const QString deviceRoot = root + QStringLiteral("/pci/") + gpu.pciAddress;
        const QString driverRoot = root + QStringLiteral("/drivers/") + gpu.driver;
        QDir().mkpath(deviceRoot);
        QDir().mkpath(driverRoot);
        writeTextFile(deviceRoot + QStringLiteral("/vendor"),
                      QByteArrayLiteral("0x") + QByteArray::number(gpu.vendorId, 16));
        writeTextFile(deviceRoot + QStringLiteral("/device"),
                      QByteArrayLiteral("0x") + QByteArray::number(gpu.deviceId, 16));
        writeTextFile(deviceRoot + QStringLiteral("/boot_vga"), gpu.bootVga ? "1" : "0");
        writeTextFile(deviceRoot + QStringLiteral("/enable"), gpu.enabled ? "1" : "0");
        if (!QFileInfo::exists(deviceRoot + QStringLiteral("/driver"))) {
            REQUIRE(QFile::link(driverRoot, deviceRoot + QStringLiteral("/driver")));
        }

        const QString cardRoot = drmRoot + QLatin1Char('/') + cardName;
        QDir().mkpath(cardRoot);
        REQUIRE(QFile::link(deviceRoot, cardRoot + QStringLiteral("/device")));

        if (gpu.renderNode) {
            const QString renderName = QStringLiteral("renderD%1").arg(renderIndex++);
            const QString renderRoot = drmRoot + QLatin1Char('/') + renderName;
            QDir().mkpath(renderRoot);
            REQUIRE(QFile::link(deviceRoot, renderRoot + QStringLiteral("/device")));
        }
        if (gpu.connected) {
            const QString connectorRoot = drmRoot + QLatin1Char('/') + cardName + QStringLiteral("-eDP-1");
            QDir().mkpath(connectorRoot);
            writeTextFile(connectorRoot + QStringLiteral("/status"), "connected");
        }
    }
    return drmRoot;
}

QString writePciIds(const QString &root)
{
    const QString path = root + QStringLiteral("/pci.ids");
    writeTextFile(path, QByteArrayLiteral(
                             "8086  Intel Corporation\n"
                             "\t46a6  Alder Lake-P GT2 [Iris Xe Graphics]\n"
                             "10de  NVIDIA Corporation\n"
                             "\t28a1  AD107M [GeForce RTX 4050 Max-Q / Mobile]\n"
                             "1002  Advanced Micro Devices, Inc. [AMD/ATI]\n"
                             "\t1638  Radeon 780M Graphics\n"));
    return path;
}

bool planSets(const kdockw::GpuLaunchPlan &plan, const QString &key, const QByteArray &value)
{
    for (const auto &variable : plan.setVariables) {
        if (variable.first == key) {
            return variable.second == value;
        }
    }
    return false;
}

bool planUnsets(const kdockw::GpuLaunchPlan &plan, const QString &key)
{
    for (const auto &variable : plan.setVariables) {
        if (variable.first == key) {
            return false;
        }
    }
    return plan.unsetVariables.contains(key);
}

class ScopedConfigHome
{
public:
    ScopedConfigHome()
        : m_previous(qgetenv("XDG_CONFIG_HOME"))
        , m_hadPrevious(qEnvironmentVariableIsSet("XDG_CONFIG_HOME"))
    {
        qputenv("XDG_CONFIG_HOME", m_dir.path().toLocal8Bit());
    }
    ~ScopedConfigHome()
    {
        if (m_hadPrevious) {
            qputenv("XDG_CONFIG_HOME", m_previous);
        } else {
            qunsetenv("XDG_CONFIG_HOME");
        }
    }
    ScopedConfigHome(const ScopedConfigHome &) = delete;
    ScopedConfigHome &operator=(const ScopedConfigHome &) = delete;

    QString kdockwrcPath() const
    {
        return QDir(m_dir.path()).filePath(QStringLiteral("kdockwrc"));
    }

private:
    QTemporaryDir m_dir;
    QByteArray m_previous;
    bool m_hadPrevious;
};

class ScopedGpuEnvironment
{
public:
    ScopedGpuEnvironment()
    {
        for (const QString &key : kPrimeKeys) {
            const QByteArray name = key.toUtf8();
            m_present.insert(key, qEnvironmentVariableIsSet(name.constData()));
            m_values.insert(key, qgetenv(name.constData()));
        }
        kdockw::resetGpuSelectionForTesting();
    }
    ~ScopedGpuEnvironment()
    {
        for (const QString &key : kPrimeKeys) {
            const QByteArray name = key.toUtf8();
            if (m_present.value(key)) {
                qputenv(name.constData(), m_values.value(key));
            } else {
                qunsetenv(name.constData());
            }
        }
        kdockw::resetGpuSelectionForTesting();
    }
    ScopedGpuEnvironment(const ScopedGpuEnvironment &) = delete;
    ScopedGpuEnvironment &operator=(const ScopedGpuEnvironment &) = delete;

    static const QStringList kPrimeKeys;

private:
    QHash<QString, bool> m_present;
    QHash<QString, QByteArray> m_values;
};

const QStringList ScopedGpuEnvironment::kPrimeKeys = {
    QStringLiteral("DRI_PRIME"),
    QStringLiteral("__NV_PRIME_RENDER_OFFLOAD"),
    QStringLiteral("__GLX_VENDOR_LIBRARY_NAME"),
    QStringLiteral("__VK_LAYER_NV_optimus"),
};

} // namespace

TEST_CASE("GPU preference keys are stable and invalid values fall back", "[gpu]")
{
    using kdockw::GpuPreference;
    CHECK(kdockw::gpuPreferenceKey(GpuPreference::Automatic) == QStringLiteral("automatic"));
    CHECK(kdockw::gpuPreferenceKey(GpuPreference::Integrated) == QStringLiteral("integrated"));
    CHECK(kdockw::gpuPreferenceKey(GpuPreference::Discrete) == QStringLiteral("discrete"));
    CHECK(kdockw::gpuPreferenceKey(GpuPreference::SystemDefault) == QStringLiteral("system"));

    CHECK(kdockw::gpuPreferenceFromKey(QStringLiteral(" AUTO ")) == GpuPreference::Automatic);
    CHECK(kdockw::gpuPreferenceFromKey(QStringLiteral("integrated")) == GpuPreference::Integrated);
    CHECK(kdockw::gpuPreferenceFromKey(QStringLiteral("dgpu")) == GpuPreference::Discrete);
    CHECK(kdockw::gpuPreferenceFromKey(QStringLiteral("system")) == GpuPreference::SystemDefault);
    CHECK(!kdockw::gpuPreferenceFromKey(QStringLiteral("nvidia")));

    CHECK(kdockw::gpuPreferenceFromInt(0) == GpuPreference::Automatic);
    CHECK(kdockw::gpuPreferenceFromInt(3) == GpuPreference::SystemDefault);
    CHECK(kdockw::gpuPreferenceFromInt(99) == GpuPreference::Automatic);
    CHECK(kdockw::gpuPreferenceFromInt(-1) == GpuPreference::Automatic);
}

TEST_CASE("Automatic prefers the integrated GPU on an Intel+NVIDIA hybrid", "[gpu]")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString pciIds = writePciIds(dir.path());
    buildSysfs(dir.path(),
               {
                   FakeGpu{QStringLiteral("0000:00:02.0"), 0x8086, 0x46a6, QStringLiteral("i915"), true, true, true, true},
                   FakeGpu{QStringLiteral("0000:01:00.0"), 0x10de, 0x28a1, QStringLiteral("nvidia"), false, false, true, true},
               });
    const auto topology = kdockw::detectGraphicsTopology(dir.path(), pciIds);
    REQUIRE(topology.devices.size() == 2);
    REQUIRE(topology.devices.at(0).integrated);
    REQUIRE(!topology.devices.at(1).integrated);
    CHECK(topology.devices.at(0).displayName().contains(QStringLiteral("Iris Xe")));
    CHECK(topology.devices.at(0).pciAddress == QStringLiteral("0000:00:02.0"));
    CHECK(topology.devices.at(1).renderNode == QStringLiteral("/dev/dri/renderD129"));

    const auto plan = kdockw::planGpuSelection(kdockw::GpuPreference::Automatic, topology);
    CHECK(plan.effective == kdockw::GpuPreference::Integrated);
    CHECK(plan.deviceCardName == QStringLiteral("card0"));
    CHECK(planSets(plan, QStringLiteral("DRI_PRIME"), QByteArrayLiteral("pci-0000_00_02_0")));
    CHECK(planUnsets(plan, QStringLiteral("__NV_PRIME_RENDER_OFFLOAD")));
    CHECK(planUnsets(plan, QStringLiteral("__GLX_VENDOR_LIBRARY_NAME")));
    CHECK(planUnsets(plan, QStringLiteral("__VK_LAYER_NV_optimus")));
    CHECK(!planSets(plan, QStringLiteral("__GLX_VENDOR_LIBRARY_NAME"), QByteArrayLiteral("nvidia")));
}

TEST_CASE("Automatic handles an AMD APU with an NVIDIA discrete GPU", "[gpu]")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString pciIds = writePciIds(dir.path());
    buildSysfs(dir.path(),
               {
                   FakeGpu{QStringLiteral("0000:05:00.0"), 0x1002, 0x1638, QStringLiteral("amdgpu"), true, true, true, true},
                   FakeGpu{QStringLiteral("0000:01:00.0"), 0x10de, 0x28a1, QStringLiteral("nvidia"), false, false, true, true},
               });
    const auto topology = kdockw::detectGraphicsTopology(dir.path(), pciIds);
    const auto plan = kdockw::planGpuSelection(kdockw::GpuPreference::Automatic, topology);
    CHECK(plan.effective == kdockw::GpuPreference::Integrated);
    CHECK(plan.deviceCardName == QStringLiteral("card0"));
    CHECK(planSets(plan, QStringLiteral("DRI_PRIME"), QByteArrayLiteral("pci-0000_05_00_0")));
    CHECK(planUnsets(plan, QStringLiteral("__NV_PRIME_RENDER_OFFLOAD")));
}

TEST_CASE("A single NVIDIA GPU falls back to PRIME render offload", "[gpu]")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    buildSysfs(dir.path(),
               {
                   FakeGpu{QStringLiteral("0000:01:00.0"), 0x10de, 0x28a1, QStringLiteral("nvidia"), true, true, true, true},
               });
    const auto topology = kdockw::detectGraphicsTopology(dir.path(), QString());
    REQUIRE(topology.devices.size() == 1);
    CHECK(!topology.devices.first().integrated);
    const auto plan = kdockw::planGpuSelection(kdockw::GpuPreference::Automatic, topology);
    CHECK(plan.deviceCardName == QStringLiteral("card0"));
    CHECK(planSets(plan, QStringLiteral("__NV_PRIME_RENDER_OFFLOAD"), QByteArrayLiteral("1")));
    CHECK(planSets(plan, QStringLiteral("__GLX_VENDOR_LIBRARY_NAME"), QByteArrayLiteral("nvidia")));
    CHECK(planSets(plan, QStringLiteral("__VK_LAYER_NV_optimus"), QByteArrayLiteral("NVIDIA_only")));
    CHECK(planUnsets(plan, QStringLiteral("DRI_PRIME")));
}

TEST_CASE("A disabled integrated GPU makes Automatic choose the discrete GPU", "[gpu]")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    buildSysfs(dir.path(),
               {
                   FakeGpu{QStringLiteral("0000:00:02.0"), 0x8086, 0x46a6, QStringLiteral("i915"), true, true, false, false},
                   FakeGpu{QStringLiteral("0000:01:00.0"), 0x10de, 0x28a1, QStringLiteral("nvidia"), false, false, true, true},
               });
    const auto topology = kdockw::detectGraphicsTopology(dir.path(), QString());
    const auto plan = kdockw::planGpuSelection(kdockw::GpuPreference::Automatic, topology);
    CHECK(plan.effective == kdockw::GpuPreference::Discrete);
    CHECK(plan.deviceCardName == QStringLiteral("card1"));
    CHECK(planSets(plan, QStringLiteral("__NV_PRIME_RENDER_OFFLOAD"), QByteArrayLiteral("1")));
}

TEST_CASE("Missing or ambiguous topologies keep the system GPU selection", "[gpu]")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    QDir().mkpath(dir.path() + QStringLiteral("/class/drm"));
    const auto empty = kdockw::detectGraphicsTopology(dir.path(), QString());
    CHECK(!empty.reliable);
    const auto emptyPlan = kdockw::planGpuSelection(kdockw::GpuPreference::Automatic, empty);
    CHECK(!emptyPlan.changesEnvironment());
    CHECK(emptyPlan.effective == kdockw::GpuPreference::SystemDefault);
    CHECK(emptyPlan.reason.contains(QStringLiteral("no reliable GPU topology")));

    const QString ambiguousRoot = dir.path() + QStringLiteral("/ambiguous");
    buildSysfs(ambiguousRoot,
               {
                   FakeGpu{QStringLiteral("0000:00:02.0"), 0x8086, 0x46a6, QStringLiteral("i915"), false, true, true, true},
                   FakeGpu{QStringLiteral("0000:00:03.0"), 0x1002, 0x1638, QStringLiteral("amdgpu"), false, true, true, true},
               });
    const auto ambiguous = kdockw::detectGraphicsTopology(ambiguousRoot, QString());
    REQUIRE(ambiguous.devices.size() == 2);
    const auto ambiguousPlan = kdockw::planGpuSelection(kdockw::GpuPreference::Automatic, ambiguous);
    CHECK(!ambiguousPlan.changesEnvironment());
    CHECK(ambiguousPlan.effective == kdockw::GpuPreference::SystemDefault);
}

TEST_CASE("Explicit modes without their GPU and System Default never override", "[gpu]")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    buildSysfs(dir.path(),
               {
                   FakeGpu{QStringLiteral("0000:00:02.0"), 0x8086, 0x46a6, QStringLiteral("i915"), true, true, true, true},
               });
    const auto topology = kdockw::detectGraphicsTopology(dir.path(), QString());

    const auto integrated = kdockw::planGpuSelection(kdockw::GpuPreference::Integrated, topology);
    CHECK(integrated.deviceCardName == QStringLiteral("card0"));
    CHECK(integrated.changesEnvironment());

    const auto discrete = kdockw::planGpuSelection(kdockw::GpuPreference::Discrete, topology);
    CHECK(!discrete.changesEnvironment());
    CHECK(discrete.effective == kdockw::GpuPreference::SystemDefault);
    CHECK(discrete.reason.contains(QStringLiteral("no usable discrete GPU")));

    const auto system = kdockw::planGpuSelection(kdockw::GpuPreference::SystemDefault, topology);
    CHECK(!system.changesEnvironment());
    CHECK(system.effective == kdockw::GpuPreference::SystemDefault);
}

TEST_CASE("GPU overrides never leak into launched applications", "[gpu][child-env]")
{
    ScopedGpuEnvironment environment;
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    buildSysfs(dir.path(),
               {
                   FakeGpu{QStringLiteral("0000:00:02.0"), 0x8086, 0x46a6, QStringLiteral("i915"), true, true, true, true},
                   FakeGpu{QStringLiteral("0000:01:00.0"), 0x10de, 0x28a1, QStringLiteral("nvidia"), false, false, true, true},
               });
    const auto topology = kdockw::detectGraphicsTopology(dir.path(), QString());

    // Session values are the NVIDIA offload switch, as on the TUXEDO host.
    qputenv("DRI_PRIME", QByteArrayLiteral("1"));
    qputenv("__NV_PRIME_RENDER_OFFLOAD", QByteArrayLiteral("1"));
    qputenv("__GLX_VENDOR_LIBRARY_NAME", QByteArrayLiteral("nvidia"));
    qputenv("__VK_LAYER_NV_optimus", QByteArrayLiteral("NVIDIA_only"));

    const auto plan = kdockw::planGpuSelection(kdockw::GpuPreference::Automatic, topology);
    kdockw::applyStartupGpuSelection(plan, topology);
    CHECK(qgetenv("DRI_PRIME") == QByteArrayLiteral("pci-0000_00_02_0"));
    CHECK(!qEnvironmentVariableIsSet("__NV_PRIME_RENDER_OFFLOAD"));

    QProcessEnvironment child = kdockw::gpuSanitizedEnvironment(QProcessEnvironment::systemEnvironment());
    CHECK(child.value(QStringLiteral("DRI_PRIME")) == QStringLiteral("1"));
    CHECK(child.value(QStringLiteral("__NV_PRIME_RENDER_OFFLOAD")) == QStringLiteral("1"));
    CHECK(child.value(QStringLiteral("__GLX_VENDOR_LIBRARY_NAME")) == QStringLiteral("nvidia"));
    CHECK(child.value(QStringLiteral("__VK_LAYER_NV_optimus")) == QStringLiteral("NVIDIA_only"));

    QProcessEnvironment launchEnvironment = kdockw::applicationLaunchEnvironment();
    CHECK(launchEnvironment.value(QStringLiteral("DRI_PRIME")) == QStringLiteral("1"));
    CHECK(launchEnvironment.value(QStringLiteral("__NV_PRIME_RENDER_OFFLOAD")) == QStringLiteral("1"));

    // Variables that were absent before KDockW selected a GPU disappear again.
    qunsetenv("DRI_PRIME");
    qunsetenv("__NV_PRIME_RENDER_OFFLOAD");
    qunsetenv("__GLX_VENDOR_LIBRARY_NAME");
    qunsetenv("__VK_LAYER_NV_optimus");
    kdockw::resetGpuSelectionForTesting();
    kdockw::applyStartupGpuSelection(plan, topology);
    QProcessEnvironment absent = kdockw::gpuSanitizedEnvironment(QProcessEnvironment::systemEnvironment());
    CHECK(!absent.contains(QStringLiteral("DRI_PRIME")));
    CHECK(!absent.contains(QStringLiteral("__NV_PRIME_RENDER_OFFLOAD")));
    CHECK(!absent.contains(QStringLiteral("__GLX_VENDOR_LIBRARY_NAME")));
    CHECK(!absent.contains(QStringLiteral("__VK_LAYER_NV_optimus")));
}

TEST_CASE("The launcher guard restores the session GPU while it spawns", "[gpu][child-env]")
{
    ScopedGpuEnvironment environment;
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    buildSysfs(dir.path(),
               {
                   FakeGpu{QStringLiteral("0000:00:02.0"), 0x8086, 0x46a6, QStringLiteral("i915"), true, true, true, true},
               });
    const auto topology = kdockw::detectGraphicsTopology(dir.path(), QString());
    qputenv("DRI_PRIME", QByteArrayLiteral("1"));
    // The session value of the NVIDIA offload variables is whatever the test
    // environment exports; CI runs without them, the owner's session exports
    // them. Compare against the captured state instead of assuming one.
    const bool sessionNvOffloadSet = qEnvironmentVariableIsSet("__NV_PRIME_RENDER_OFFLOAD");
    const QByteArray sessionNvOffload = qgetenv("__NV_PRIME_RENDER_OFFLOAD");
    const bool sessionGlxVendorSet = qEnvironmentVariableIsSet("__GLX_VENDOR_LIBRARY_NAME");
    const QByteArray sessionGlxVendor = qgetenv("__GLX_VENDOR_LIBRARY_NAME");
    const auto plan = kdockw::planGpuSelection(kdockw::GpuPreference::Automatic, topology);
    kdockw::applyStartupGpuSelection(plan, topology);
    CHECK(qgetenv("DRI_PRIME") == QByteArrayLiteral("pci-0000_00_02_0"));

    {
        kdockw::GpuEnvironmentGuard guard;
        CHECK(qgetenv("DRI_PRIME") == QByteArrayLiteral("1"));
        CHECK(qEnvironmentVariableIsSet("__NV_PRIME_RENDER_OFFLOAD") == sessionNvOffloadSet);
        CHECK(qgetenv("__NV_PRIME_RENDER_OFFLOAD") == sessionNvOffload);
        CHECK(qEnvironmentVariableIsSet("__GLX_VENDOR_LIBRARY_NAME") == sessionGlxVendorSet);
        CHECK(qgetenv("__GLX_VENDOR_LIBRARY_NAME") == sessionGlxVendor);
    }
    CHECK(qgetenv("DRI_PRIME") == QByteArrayLiteral("pci-0000_00_02_0"));
}

TEST_CASE("The GPU preference persists and defaults to Automatic for existing configs", "[settings][gpu]")
{
    const ScopedConfigHome home;
    {
        QFile file(home.kdockwrcPath());
        REQUIRE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write("[General]\nIconSize=56\nPinnedLaunchers=firefox.desktop\n");
    }
    {
        KDockWSettings settings;
        settings.load();
        CHECK(settings.gpuPreference() == 0);
        CHECK(settings.iconSize() == 56);
        settings.setGpuPreference(2);
        settings.save();
    }
    {
        KDockWSettings restarted;
        restarted.load();
        CHECK(restarted.gpuPreference() == 2);
        CHECK(restarted.iconSize() == 56);
        CHECK(restarted.pinnedLaunchers().size() == 1);
    }
}
