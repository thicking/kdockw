// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QProcessEnvironment>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantList>

#include <optional>

class QQuickWindow;

namespace kdockw
{

/// Graphics processor preference persisted in kdockwrc ([Graphics] GpuPreference).
/// The numeric values are part of the config file format; do not renumber.
enum class GpuPreference {
    Automatic = 0,
    Integrated = 1,
    Discrete = 2,
    SystemDefault = 3,
};

/// Stable identifier used by logs and the command line; not user-visible.
QString gpuPreferenceKey(GpuPreference preference);
/// Parses gpuPreferenceKey() output, plus the values accepted by
/// --gpu-preference. Unknown input returns std::nullopt.
std::optional<GpuPreference> gpuPreferenceFromKey(const QString &key);
/// Invalid persisted values fall back to Automatic.
GpuPreference gpuPreferenceFromInt(int value);

struct GraphicsDevice {
    /// DRM card name, e.g. "card1". Identifies the device in logs and QML.
    QString cardName;
    /// Render node path from sysfs, e.g. "/dev/dri/renderD128".
    QString renderNode;
    /// PCI address, e.g. "0000:00:02.0".
    QString pciAddress;
    /// Kernel driver name, e.g. "i915", "amdgpu", "nvidia".
    QString driver;
    int vendorId = 0;
    int deviceId = 0;
    /// Marketing names from pci.ids when available, otherwise the hex ids.
    QString vendorName;
    QString deviceName;
    bool bootVga = false;
    bool enabled = false;
    bool connectedOutput = false;
    /// Display-driving Mesa-capable device. NVIDIA devices are never
    /// classified as integrated; their selection uses PRIME render offload.
    bool integrated = false;

    /// "Intel Corporation Alder Lake-P GT2 [Iris Xe Graphics]"-style label.
    [[nodiscard]] QString displayName() const;
};

struct GraphicsTopology {
    QList<GraphicsDevice> devices;
    /// True when at least one DRM card could be inspected. An empty or
    /// unreliable topology is not an error: the dock falls back to the
    /// session's own GPU choice.
    bool reliable = false;

    [[nodiscard]] QVariantList toVariantList() const;
};

/// pci.ids location used by detectGraphicsTopology(); empty when absent.
/// Checked locations: /usr/share/hwdata/pci.ids, /usr/share/misc/pci.ids,
/// /usr/share/pci.ids.
QString defaultPciIdsPath();

/// Reads /sys/class/drm, the DRM render nodes and pci.ids. Read-only: it does
/// not open the GPU devices, so it does not wake a runtime-suspended dGPU.
/// @p sysfsRoot and @p pciIdsPath exist for fixture-based tests; an empty
/// @p pciIdsPath skips the name lookup and reports vendor/device ids.
GraphicsTopology detectGraphicsTopology(const QString &sysfsRoot = QStringLiteral("/sys"),
                                        const QString &pciIdsPath = defaultPciIdsPath());

struct GpuLaunchPlan {
    GpuPreference requested = GpuPreference::Automatic;
    /// Automatic can resolve to SystemDefault when no reliable preference is
    /// possible; explicit modes keep their value even when their GPU is
    /// missing, with an explanatory reason.
    GpuPreference effective = GpuPreference::Automatic;
    QString deviceCardName;
    QString deviceName;
    /// Human-readable explanation for logs and the settings page.
    QString reason;
    QList<QPair<QString, QByteArray>> setVariables;
    QStringList unsetVariables;

