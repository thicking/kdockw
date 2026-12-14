// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#include "platform/gpuseselection.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QMetaObject>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTextStream>
#include <QVariantMap>

#include <atomic>
#include <memory>
#include <mutex>
#include <optional>

Q_LOGGING_CATEGORY(lcGpu, "kdockw.gpu")

namespace kdockw
{
namespace
{

const QStringList kPrimeVariables{
    QStringLiteral("DRI_PRIME"),
    QStringLiteral("__NV_PRIME_RENDER_OFFLOAD"),
    QStringLiteral("__GLX_VENDOR_LIBRARY_NAME"),
    QStringLiteral("__VK_LAYER_NV_optimus"),
};

int readSysfsInt(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return -1;
    }
    const QString value = QString::fromLatin1(file.readAll()).trimmed();
    bool ok = false;
    int parsed = 0;
    if (value.startsWith(QLatin1String("0x")) || value.startsWith(QLatin1String("0X"))) {
        parsed = value.mid(2).toInt(&ok, 16);
    } else {
        parsed = value.toInt(&ok, 10);
    }
    return ok ? parsed : -1;
}

QString readSysfsText(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromLatin1(file.readAll()).trimmed();
}

bool isNvidiaDevice(const GraphicsDevice &device)
{
    // The proprietary NVIDIA stack uses PRIME render offload variables, not
    // Mesa's DRI_PRIME. Nouveau is Mesa and must keep the Mesa path.
    return device.driver == QLatin1String("nvidia")
        || (device.vendorId == 0x10de && device.driver != QLatin1String("nouveau"));
}

QString pciPrimeValue(const QString &pciAddress)
{
    QString value = pciAddress;
    value.replace(QLatin1Char(':'), QLatin1Char('_'));
    value.replace(QLatin1Char('.'), QLatin1Char('_'));
    return QStringLiteral("pci-") + value;
}

// pci.ids is a plain database file owned by hwdata; parsing it avoids a
// dependency on lspci and keeps the device labels real.
struct PciDatabase {
    QString path;
    QHash<int, QString> vendors;
    QHash<qint64, QString> devices;
};

PciDatabase loadPciDatabase(const QString &path)
{
    PciDatabase database;
    database.path = path;
    if (path.isEmpty()) {
        return database;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return database;
    }
    QTextStream stream(&file);
    int currentVendor = -1;
    while (!stream.atEnd()) {
        const QString line = stream.readLine();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        if (line.startsWith(QLatin1Char('\t'))) {
            if (line.startsWith(QLatin1String("\t\t"))) {
                continue; // subsystem entry
            }
            if (currentVendor < 0) {
                continue;
            }
            const QString entry = line.mid(1).trimmed();
            const int separator = entry.indexOf(QRegularExpression(QStringLiteral("\\s+")));
            if (separator <= 0) {
                continue;
            }
            bool ok = false;
            const int deviceId = entry.left(separator).toInt(&ok, 16);
            if (!ok) {
                continue;
            }
            database.devices.insert(qint64(currentVendor) * 0x10000 + deviceId, entry.mid(separator).trimmed());
            continue;
        }
        const int separator = line.indexOf(QRegularExpression(QStringLiteral("\\s+")));
        if (separator <= 0) {
            continue;
        }
        bool ok = false;
        const int vendorId = line.left(separator).toInt(&ok, 16);
        if (!ok || line.left(separator).length() != 4) {
            currentVendor = -1;
            continue;
        }
        currentVendor = vendorId;
        database.vendors.insert(vendorId, line.mid(separator).trimmed());
    }
    return database;
}

PciDatabase pciDatabaseFor(const QString &path)
{
    static std::mutex mutex;
    static QHash<QString, PciDatabase> cache;
    if (path.isEmpty()) {
        return {};
    }
    std::lock_guard<std::mutex> lock(mutex);
    const auto it = cache.constFind(path);
    if (it != cache.constEnd()) {
        return it.value();
    }
    PciDatabase database = loadPciDatabase(path);
    cache.insert(path, database);
    return database;
}

QString graphicsApiName(QSGRendererInterface::GraphicsApi api)
{
    switch (api) {
    case QSGRendererInterface::Unknown:
        return QStringLiteral("unknown");
    case QSGRendererInterface::Software:
        return QStringLiteral("software");
    case QSGRendererInterface::OpenGL:
        return QStringLiteral("OpenGL");
    case QSGRendererInterface::OpenVG:
        return QStringLiteral("OpenVG");
    case QSGRendererInterface::Direct3D11:
        return QStringLiteral("Direct3D 11");
    case QSGRendererInterface::Direct3D12:
        return QStringLiteral("Direct3D 12");
    case QSGRendererInterface::Vulkan:
        return QStringLiteral("Vulkan");
    case QSGRendererInterface::Metal:
        return QStringLiteral("Metal");
    case QSGRendererInterface::Null:
        return QStringLiteral("null");
    }
    return QStringLiteral("unknown");
}

struct GpuStartupState {
    GpuLaunchPlan plan;
    GraphicsTopology topology;
    QHash<QString, QByteArray> originalValues;
    QSet<QString> originallySet;
    QSet<QString> modifiedKeys;
    bool applied = false;
};

GpuStartupState &startupState()
{
    static GpuStartupState state;
    return state;
}

void recordOriginalValue(GpuStartupState &state, const QString &key)
{
    if (state.originallySet.contains(key) || state.modifiedKeys.contains(key)) {
        return;
    }
    if (qEnvironmentVariableIsSet(key.toUtf8().constData())) {
        state.originallySet.insert(key);
        state.originalValues.insert(key, qgetenv(key.toUtf8().constData()));
    }
    state.modifiedKeys.insert(key);
}

void restoreOriginalValues()
{
    GpuStartupState &state = startupState();
    for (const QString &key : std::as_const(state.modifiedKeys)) {
        const QByteArray name = key.toUtf8();
        if (state.originallySet.contains(key)) {
            qputenv(name.constData(), state.originalValues.value(key));
        } else {
            qunsetenv(name.constData());
        }
    }
}

void reapplyPlan()
{
    const GpuStartupState &state = startupState();
    if (!state.applied) {
        return;
    }
    for (const auto &variable : state.plan.setVariables) {
        qputenv(variable.first.toUtf8().constData(), variable.second);
    }
    for (const QString &key : state.plan.unsetVariables) {
        qunsetenv(key.toUtf8().constData());
    }
}

const GraphicsDevice *bestIntegratedDevice(const QList<const GraphicsDevice *> &integrated)
{
    if (integrated.isEmpty()) {
        return nullptr;
    }
    for (const GraphicsDevice *device : integrated) {
        if (device->bootVga) {
            return device;
        }
    }
    QList<const GraphicsDevice *> connected;
    for (const GraphicsDevice *device : integrated) {
        if (device->connectedOutput) {
            connected.append(device);
        }
    }
    if (connected.size() == 1) {
        return connected.first();
    }
    if (integrated.size() == 1) {
        return integrated.first();
    }
    // Several equally plausible devices: the compositor's own choice is
    // unknown here, so the system selection is the safe answer.
    return nullptr;
}

const GraphicsDevice *bestDiscreteDevice(const QList<const GraphicsDevice *> &discrete)
{
    if (discrete.size() == 1) {
        return discrete.first();
    }
    return nullptr;
}

GpuLaunchPlan planForDevice(GpuPreference requested, GpuPreference effective, const GraphicsDevice &device, const QString &reason)
{
    GpuLaunchPlan plan;
    plan.requested = requested;
    plan.effective = effective;
    plan.deviceCardName = device.cardName;
    plan.deviceName = device.displayName();
    plan.reason = reason;

    if (isNvidiaDevice(device)) {
        plan.setVariables.append({QStringLiteral("__NV_PRIME_RENDER_OFFLOAD"), QByteArrayLiteral("1")});
        plan.setVariables.append({QStringLiteral("__GLX_VENDOR_LIBRARY_NAME"), QByteArrayLiteral("nvidia")});
        plan.setVariables.append({QStringLiteral("__VK_LAYER_NV_optimus"), QByteArrayLiteral("NVIDIA_only")});
        plan.unsetVariables.append(QStringLiteral("DRI_PRIME"));
    } else {
        // Mesa selects the PCI device directly. Never feed an NVIDIA PCI
        // address to DRI_PRIME: Mesa has no NVIDIA DRI driver and falls back
        // to llvmpipe (verified on the TUXEDO host, 2026-12-14).
        plan.setVariables.append({QStringLiteral("DRI_PRIME"), pciPrimeValue(device.pciAddress).toLatin1()});
        plan.unsetVariables.append(QStringLiteral("__NV_PRIME_RENDER_OFFLOAD"));
        plan.unsetVariables.append(QStringLiteral("__GLX_VENDOR_LIBRARY_NAME"));
        plan.unsetVariables.append(QStringLiteral("__VK_LAYER_NV_optimus"));
    }
    return plan;
}

GpuLaunchPlan noOverridePlan(GpuPreference requested, GpuPreference effective, const QString &reason)
{
    GpuLaunchPlan plan;
    plan.requested = requested;
    plan.effective = effective;
    plan.reason = reason;
    return plan;
}

} // namespace

QString gpuPreferenceKey(GpuPreference preference)
{
    switch (preference) {
    case GpuPreference::Automatic:
        return QStringLiteral("automatic");
    case GpuPreference::Integrated:
        return QStringLiteral("integrated");
    case GpuPreference::Discrete:
        return QStringLiteral("discrete");
    case GpuPreference::SystemDefault:
        return QStringLiteral("system");
    }
    return QStringLiteral("automatic");
}

std::optional<GpuPreference> gpuPreferenceFromKey(const QString &key)
{
    const QString normalized = key.trimmed().toLower();
    if (normalized == QLatin1String("automatic") || normalized == QLatin1String("auto")
        || normalized == QLatin1String("0")) {
        return GpuPreference::Automatic;
    }
    if (normalized == QLatin1String("integrated") || normalized == QLatin1String("igpu")
        || normalized == QLatin1String("1")) {
        return GpuPreference::Integrated;
    }
    if (normalized == QLatin1String("discrete") || normalized == QLatin1String("dgpu")
        || normalized == QLatin1String("2")) {
        return GpuPreference::Discrete;
    }
    if (normalized == QLatin1String("system") || normalized == QLatin1String("system-default")
        || normalized == QLatin1String("3")) {
        return GpuPreference::SystemDefault;
    }
    return std::nullopt;
}