    [[nodiscard]] bool changesEnvironment() const;
};

/// Computes the environment overrides for @p preference against @p topology.
/// Pure: no environment is modified.
GpuLaunchPlan planGpuSelection(GpuPreference preference, const GraphicsTopology &topology);

/// Applies @p plan to this process and remembers the original values. Must
/// run before QApplication is constructed so Mesa and the NVIDIA driver pick
/// the device during graphics initialization. Idempotent per process.
void applyStartupGpuSelection(const GpuLaunchPlan &plan, const GraphicsTopology &topology);

const GpuLaunchPlan &startupGpuPlan();
const GraphicsTopology &startupGpuTopology();
/// Preference actually applied at startup (the requested mode, before fallback).
GpuPreference startupGpuPreference();

/// Restores the pre-KDockW values of every variable KDockW changed. Use for
/// child processes launched from the dock: KDockW's GPU choice must not leak
/// into the applications it starts. Returns the same environment object.
QProcessEnvironment gpuSanitizedEnvironment(QProcessEnvironment environment);
void removeGpuSelectionOverrides(QProcessEnvironment &environment);

/// Temporarily restores the original GPU environment around a synchronous
/// child-process spawn (KIO::ApplicationLauncherJob::start() forks there).
/// The plan is re-applied when the guard leaves scope.
class GpuEnvironmentGuard
{
public:
    GpuEnvironmentGuard();
    ~GpuEnvironmentGuard();
    GpuEnvironmentGuard(const GpuEnvironmentGuard &) = delete;
    GpuEnvironmentGuard &operator=(const GpuEnvironmentGuard &) = delete;

private:
    bool m_active = false;
};

/// Test-only: drops the recorded startup plan and original values so one
/// test cannot observe another test's environment changes.
void resetGpuSelectionForTesting();

/// Read-only QML singleton (`DockGraphics`) describing the startup decision
/// and the GPU that actually renders the dock.
class GraphicsSelection : public QObject
{
    Q_OBJECT

    /// Cards found in /sys/class/drm. Keys: name, displayName, driver,
    /// pciAddress, renderNode, integrated, connectedOutput, bootVga, enabled.
    Q_PROPERTY(QVariantList devices READ devices CONSTANT)
    Q_PROPERTY(bool reliableTopology READ reliableTopology CONSTANT)
    /// Preference requested at startup (0 Automatic, 1 Integrated,
    /// 2 Discrete, 3 System default).
    Q_PROPERTY(int appliedPreference READ appliedPreference CONSTANT)
    /// Mode that is actually in effect after fallback (Automatic can resolve
    /// to Integrated, Discrete or System default).
    Q_PROPERTY(int effectivePreference READ effectivePreference CONSTANT)
    Q_PROPERTY(QString appliedDeviceName READ appliedDeviceName CONSTANT)
    Q_PROPERTY(QString appliedDeviceId READ appliedDeviceId CONSTANT)
    Q_PROPERTY(QString selectionReason READ selectionReason CONSTANT)
    /// True when at least one device is classified as integrated/discrete.
    Q_PROPERTY(bool hasIntegratedDevice READ hasIntegratedDevice CONSTANT)
    Q_PROPERTY(bool hasDiscreteDevice READ hasDiscreteDevice CONSTANT)
    /// GL_RENDERER of the first dock frame, or a backend description when no
    /// OpenGL renderer string is available.
    Q_PROPERTY(QString renderer READ renderer NOTIFY rendererChanged)
    Q_PROPERTY(bool rendererKnown READ rendererKnown NOTIFY rendererChanged)
    Q_PROPERTY(QString graphicsApi READ graphicsApi NOTIFY rendererChanged)

public:
    explicit GraphicsSelection(QObject *parent = nullptr);
    ~GraphicsSelection() override;

    [[nodiscard]] static GraphicsSelection *instance();

    [[nodiscard]] QVariantList devices() const;
    [[nodiscard]] bool reliableTopology() const;
    [[nodiscard]] int appliedPreference() const;
    [[nodiscard]] int effectivePreference() const;
    [[nodiscard]] QString appliedDeviceName() const;
    [[nodiscard]] QString appliedDeviceId() const;
    [[nodiscard]] QString selectionReason() const;
    [[nodiscard]] bool hasIntegratedDevice() const;
    [[nodiscard]] bool hasDiscreteDevice() const;
    [[nodiscard]] QString renderer() const;
    [[nodiscard]] bool rendererKnown() const;
    [[nodiscard]] QString graphicsApi() const;

    /// Starts observing the dock window's scene graph to identify the GPU
    /// that actually renders it. Safe to call more than once; only the first
    /// window is used.
    void observeWindow(QQuickWindow *window);

Q_SIGNALS:
    void rendererChanged();

private:
    void adoptRenderer(const QString &renderer, const QString &api, bool known);
    static GraphicsSelection *&instanceSlot();

    QVariantList m_devices;
    bool m_reliableTopology = false;
    int m_appliedPreference = 0;
    int m_effectivePreference = 0;
    QString m_appliedDeviceName;
    QString m_appliedDeviceId;
    QString m_selectionReason;
    bool m_hasIntegratedDevice = false;
    bool m_hasDiscreteDevice = false;
    QString m_renderer;
    QString m_graphicsApi;
    bool m_rendererKnown = false;
    bool m_observed = false;
};

} // namespace kdockw