GpuPreference gpuPreferenceFromInt(int value)
{
    switch (value) {
    case 0:
        return GpuPreference::Automatic;
    case 1:
        return GpuPreference::Integrated;
    case 2:
        return GpuPreference::Discrete;
    case 3:
        return GpuPreference::SystemDefault;
    default:
        return GpuPreference::Automatic;
    }
}

QString GraphicsDevice::displayName() const
{
    const QString vendor = vendorName.trimmed();
    const QString model = deviceName.trimmed();
    if (vendor.isEmpty()) {
        return model.isEmpty() ? cardName : model;
    }
    if (model.isEmpty()) {
        return vendor;
    }
    return vendor + QLatin1Char(' ') + model;
}

QVariantList GraphicsTopology::toVariantList() const
{
    QVariantList list;
    list.reserve(devices.size());
    for (const GraphicsDevice &device : devices) {
        QVariantMap map;
        map.insert(QStringLiteral("name"), device.cardName);
        map.insert(QStringLiteral("displayName"), device.displayName());
        map.insert(QStringLiteral("driver"), device.driver);
        map.insert(QStringLiteral("pciAddress"), device.pciAddress);
        map.insert(QStringLiteral("renderNode"), device.renderNode);
        map.insert(QStringLiteral("integrated"), device.integrated);
        map.insert(QStringLiteral("connectedOutput"), device.connectedOutput);
        map.insert(QStringLiteral("bootVga"), device.bootVga);
        map.insert(QStringLiteral("enabled"), device.enabled);
        list.append(map);
    }
    return list;
}

QString defaultPciIdsPath()
{
    static const QStringList candidates{
        QStringLiteral("/usr/share/hwdata/pci.ids"),
        QStringLiteral("/usr/share/misc/pci.ids"),
        QStringLiteral("/usr/share/pci.ids"),
    };
    for (const QString &candidate : candidates) {
        if (QFileInfo::exists(candidate)) {
            return candidate;
        }
    }
    return {};
}

GraphicsTopology detectGraphicsTopology(const QString &sysfsRoot, const QString &pciIdsPath)
{
    GraphicsTopology topology;
    QDir drmDir(sysfsRoot + QStringLiteral("/class/drm"));
    topology.reliable = drmDir.exists();
    if (!topology.reliable) {
        return topology;
    }

    const QStringList renderEntries = drmDir.entryList({QStringLiteral("renderD*")}, QDir::Dirs | QDir::NoDotAndDotDot);
    const QStringList allEntries = drmDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    const PciDatabase pciDatabase = pciDatabaseFor(pciIdsPath);
    const QRegularExpression cardPattern(QStringLiteral("^card\\d+$"));

    for (const QString &entry : allEntries) {
        if (!cardPattern.match(entry).hasMatch()) {
            continue;
        }
        const QString cardDir = drmDir.filePath(entry);
        const QString devicePath = QFileInfo(cardDir + QStringLiteral("/device")).canonicalFilePath();
        if (devicePath.isEmpty()) {
            continue;
        }

        GraphicsDevice device;
        device.cardName = entry;
        device.pciAddress = QFileInfo(devicePath).fileName();
        device.driver = QFileInfo(devicePath + QStringLiteral("/driver")).canonicalFilePath();
        if (!device.driver.isEmpty()) {
            device.driver = QFileInfo(device.driver).fileName();
        }
        device.vendorId = readSysfsInt(devicePath + QStringLiteral("/vendor"));
        device.deviceId = readSysfsInt(devicePath + QStringLiteral("/device"));
        device.bootVga = readSysfsInt(devicePath + QStringLiteral("/boot_vga")) == 1;
        const int enableState = readSysfsInt(devicePath + QStringLiteral("/enable"));
        device.enabled = enableState != 0;

        for (const QString &renderEntry : renderEntries) {
            const QString renderDevice = QFileInfo(drmDir.filePath(renderEntry) + QStringLiteral("/device")).canonicalFilePath();
            if (renderDevice == devicePath) {
                device.renderNode = QStringLiteral("/dev/dri/") + renderEntry;
                break;
            }
        }
        // A card without a render node is not usable for Qt rendering.
        if (device.renderNode.isEmpty()) {
            device.enabled = false;
        }

        for (const QString &connectorEntry : allEntries) {
            if (!connectorEntry.startsWith(entry + QLatin1Char('-'))) {
                continue;
            }
            if (readSysfsText(drmDir.filePath(connectorEntry) + QStringLiteral("/status")) == QLatin1String("connected")) {
                device.connectedOutput = true;
                break;
            }
        }

        device.vendorName = pciDatabase.vendors.value(device.vendorId);
        device.deviceName = pciDatabase.devices.value(qint64(device.vendorId) * 0x10000 + device.deviceId);
        if (device.vendorName.isEmpty() && device.deviceName.isEmpty()) {
            device.vendorName = QStringLiteral("0x%1").arg(device.vendorId, 4, 16, QLatin1Char('0'));
            device.deviceName = QStringLiteral("0x%1").arg(device.deviceId, 4, 16, QLatin1Char('0'));
        }
        topology.devices.append(device);
    }

    // Classification: a display-driving Mesa device is integrated; NVIDIA
    // devices and remaining Mesa devices are discrete. A single GPU is
    // classified by what it is rather than by a topology assumption.
    const int count = topology.devices.size();
    for (GraphicsDevice &device : topology.devices) {
        if (count == 1) {
            device.integrated = !isNvidiaDevice(device);
        } else {
            device.integrated = !isNvidiaDevice(device) && (device.bootVga || device.connectedOutput);
        }
    }
    topology.reliable = topology.reliable && count > 0;
    return topology;
}

bool GpuLaunchPlan::changesEnvironment() const
{
    return !setVariables.isEmpty() || !unsetVariables.isEmpty();
}

GpuLaunchPlan planGpuSelection(GpuPreference preference, const GraphicsTopology &topology)
{
    QList<const GraphicsDevice *> usable;
    for (const GraphicsDevice &device : topology.devices) {
        if (device.enabled && !device.renderNode.isEmpty()) {
            usable.append(&device);
        }
    }

    QList<const GraphicsDevice *> integrated;
    QList<const GraphicsDevice *> discrete;
    for (const GraphicsDevice *device : std::as_const(usable)) {
        if (device->integrated) {
            integrated.append(device);
        } else {
            discrete.append(device);
        }
    }

    switch (preference) {
    case GpuPreference::SystemDefault:
        return noOverridePlan(preference, GpuPreference::SystemDefault, QStringLiteral("system selection requested"));
    case GpuPreference::Integrated: {
        const GraphicsDevice *device = bestIntegratedDevice(integrated);
        if (device) {
            return planForDevice(preference, GpuPreference::Integrated, *device, QStringLiteral("integrated GPU selected"));
        }
        return noOverridePlan(preference, GpuPreference::SystemDefault,
                              QStringLiteral("no usable integrated GPU; keeping the system selection"));
    }
    case GpuPreference::Discrete: {
        const GraphicsDevice *device = bestDiscreteDevice(discrete);
        if (device) {
            return planForDevice(preference, GpuPreference::Discrete, *device, QStringLiteral("discrete GPU selected"));
        }
        return noOverridePlan(preference, GpuPreference::SystemDefault,
                              QStringLiteral("no usable discrete GPU; keeping the system selection"));
    }
    case GpuPreference::Automatic:
        break;
    }

    if (!topology.reliable || usable.isEmpty()) {
        return noOverridePlan(preference, GpuPreference::SystemDefault,
                              QStringLiteral("no reliable GPU topology; keeping the system selection"));
    }
    if (!integrated.isEmpty()) {
        const GraphicsDevice *device = bestIntegratedDevice(integrated);
        if (device) {
            return planForDevice(preference, GpuPreference::Integrated, *device,
                                 QStringLiteral("automatic: integrated GPU preferred"));
        }
        return noOverridePlan(preference, GpuPreference::SystemDefault,
                              QStringLiteral("automatic: several integrated GPUs, compositor device unknown; keeping the system selection"));
    }
    const GraphicsDevice *device = bestDiscreteDevice(discrete);
    if (device) {
        return planForDevice(preference, GpuPreference::Discrete, *device,
                             QStringLiteral("automatic: no integrated GPU, using the discrete GPU"));
    }
    return noOverridePlan(preference, GpuPreference::SystemDefault,
                          QStringLiteral("automatic: several discrete GPUs and no integrated GPU; keeping the system selection"));
}

void applyStartupGpuSelection(const GpuLaunchPlan &plan, const GraphicsTopology &topology)
{
    GpuStartupState &state = startupState();
    state.plan = plan;
    state.topology = topology;
    state.originalValues.clear();
    state.originallySet.clear();
    state.modifiedKeys.clear();
    state.applied = false;

    for (const auto &variable : plan.setVariables) {
        recordOriginalValue(state, variable.first);
    }
    for (const QString &key : plan.unsetVariables) {
        recordOriginalValue(state, key);
    }
    for (const auto &variable : plan.setVariables) {
        qputenv(variable.first.toUtf8().constData(), variable.second);
    }
    for (const QString &key : plan.unsetVariables) {
        qunsetenv(key.toUtf8().constData());
    }
    state.applied = true;
}

const GpuLaunchPlan &startupGpuPlan()
{
    return startupState().plan;
}

const GraphicsTopology &startupGpuTopology()
{
    return startupState().topology;
}

GpuPreference startupGpuPreference()
{
    return startupState().plan.requested;
}

QProcessEnvironment gpuSanitizedEnvironment(QProcessEnvironment environment)
{
    const GpuStartupState &state = startupState();
    for (const QString &key : std::as_const(state.modifiedKeys)) {
        if (state.originallySet.contains(key)) {
            environment.insert(key, QString::fromLocal8Bit(state.originalValues.value(key)));
        } else {
            environment.remove(key);
        }
    }
    return environment;
}

void removeGpuSelectionOverrides(QProcessEnvironment &environment)
{
    const GpuStartupState &state = startupState();
    for (const QString &key : std::as_const(state.modifiedKeys)) {
        if (state.originallySet.contains(key)) {
            environment.insert(key, QString::fromLocal8Bit(state.originalValues.value(key)));
        } else {
            environment.remove(key);
        }
    }
}

GpuEnvironmentGuard::GpuEnvironmentGuard()
{
    if (!startupState().applied) {
        return;
    }
    m_active = true;
    restoreOriginalValues();
}

GpuEnvironmentGuard::~GpuEnvironmentGuard()
{
    if (m_active) {
        reapplyPlan();
    }
}

void resetGpuSelectionForTesting()
{
    startupState() = GpuStartupState{};
}

GraphicsSelection::GraphicsSelection(QObject *parent)
    : QObject(parent)
{
    if (!instanceSlot()) {
        instanceSlot() = this;
    }
    const GraphicsTopology &topology = startupGpuTopology();
    const GpuLaunchPlan &plan = startupGpuPlan();
    m_devices = topology.toVariantList();
    m_reliableTopology = topology.reliable;
    m_appliedPreference = static_cast<int>(startupGpuPreference());
    m_effectivePreference = static_cast<int>(plan.effective);
    m_appliedDeviceName = plan.deviceName;
    m_appliedDeviceId = plan.deviceCardName;
    m_selectionReason = plan.reason;
    for (const GraphicsDevice &device : topology.devices) {
        m_hasIntegratedDevice = m_hasIntegratedDevice || device.integrated;
        m_hasDiscreteDevice = m_hasDiscreteDevice || !device.integrated;
    }
}

GraphicsSelection::~GraphicsSelection()
{
    if (instanceSlot() == this) {
        instanceSlot() = nullptr;
    }
}

GraphicsSelection *&GraphicsSelection::instanceSlot()
{
    static GraphicsSelection *instance = nullptr;
    return instance;
}

GraphicsSelection *GraphicsSelection::instance()
{
    return instanceSlot();
}

QVariantList GraphicsSelection::devices() const
{
    return m_devices;
}

bool GraphicsSelection::reliableTopology() const
{
    return m_reliableTopology;
}

int GraphicsSelection::appliedPreference() const
{
    return m_appliedPreference;
}

int GraphicsSelection::effectivePreference() const
{
    return m_effectivePreference;
}

QString GraphicsSelection::appliedDeviceName() const
{
    return m_appliedDeviceName;
}

QString GraphicsSelection::appliedDeviceId() const
{
    return m_appliedDeviceId;
}

QString GraphicsSelection::selectionReason() const
{
    return m_selectionReason;
}

bool GraphicsSelection::hasIntegratedDevice() const
{
    return m_hasIntegratedDevice;
}

bool GraphicsSelection::hasDiscreteDevice() const
{
    return m_hasDiscreteDevice;
}

QString GraphicsSelection::renderer() const
{
    return m_renderer;
}

bool GraphicsSelection::rendererKnown() const
{
    return m_rendererKnown;
}

QString GraphicsSelection::graphicsApi() const
{
    return m_graphicsApi;
}

void GraphicsSelection::adoptRenderer(const QString &renderer, const QString &api, bool known)
{
    const bool changed = renderer != m_renderer || api != m_graphicsApi || known != m_rendererKnown;
    m_renderer = renderer;
    m_graphicsApi = api;
    m_rendererKnown = known;
    if (changed) {
        Q_EMIT rendererChanged();
    }
}

void GraphicsSelection::observeWindow(QQuickWindow *window)
{
    if (!window || m_observed) {
        return;
    }
    m_observed = true;

    const QSGRendererInterface::GraphicsApi api = window->rendererInterface()->graphicsApi();
    if (api == QSGRendererInterface::Software) {
        adoptRenderer(QStringLiteral("Software rasterizer"), graphicsApiName(api), true);
        return;
    }
    if (api != QSGRendererInterface::OpenGL) {
        adoptRenderer(QString(), graphicsApiName(api), false);
        return;
    }

    auto detectionQueued = std::make_shared<std::atomic_bool>(false);
    auto connection = std::make_shared<QMetaObject::Connection>();
    *connection = connect(
        window,
        &QQuickWindow::afterSynchronizing,
        this,
        [this, detectionQueued, connection]() {
            if (detectionQueued->load()) {
                return;
            }
            QByteArray rendererName;
            if (QOpenGLContext *context = QOpenGLContext::currentContext()) {
                if (QOpenGLFunctions *functions = context->functions()) {
                    if (const auto *renderer = functions->glGetString(GL_RENDERER)) {
                        rendererName = QByteArray(reinterpret_cast<const char *>(renderer));
                    }
                }
            }
            if (rendererName.isEmpty()) {
                return;
            }
            bool expected = false;
            if (!detectionQueued->compare_exchange_strong(expected, true)) {
                return;
            }
            QObject::disconnect(*connection);
            QMetaObject::invokeMethod(
                this,
                [this, rendererName]() {
                    adoptRenderer(QString::fromLatin1(rendererName), graphicsApiName(QSGRendererInterface::OpenGL), true);
                },
                Qt::QueuedConnection);
        },
        Qt::DirectConnection);
}

} // namespace kdockw
