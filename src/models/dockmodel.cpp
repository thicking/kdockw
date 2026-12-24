// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#include "dockmodel.h"

#include "kdockw.h"

#include "applicationcatalog.h"
#include "applicationlauncherstate.h"
#include "iconreorderdiag.h"
#include "config/applicationconfig.h"
#include "shell/outputordermonitor.h"
#include "taskiconprovider.h"
#include "trashstate.h"

#include <taskmanager/abstracttasksmodel.h>
#include <taskmanager/tasksmodel.h>

#include <algorithm>
#include <QCryptographicHash>
#include <QFileInfo>
#include <QFileDialog>
#include <QGuiApplication>
#include <QImageReader>
#include <QIcon>
#include <QLoggingCategory>
#include <QRect>
#include <QVariant>
#include <QScreen>
#include <QSet>
#include <QDir>
#include <QWindow>
#include <QApplication>
#include <KIconDialog>
#include <KLocalizedString>
#ifdef KDOCKW_DIAGNOSTIC_BUILD
#include <QTimer>
#endif

#include <utility>
#ifdef KDOCKW_DIAGNOSTIC_BUILD
#include <QElapsedTimer>
#endif

Q_LOGGING_CATEGORY(lcModel, "kdockw.model")

namespace kdockw
{
namespace
{
// launcherList() serializes activity-scoped launchers as "[ids]\n<url>", so a
// string lookup misses them; launcherPosition() matches the URL itself.
bool isPinnedTask(const TaskManager::TasksModel &model, const QModelIndex &index)
{
    if (!index.isValid()) {
        return false;
    }
    const QUrl url = index.data(TaskManager::AbstractTasksModel::LauncherUrlWithoutIcon).toUrl();
    return url.isValid() && model.launcherPosition(url) != -1;
}

QStringList windowIdStrings(const QModelIndex &index)
{
    const QVariantList windowIds = index.data(TaskManager::AbstractTasksModel::WinIdList).toList();
    QStringList ids;
    ids.reserve(windowIds.size());
    for (const QVariant &windowId : windowIds) {
        ids.append(windowId.toString());
    }
    return ids;
}

QString rawIconKey(const QModelIndex &index, const QString &appId, const QIcon &icon)
{
    // Window IDs are the stable task identity across row movement. Grouped
    // tasks may expose the same IDs in a different order, so canonicalize
    // them before hashing. Launchers use their URL; AppId is only the final
    // TaskManager/KService identity fallback and is never exposed in the key.
    QStringList identityParts;
    const QVariantList windowIds = index.data(TaskManager::AbstractTasksModel::WinIdList).toList();
    identityParts.reserve(windowIds.size());
    for (const QVariant &windowId : windowIds) {
        identityParts.append(QString::fromLatin1(windowId.typeName()) + QLatin1Char('=')
            + windowId.toString());
    }
    std::sort(identityParts.begin(), identityParts.end());

    QByteArray identity;
    if (!identityParts.isEmpty()) {
        identity = identityParts.join(QLatin1Char('\x1f')).toUtf8();
    } else {
        const QUrl launcherUrl = index.data(TaskManager::AbstractTasksModel::LauncherUrlWithoutIcon).toUrl();
        identity = launcherUrl.isValid() ? launcherUrl.toString().toUtf8() : appId.toUtf8();
    }

    QByteArray material = identity;
    material.append('\0');
    material.append(QByteArray::number(static_cast<qulonglong>(icon.cacheKey()), 16));
    const QByteArray digest = QCryptographicHash::hash(material, QCryptographicHash::Sha256).toHex();
    return QStringLiteral("raw:%1").arg(QString::fromLatin1(digest));
}
} // namespace

DockModel::DockModel(QObject *parent, KDockWSettings *settings)
    : QObject(parent)
    , m_dockEntriesModel(std::make_unique<DockEntriesModel>(this))
    , m_applicationCatalog(std::make_unique<ApplicationCatalog>(this))
    , m_applicationLauncherState(std::make_unique<ApplicationLauncherState>(settings, this))
    , m_trashState(std::make_unique<TrashState>(this))
    , m_mediaPlayerController(std::make_unique<MediaPlayerController>(this))
    , m_tasksModel(std::make_unique<TaskManager::TasksModel>(this))
    , m_virtualDesktopInfo(std::make_shared<TaskManager::VirtualDesktopInfo>(this))
    , m_activityInfo(std::make_shared<TaskManager::ActivityInfo>(this))
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    m_performanceDiagnosticsEnabled = qEnvironmentVariable("KDOCKW_PERF_DIAGNOSTICS") == QLatin1String("1");
    if (m_performanceDiagnosticsEnabled) {
        m_performanceClock.start();
        m_performanceReportTimer = new QTimer(this);
        m_performanceReportTimer->setInterval(5000);
        connect(m_performanceReportTimer, &QTimer::timeout, this, [this] {
            const qint64 elapsedMs = m_performanceClock.restart();
            qCInfo(lcModel).noquote()
                << "[KDOCKW_PERF_TASK_MANAGER]"
                << "intervalMs=" << elapsedMs
                << "partitionRequests=" << m_partitionRequests
                << "partitionCoalesced=" << m_partitionCoalesced
                << "partitionRuns=" << m_partitionRuns
                << "partitionTotalMs=" << (m_partitionNanos / 1000000.0)
                << "partitionMaxMs=" << (m_partitionMaxNanos / 1000000.0)
                << "taskStructuralSignals=" << m_taskSignals
                << "dataChangedRanges=" << m_taskDataChangedRanges
                << "dataChangedRows=" << m_taskDataChangedRows
                << "dataChangedRoles=" << [&] {
                    QStringList values;
                    for (auto it = m_taskDataChangedRoleCounts.cbegin(); it != m_taskDataChangedRoleCounts.cend(); ++it) {
                        values.append(QStringLiteral("%1:%2").arg(it.key()).arg(it.value()));
                    }
                    values.sort();
                    return values.join(QLatin1Char(','));
                }()
                << "iconRevisionChangesObserved=" << m_iconRevisionChangesObserved
                << "delegatesCreated=" << m_delegateCreated
                << "delegatesDestroyed=" << m_delegateDestroyed
                << "delegatesLive=" << m_delegateLive
                << "taskRows=" << m_tasksModel->rowCount();
            m_partitionRequests = 0;
            m_partitionCoalesced = 0;
            m_partitionRuns = 0;
            m_partitionNanos = 0;
            m_partitionMaxNanos = 0;
            m_taskSignals = 0;
            m_taskDataChangedRows = 0;
            m_taskDataChangedRanges = 0;
            m_taskDataChangedRoleCounts.clear();
            m_delegateCreated = 0;
            m_delegateDestroyed = 0;
            m_iconRevisionChangesObserved = 0;
        });
        m_performanceReportTimer->start();
    }
#endif
    // TasksModel implements QQmlParserStatus. When created from C++ (not QML),
    // classBegin/componentComplete are not called by the QML engine.
    // We must call them manually to trigger internal model initialization.
    //
    // CRITICAL: Mirror QML's initialization order:
    //   1. classBegin()
    //   2. All properties set (including virtualDesktop, activity, screenGeometry)
    //   3. componentComplete() — activates internal source models
    //
    // Setting virtualDesktop/activity/screenGeometry AFTER componentComplete()
    // causes the Wayland window backend to miss running windows.
    m_tasksModel->classBegin();

    // Configure for dock-style behavior:
    // - Group windows by application (pinned + running merged)
    // - Manual sort for drag reordering
    // - Hide activated launchers (avoid duplicates: pinned + running)
    m_tasksModel->setGroupMode(TaskManager::TasksModel::GroupApplications);
    m_tasksModel->setSortMode(TaskManager::TasksModel::SortManual);
    m_tasksModel->setHideActivatedLaunchers(true);
    m_tasksModel->setSeparateLaunchers(false);
    m_tasksModel->setLaunchInPlace(true);
    m_tasksModel->setGroupInline(false);
    m_tasksModel->setTaskReorderingEnabled(true);

    // VirtualDesktopInfo and ActivityInfo are required for the Wayland
    // window backend to properly detect running windows on KDE Plasma.
    // These MUST be set BEFORE componentComplete() — mirrors QML property binding order.
    m_tasksModel->setVirtualDesktop(m_virtualDesktopInfo->currentDesktop());
    m_tasksModel->setActivity(m_activityInfo->currentActivity());

    // Screen geometry — Plasma Task Manager always sets this. Use the Plasma
    // primary (kde_output_order_v1), not the Qt primary which is just the
    // first wl_output and never tracks KWin's priority changes.
    if (auto *screen = kdockw::OutputOrderMonitor::instance()->primaryScreen()) {
        m_tasksModel->setScreenGeometry(screen->geometry());
    }
    connect(kdockw::OutputOrderMonitor::instance(), &kdockw::OutputOrderMonitor::primaryOutputChanged, this, [this] {
        if (auto *screen = kdockw::OutputOrderMonitor::instance()->primaryScreen()) {
            m_tasksModel->setScreenGeometry(screen->geometry());
        }
    });

    // Show all windows regardless of desktop/screen/activity.
    // Filtering can be enabled later (M8: multi-monitor + virtual desktop).
    m_tasksModel->setFilterByVirtualDesktop(false);
    m_tasksModel->setFilterByScreen(false);
    m_tasksModel->setFilterByActivity(false);
    m_tasksModel->setFilterHidden(false);

    // NOW activate internal source models (launcher model, window model, etc.)
    // All properties are set, so the backends will correctly discover running windows.
    m_tasksModel->componentComplete();

    connect(m_dockEntriesModel.get(), &DockEntriesModel::entriesChanged, this, &DockModel::dockEntriesChanged);
    connect(m_tasksModel.get(), &TaskManager::TasksModel::launcherListChanged, this, [this]() {
        m_dockEntriesModel->syncTaskOrder(m_tasksModel->launcherList());
    });

#ifdef KDOCKW_DIAGNOSTIC_BUILD
    if (diagnosticTaskLoggingEnabled()) {
        const auto logSnapshot = [this](const QString &reason) {
            int windows = 0;
            int launchers = 0;
            int startups = 0;
            const auto logRows = [this, &windows, &launchers, &startups](const QModelIndex &parent, const auto &self) -> void {
                const int count = m_tasksModel->rowCount(parent);
                for (int row = 0; row < count; ++row) {
                    const QModelIndex index = m_tasksModel->index(row, 0, parent);
                    const bool isWindow = index.data(TaskManager::AbstractTasksModel::IsWindow).toBool();
                    const bool isLauncher = index.data(TaskManager::AbstractTasksModel::IsLauncher).toBool();
                    const bool isStartup = index.data(TaskManager::AbstractTasksModel::IsStartup).toBool();
                    windows += isWindow;
                    launchers += isLauncher;
                    startups += isStartup;
                    qCInfo(lcModel).noquote() << "Task diagnostic row"
                        << "path=" << (parent.isValid() ? QStringLiteral("child") : QStringLiteral("root"))
                        << row
                        << "AppId=" << index.data(TaskManager::AbstractTasksModel::AppId).toString()
                        << "launcher=" << index.data(TaskManager::AbstractTasksModel::LauncherUrlWithoutIcon).toUrl().toString()
                        << "window=" << isWindow
                        << "startup=" << isStartup
                        << "launcherTask=" << isLauncher
                        << "hasLauncher=" << index.data(TaskManager::AbstractTasksModel::HasLauncher).toBool()
                        << "windowIds=" << index.data(TaskManager::AbstractTasksModel::WinIdList).toList();
                    if (index.data(TaskManager::AbstractTasksModel::IsGroupParent).toBool()) {
                        self(index, self);
                    }
                }
            };
            logRows({}, logRows);
            qCInfo(lcModel) << "Task diagnostic snapshot:" << reason
                << "rows=" << m_tasksModel->rowCount()
                << "windows=" << windows << "launchers=" << launchers << "startups=" << startups;
        };
        const auto queueSnapshot = [this, logSnapshot](const QString &reason) {
            QTimer::singleShot(0, this, [logSnapshot, reason]() { logSnapshot(reason); });
        };
        queueSnapshot(QStringLiteral("initial"));
        connect(m_tasksModel.get(), &QAbstractItemModel::rowsInserted, this, [queueSnapshot]() { queueSnapshot(QStringLiteral("rows inserted")); });
        connect(m_tasksModel.get(), &QAbstractItemModel::rowsRemoved, this, [queueSnapshot]() { queueSnapshot(QStringLiteral("rows removed")); });
        connect(m_tasksModel.get(), &QAbstractItemModel::modelReset, this, [queueSnapshot]() { queueSnapshot(QStringLiteral("model reset")); });
        // DND-ICON-REG-01 trace: synchronous, monotonic-timestamped record
        // of every structural/data change on the TaskManager model, so a
        // reorder can be compared with a new-task insertion event by event.
        connect(m_tasksModel.get(), &QAbstractItemModel::rowsMoved, this,
                [](const QModelIndex &parent, int start, int end, const QModelIndex &destinationParent, int destinationChild) {
                    qCInfo(lcModel).noquote() << iconReorderPrefix()
                        << "tasks rowsMoved parentValid=" << parent.isValid()
                        << "start=" << start << "end=" << end
                        << "destinationParentValid=" << destinationParent.isValid()
                        << "destinationChild=" << destinationChild;
                });
        connect(m_tasksModel.get(), &QAbstractItemModel::layoutChanged, this,
                [](const QList<QPersistentModelIndex> &, QAbstractItemModel::LayoutChangeHint) {
                    qCInfo(lcModel).noquote() << iconReorderPrefix() << "tasks layoutChanged";
                });
        connect(m_tasksModel.get(), &QAbstractItemModel::dataChanged, this,
                [](const QModelIndex &topLeft, const QModelIndex &bottomRight, const QList<int> &roles) {
                    qCInfo(lcModel).noquote() << iconReorderPrefix()
                        << "tasks dataChanged rows=" << topLeft.row() << "-" << bottomRight.row()
                        << "roles=" << roles;
                });

        // Attention-animation diagnostics: trace only the TaskManager role and
        // row shape. Never include application IDs, URLs, window IDs, or titles.
        connect(m_tasksModel.get(), &QAbstractItemModel::dataChanged, this,
            [this](const QModelIndex &topLeft, const QModelIndex &bottomRight, const QList<int> &roles) {
                if (!roles.isEmpty() && !roles.contains(TaskManager::AbstractTasksModel::IsDemandingAttention)) {
                    return;
                }
                for (int row = topLeft.row(); row <= bottomRight.row(); ++row) {
                    const QModelIndex index = m_tasksModel->index(row, topLeft.column(), topLeft.parent());
                    if (!index.isValid()) {
                        continue;
                    }
                    qCInfo(lcModel).noquote()
                        << "Attention diagnostic: phase=task-model-data-changed"
                        << "row=" << row
                        << "isWindow=" << index.data(TaskManager::AbstractTasksModel::IsWindow).toBool()
                        << "isGroupParent=" << index.data(TaskManager::AbstractTasksModel::IsGroupParent).toBool()
                        << "isActive=" << index.data(TaskManager::AbstractTasksModel::IsActive).toBool()
                        << "isDemandingAttention=" << index.data(TaskManager::AbstractTasksModel::IsDemandingAttention).toBool();
                }
            });
    }
#endif

    // Track desktop/activity changes so the model stays up to date.
    connect(m_virtualDesktopInfo.get(), &TaskManager::VirtualDesktopInfo::currentDesktopChanged, this, [this]() {
        m_tasksModel->setVirtualDesktop(m_virtualDesktopInfo->currentDesktop());
        Q_EMIT currentDesktopChanged();
    });
    connect(m_activityInfo.get(), &TaskManager::ActivityInfo::currentActivityChanged, this, [this]() {
        m_tasksModel->setActivity(m_activityInfo->currentActivity());
    });

    // Launch in place: a task started for a visible pinned launcher replaces
    // that launcher at its position. libtaskmanager stopped doing this for
    // manual sorting when it moved launcher hiding into TaskFilterProxyModel
    // (plasma-workspace 4a513cce1, shipped in Plasma 6.8 as c2c859523), so
    // the task is appended at the end instead. The deferred pass below
    // compares the model with the order it last settled and moves such a
    // task back into its launcher's slot.
    connect(m_tasksModel.get(), &QAbstractItemModel::modelAboutToBeReset, this, [this]() {
        m_settledRows.clear();
    });

    // Defer sorting until the source model has finished its current change.
    // Our own moves emit layout signals synchronously; ignore those while
    // reconciling so they cannot recursively queue another sorting pass.
    connect(m_tasksModel.get(), &QAbstractItemModel::rowsInserted, this, &DockModel::scheduleTaskPartition);
    connect(m_tasksModel.get(), &QAbstractItemModel::rowsRemoved, this, &DockModel::scheduleTaskPartition);
    connect(m_tasksModel.get(), &QAbstractItemModel::rowsMoved, this, &DockModel::scheduleTaskPartition);
    connect(m_tasksModel.get(), &QAbstractItemModel::modelReset, this, &DockModel::scheduleTaskPartition);
    connect(m_tasksModel.get(), &QAbstractItemModel::layoutChanged, this, &DockModel::scheduleTaskPartition);
    connect(m_tasksModel.get(), &TaskManager::TasksModel::launcherListChanged, this, &DockModel::scheduleTaskPartition);
    connect(m_tasksModel.get(), &QAbstractItemModel::dataChanged, this, [this](const QModelIndex &, const QModelIndex &, const QList<int> &roles) {
        if (roles.isEmpty() || roles.contains(TaskManager::AbstractTasksModel::LauncherUrlWithoutIcon)
            || roles.contains(TaskManager::AbstractTasksModel::LauncherUrl) || roles.contains(TaskManager::AbstractTasksModel::HasLauncher)
            || roles.contains(TaskManager::AbstractTasksModel::IsGroupParent)) {
            scheduleTaskPartition();
        }
    });
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    if (m_performanceDiagnosticsEnabled) {
        const auto countSignal = [this] { ++m_taskSignals; };
        connect(m_tasksModel.get(), &QAbstractItemModel::rowsInserted, this, countSignal);
        connect(m_tasksModel.get(), &QAbstractItemModel::rowsRemoved, this, countSignal);
        connect(m_tasksModel.get(), &QAbstractItemModel::rowsMoved, this, countSignal);
        connect(m_tasksModel.get(), &QAbstractItemModel::layoutChanged, this, countSignal);
        connect(m_tasksModel.get(), &QAbstractItemModel::modelReset, this, countSignal);
        connect(m_tasksModel.get(), &QAbstractItemModel::dataChanged, this,
            [this](const QModelIndex &topLeft, const QModelIndex &bottomRight, const QList<int> &roles) {
                ++m_taskDataChangedRanges;
                m_taskDataChangedRows += static_cast<quint64>(std::max(1, bottomRight.row() - topLeft.row() + 1));
                if (roles.isEmpty()) {
                    ++m_taskDataChangedRoleCounts[QStringLiteral("all")];
                    return;
                }
                const auto names = m_tasksModel->roleNames();
                for (const int role : roles) {
                    const auto name = names.value(role);
                    ++m_taskDataChangedRoleCounts[name.isEmpty() ? QString::number(role) : QString::fromLatin1(name)];
                }
            });
    }
#endif
    scheduleTaskPartition();

    // Debug logging for model membership and lifecycle changes. This keeps
    // diagnostics available when a task is absent without logging window
    // titles or other user content.
    connect(m_tasksModel.get(), &QAbstractItemModel::rowsInserted, this, [this]() {
        qCDebug(lcModel) << "Task rows after insert:" << m_tasksModel->rowCount();
        for (int row = 0; row < m_tasksModel->rowCount(); ++row) {
            const QModelIndex index = m_tasksModel->index(row, 0);
            qCDebug(lcModel) << "Task row" << row
                << "AppId" << index.data(TaskManager::AbstractTasksModel::AppId).toString()
                << "window" << index.data(TaskManager::AbstractTasksModel::IsWindow).toBool()
                << "startup" << index.data(TaskManager::AbstractTasksModel::IsStartup).toBool()
                << "launcher" << index.data(TaskManager::AbstractTasksModel::IsLauncher).toBool()
                << "pinned" << isPinnedTask(*m_tasksModel, index);
        }
    });
    connect(m_tasksModel.get(), &QAbstractItemModel::rowsRemoved, this, [this]() {
        qCDebug(lcModel) << "Task rows after remove:" << m_tasksModel->rowCount();
    });
    connect(m_tasksModel.get(), &QAbstractItemModel::dataChanged, this,
        [this](const QModelIndex &topLeft, const QModelIndex &bottomRight, const QList<int> &) {
            for (int row = topLeft.row(); row <= bottomRight.row(); ++row) {
                const QModelIndex index = m_tasksModel->index(row, 0);
                qCDebug(lcModel) << "Task row changed" << row
                    << "AppId" << index.data(TaskManager::AbstractTasksModel::AppId).toString()
                    << "window" << index.data(TaskManager::AbstractTasksModel::IsWindow).toBool()
                    << "startup" << index.data(TaskManager::AbstractTasksModel::IsStartup).toBool()
                    << "launcher" << index.data(TaskManager::AbstractTasksModel::IsLauncher).toBool()
                    << "pinned" << isPinnedTask(*m_tasksModel, index);
            }
    });

    m_dockPresentationModel = std::make_unique<DockPresentationModel>(
        m_tasksModel.get(), m_dockEntriesModel.get(), this, diagnosticTaskLoggingEnabled());
    m_dockPresentationModel->setSeparateLaunchers(m_separateLaunchers);
    m_dockPresentationModel->setMediaPlayerAvailable(m_mediaPlayerEnabled && m_mediaPlayerController->available());
    if (settings) {
        m_dockPresentationModel->setMediaPlayerDisplayMode(settings->mediaPlayerDisplayMode());
        m_dockPresentationModel->setMediaPlayerExpandedWidth(settings->mediaPlayerExpandedWidth());
        m_mediaPlayerController->setVolumeControlMode(settings->mediaPlayerVolumeMode());
    }
    if (settings) {
        m_mediaPlayerController->setVisibilityPolicy(settings->mediaPlayerAutoVisibility(),
            settings->mediaPlayerShowPaused(), settings->mediaPlayerStoppedHideDelay() * 1000);
    }
    connect(m_mediaPlayerController.get(), &MediaPlayerController::availabilityChanged, this, [this] {
        m_dockPresentationModel->setMediaPlayerAvailable(m_mediaPlayerEnabled && m_mediaPlayerController->available());
    });
    connect(m_dockPresentationModel.get(), &DockPresentationModel::pinnedEntryCountChanged, this, &DockModel::pinnedDockEntryCountChanged);
}

DockModel::~DockModel() = default;

TaskManager::TasksModel *DockModel::tasksModel() const
{
    return m_tasksModel.get();
}

DockEntriesModel *DockModel::dockEntriesModel() const
{
    return m_dockEntriesModel.get();
}

DockPresentationModel *DockModel::dockPresentationModel() const
{
    return m_dockPresentationModel.get();
}

QAbstractItemModel *DockModel::visibleDockRows() const
{
    return m_dockPresentationModel ? m_dockPresentationModel->visibleRows() : nullptr;
}

QAbstractItemModel *DockModel::overflowDockRows() const
{
    return m_dockPresentationModel ? m_dockPresentationModel->overflowRows() : nullptr;
}

ApplicationCatalog *DockModel::applicationCatalog() const
{
    return m_applicationCatalog.get();
}

ApplicationLauncherState *DockModel::applicationLauncherState() const
{
    return m_applicationLauncherState.get();
}

TrashState *DockModel::trashState() const
{
    return m_trashState.get();
}

MediaPlayerController *DockModel::mediaPlayerController() const
{
    return m_mediaPlayerController.get();
}

void DockModel::setMediaPlayerEnabled(bool enabled)
{
    if (m_mediaPlayerEnabled == enabled) return;
    m_mediaPlayerEnabled = enabled;
    if (m_dockPresentationModel) {
        m_dockPresentationModel->setMediaPlayerAvailable(enabled && m_mediaPlayerController->available());
    }
}

int DockModel::pinnedDockEntryCount() const
{
    return m_dockPresentationModel ? m_dockPresentationModel->pinnedEntryCount() : m_pinnedTaskCount;
}

bool DockModel::taskDiagnosticsEnabled() const
{
    return diagnosticTaskLoggingEnabled();
}

QString DockModel::dockEntries() const
{
    return DockEntriesCodec::encode(m_dockEntriesModel->entries());
}

void DockModel::loadDockEntries(const QString &serialized)
{
    const DockEntriesCodec::DecodeResult decoded = DockEntriesCodec::decode(serialized);
    const QList<DockEntry> entries = decoded.validDocument ? decoded.entries : DockEntriesCodec::fromLegacyLaunchers(pinnedLaunchers());
    m_dockEntriesModel->setEntries(entries);

    QStringList launcherUrls;
    for (const DockEntry &entry : entries) {
        if (entry.type == DockEntryType::Task) {
            launcherUrls.append(entry.url.toString());
        }
    }
    m_tasksModel->setLauncherList(launcherUrls);
}

TaskManager::VirtualDesktopInfo *DockModel::virtualDesktopInfo() const
{
    return m_virtualDesktopInfo.get();
}

TaskManager::ActivityInfo *DockModel::activityInfo() const
{
    return m_activityInfo.get();
}

QStringList DockModel::pinnedLaunchers() const
{
    return m_tasksModel->launcherList();
}

void DockModel::setPinnedLaunchers(const QStringList &launchers)
{
    m_tasksModel->setLauncherList(launchers);
    m_dockEntriesModel->syncTaskOrder(m_tasksModel->launcherList());
    Q_EMIT pinnedLaunchersChanged();
}

bool DockModel::separateLaunchers() const
{
    return m_separateLaunchers;
}

void DockModel::setSeparateLaunchers(bool separate)
{
    if (m_separateLaunchers == separate) {
        return;
    }
    m_separateLaunchers = separate;
    if (m_dockPresentationModel) {
        m_dockPresentationModel->setSeparateLaunchers(separate);
    }
    scheduleTaskPartition();
}

int DockModel::pinnedTaskCount() const
{
    return m_pinnedTaskCount;
}

bool DockModel::moveTask(int fromIndex, int toIndex)
{
    if (!m_tasksModel->move(fromIndex, toIndex)) {
        return false;
    }
    // TasksModel::move() updates its manual sort map. syncLaunchers() commits
    // that order to the launcher model, retains launchers with no visible row
    // (including pins hidden by hideActivatedLaunchers), and re-evaluates the
    // outer filter after setLauncherList() (it calls invalidateFilter()).
    // Rebuilding the launcher list from visible rows here resets the model's
    // just-moved order on Plasma 6.3–6.8 even though the persisted list
    // appears correct.
    m_tasksModel->syncLaunchers();
    m_dockEntriesModel->syncTaskOrder(m_tasksModel->launcherList());
    // The user's order is the new settled order: a launcher-slot repair still
    // pending from before the move must not undo it.
    snapshotSettledRows();
    return true;
}

bool DockModel::moveDockEntry(const QString &entryId, const QString &targetEntryId)
{
    if (entryId.isEmpty() || targetEntryId.isEmpty() || entryId == targetEntryId) {
        return false;
    }

    const QList<DockEntry> entriesBefore = m_dockEntriesModel->entries();
    int sourceIndex = -1;
    int targetIndex = -1;
    const auto taskUrls = [](const QList<DockEntry> &entries) {
        QStringList urls;
        urls.reserve(entries.size());
        for (const DockEntry &entry : entries) {
            if (entry.type == DockEntryType::Task) {
                urls.append(entry.url.toString());
            }
        }
        return urls;
    };
    for (qsizetype index = 0; index < entriesBefore.size(); ++index) {
        if (entriesBefore.at(index).id == entryId) {
            sourceIndex = static_cast<int>(index);
        } else if (entriesBefore.at(index).id == targetEntryId) {
            targetIndex = static_cast<int>(index);
        }
    }
    if (sourceIndex < 0 || targetIndex < 0 || sourceIndex == targetIndex) {
        return false;
    }

    const DockEntry sourceEntry = entriesBefore.at(sourceIndex);
    const DockEntry targetEntry = entriesBefore.at(targetIndex);
    const QStringList oldTaskOrder = taskUrls(entriesBefore);
    QList<DockEntry> reorderedEntries = entriesBefore;
    reorderedEntries.move(sourceIndex, targetIndex);
    const QStringList newTaskOrder = taskUrls(reorderedEntries);
    const bool taskOrderChanged = newTaskOrder != oldTaskOrder;
    const bool sourceIsTask = sourceEntry.type == DockEntryType::Task;

    // A pure LauncherTasksModel reorder (same launcher set, different order)
    // reaches TaskFilterProxyModel as layoutChanged; TaskGroupingProxyModel in
    // Plasma 6.6.6 does not handle source layout changes, so a direct
    // TasksModel::setLauncherList() leaves the outer hideActivatedLaunchers
    // filter attached to old source row slots (duplicate launcher row and a
    // lost pinned launcher). Route every live Task-entry reorder through the
    // supported move() + syncLaunchers() path instead: syncLaunchers() calls
    // invalidateFilter() after setLauncherList() and restores the invariant.
    int sourceTaskRow = -1;
    int targetTaskRow = -1;
    int newTaskIndex = -1;
    if (taskOrderChanged) {
        if (!sourceIsTask || oldTaskOrder.size() != newTaskOrder.size()) {
            return false;
        }
        const QString sourceUrl = sourceEntry.url.toString();
        newTaskIndex = static_cast<int>(newTaskOrder.indexOf(sourceUrl));
        if (newTaskIndex < 0 || newTaskIndex >= oldTaskOrder.size()) {
            return false;
        }
        const QString targetTaskUrl = oldTaskOrder.at(newTaskIndex);

        // Resolve each pinned task entry to the single visible TaskManager
        // row it backs (launcher, window, startup or group parent). Matching
        // by resolved launcher position also covers URL metadata and local
        // .desktop path normalization.
        QHash<QString, int> rowByTaskUrl;
        rowByTaskUrl.reserve(oldTaskOrder.size());
        const int taskRowCount = m_tasksModel->rowCount();
        for (const QString &taskUrlString : oldTaskOrder) {
            if (rowByTaskUrl.contains(taskUrlString)) {
                continue;
            }
            const int launcherPos = m_tasksModel->launcherPosition(QUrl(taskUrlString));
            int foundRow = -1;
            if (launcherPos >= 0) {
                for (int row = 0; row < taskRowCount; ++row) {
                    const QModelIndex index = m_tasksModel->index(row, 0);
                    if (!isPinnedTask(*m_tasksModel, index)) {
                        continue;
                    }
                    const QUrl rowUrl = index.data(TaskManager::AbstractTasksModel::LauncherUrlWithoutIcon).toUrl();
                    if (m_tasksModel->launcherPosition(rowUrl) == launcherPos) {
                        foundRow = row;
                        break;
                    }
                }
            }
            rowByTaskUrl.insert(taskUrlString, foundRow);
        }
        sourceTaskRow = rowByTaskUrl.value(sourceUrl, -1);
        targetTaskRow = rowByTaskUrl.value(targetTaskUrl, -1);
        if (sourceTaskRow < 0 || targetTaskRow < 0 || sourceTaskRow == targetTaskRow) {
            qCWarning(lcModel) << "Could not resolve pinned task rows for dock entry reorder"
                               << "sourceRow=" << sourceTaskRow << "targetRow=" << targetTaskRow
                               << "oldTaskCount=" << oldTaskOrder.size() << "taskRows=" << taskRowCount;
            return false;
        }
    }

    if (diagnosticTaskLoggingEnabled()) {
        const auto typeName = [](DockEntryType type) {
            return type == DockEntryType::Task ? QStringLiteral("task")
                : type == DockEntryType::FolderStack ? QStringLiteral("folderStack")
                : QStringLiteral("builtInWidget");
        };
        qCInfo(lcModel).noquote() << iconReorderPrefix()
            << "moveDockEntry request sourceId=" << entryId
            << "targetId=" << targetEntryId
            << "sourceType=" << typeName(sourceEntry.type)
            << "targetType=" << typeName(targetEntry.type)
            << "sourceIndex=" << sourceIndex << "targetIndex=" << targetIndex
            << "taskOrderChanged=" << taskOrderChanged
            << "sourceTaskRow=" << sourceTaskRow
            << "targetTaskRow=" << targetTaskRow
            << "newTaskIndex=" << newTaskIndex;
    }

    if (!m_dockEntriesModel->moveEntryById(entryId, targetEntryId)) {
        return false;
    }

    bool movedThroughTasksModel = false;
    if (taskOrderChanged) {
        if (!m_tasksModel->move(sourceTaskRow, targetTaskRow)) {
            qCWarning(lcModel) << "Could not move pinned task" << sourceTaskRow << "to" << targetTaskRow;
            // Restore the exact previous mixed entry order; failure here is
            // exceptional (the rows were resolved and validated above).
            m_dockEntriesModel->setEntries(entriesBefore);
            return false;
        }
        m_tasksModel->syncLaunchers();
        movedThroughTasksModel = true;
    }

    snapshotSettledRows();
    Q_EMIT pinnedLaunchersChanged();
    if (diagnosticTaskLoggingEnabled()) {
        qCInfo(lcModel).noquote() << iconReorderPrefix()
            << "moveDockEntry applied sourceId=" << entryId
            << "targetId=" << targetEntryId
            << "path=" << (movedThroughTasksModel ? QStringLiteral("moveSyncLaunchers")
                                                  : QStringLiteral("entriesOnly"))
            << "taskOrderChanged=" << taskOrderChanged
            << "sourceTaskRow=" << sourceTaskRow
            << "targetTaskRow=" << targetTaskRow
            << "entries=" << m_dockEntriesModel->count()
            << "taskRows=" << m_tasksModel->rowCount();
    }
    return true;
}

void DockModel::scheduleTaskPartition()
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    if (m_performanceDiagnosticsEnabled) ++m_partitionRequests;
#endif
    if (m_partitionPending || m_reconcilingPartition) {
#ifdef KDOCKW_DIAGNOSTIC_BUILD
        if (m_performanceDiagnosticsEnabled) ++m_partitionCoalesced;
#endif
        return;
    }
    m_partitionPending = true;
    QMetaObject::invokeMethod(
        this,
        [this] {
            m_partitionPending = false;
            reconcileTaskPartition();
        },
        Qt::QueuedConnection);
}

void DockModel::reconcileTaskPartition()
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    QElapsedTimer perfTimer;
    if (m_performanceDiagnosticsEnabled) perfTimer.start();
#endif
    m_reconcilingPartition = true;
    bool moved = placeStartedTasksInLauncherSlots();

    int pinnedCount = 0;
    if (m_separateLaunchers) {
        bool moveFailed = false;
        const int count = m_tasksModel->rowCount();
        // Insertion into the next pinned slot preserves both zones' relative
        // order. Classify each row once; already partitioned rows need no move.
        for (int row = 0; row < count; ++row) {
            if (!isPinnedTask(*m_tasksModel, m_tasksModel->index(row, 0))) {
                continue;
            }
            if (row != pinnedCount && !moveFailed) {
                if (m_tasksModel->move(row, pinnedCount)) {
                    moved = true;
                } else {
                    qCWarning(lcModel) << "Could not move pinned task" << row << "to" << pinnedCount;
                    moveFailed = true;
                }
            }
            ++pinnedCount;
        }
    }
    if (moved) {
        m_tasksModel->syncLaunchers();
    }
    snapshotSettledRows();
    m_reconcilingPartition = false;
    if (m_pinnedTaskCount != pinnedCount) {
        m_pinnedTaskCount = pinnedCount;
        Q_EMIT pinnedTaskCountChanged();
    }
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    if (m_performanceDiagnosticsEnabled) {
        const quint64 nanos = static_cast<quint64>(perfTimer.nsecsElapsed());
        ++m_partitionRuns;
        m_partitionNanos += nanos;
        m_partitionMaxNanos = std::max(m_partitionMaxNanos, nanos);
    }
#endif
}

bool DockModel::placeStartedTasksInLauncherSlots()
{
    // Resolve every launcher URL against the launcher list once per pass.
    QList<int> settledPositions;
    settledPositions.reserve(m_settledRows.size());
    for (const SettledRow &settled : std::as_const(m_settledRows)) {
        settledPositions.append(settled.launcherUrl.isValid() ? m_tasksModel->launcherPosition(settled.launcherUrl) : -1);
    }

    // Settled launchers without a task of their own may since have given way
    // to one. In settled order, a replaced predecessor is already back in its
    // slot when a later launcher's task is placed after it.
    QList<qsizetype> vacated;
    for (qsizetype settledIndex = 0; settledIndex < m_settledRows.size(); ++settledIndex) {
        const int position = settledPositions.at(settledIndex);
        if (!m_settledRows.at(settledIndex).isLauncher || position == -1) {
            continue;
        }
        bool hadTask = false;
        for (qsizetype other = 0; other < m_settledRows.size() && !hadTask; ++other) {
            hadTask = !m_settledRows.at(other).isLauncher && settledPositions.at(other) == position;
        }
        if (!hadTask) {
            vacated.append(settledIndex);
        }
    }
    if (vacated.isEmpty()) {
        return false;
    }

    const int count = m_tasksModel->rowCount();
    QList<CurrentRow> rows;
    rows.reserve(count);
    for (int row = 0; row < count; ++row) {
        const QModelIndex index = m_tasksModel->index(row, 0);
        const QUrl url = index.data(TaskManager::AbstractTasksModel::LauncherUrlWithoutIcon).toUrl();
        CurrentRow current;
        current.launcherPosition = url.isValid() ? m_tasksModel->launcherPosition(url) : -1;
        current.isLauncher = index.data(TaskManager::AbstractTasksModel::IsLauncher).toBool();
        current.windowIds = windowIdStrings(index);
        current.appId = index.data(TaskManager::AbstractTasksModel::AppId).toString();
        rows.append(current);
    }

    bool moved = false;
    for (const qsizetype settledIndex : std::as_const(vacated)) {
        const int position = settledPositions.at(settledIndex);
        int taskRow = -1;
        bool launcherVisible = false;
        for (int row = 0; row < count; ++row) {
            if (rows.at(row).launcherPosition != position) {
                continue;
            }
            if (rows.at(row).isLauncher) {
                launcherVisible = true;
            } else if (taskRow < 0) {
                taskRow = row;
            }
        }
        if (taskRow < 0 || launcherVisible) {
            continue;
        }

        // Right after the nearest settled predecessor still in the dock.
        int target = 0;
        for (qsizetype previous = settledIndex - 1; previous >= 0; --previous) {
            const int anchorRow = findRow(rows, m_settledRows.at(previous), settledPositions.at(previous), taskRow);
            if (anchorRow >= 0) {
                target = anchorRow < taskRow ? anchorRow + 1 : anchorRow;
                break;
            }
        }
        if (target == taskRow) {
            continue;
        }
        if (!m_tasksModel->move(taskRow, target)) {
            qCWarning(lcModel) << "Could not move started task" << taskRow << "into its launcher slot" << target;
            continue;
        }
        // Keep the cached rows in model order.
        if (target < taskRow) {
            std::rotate(rows.begin() + target, rows.begin() + taskRow, rows.begin() + taskRow + 1);
        } else {
            std::rotate(rows.begin() + taskRow, rows.begin() + taskRow + 1, rows.begin() + target + 1);
        }
        moved = true;
    }
    return moved;
}

int DockModel::findRow(const QList<CurrentRow> &rows, const SettledRow &settled, int settledLauncherPosition, int excludedRow)
{
    for (int row = 0; row < rows.size(); ++row) {
        if (row == excludedRow) {
            continue;
        }
        const CurrentRow &current = rows.at(row);
        if (settled.launcherUrl.isValid()) {
            if (settledLauncherPosition != -1 && current.launcherPosition == settledLauncherPosition) {
                return row;
            }
        } else if (!settled.windowIds.isEmpty()) {
            if (std::any_of(current.windowIds.cbegin(), current.windowIds.cend(), [&](const QString &id) {
                    return settled.windowIds.contains(id);
                })) {
                return row;
            }
        } else if (!settled.appId.isEmpty() && !current.isLauncher && current.appId == settled.appId) {
            return row;
        }
    }
    return -1;
}

void DockModel::snapshotSettledRows()
{
    const int count = m_tasksModel->rowCount();
    m_settledRows.clear();
    m_settledRows.reserve(count);
    for (int row = 0; row < count; ++row) {
        const QModelIndex index = m_tasksModel->index(row, 0);
        SettledRow settled;
        settled.isLauncher = index.data(TaskManager::AbstractTasksModel::IsLauncher).toBool();
        if (isPinnedTask(*m_tasksModel, index)) {
            settled.launcherUrl = index.data(TaskManager::AbstractTasksModel::LauncherUrlWithoutIcon).toUrl();
        } else {
            settled.windowIds = windowIdStrings(index);
            settled.appId = index.data(TaskManager::AbstractTasksModel::AppId).toString();
        }
        m_settledRows.append(settled);
    }
}

QString DockModel::iconName(int index) const
{
    const QModelIndex idx = m_tasksModel->index(index, 0);
    if (!idx.isValid()) {
        return {};
    }

    const QIcon icon = idx.data(Qt::DecorationRole).value<QIcon>();
    QString name = icon.name();

    // A nameless, non-null DecorationRole is authoritative artwork. Give it
    // an opaque task/content key so it outranks an unrelated AppId fallback,
    // remains stable when rows move, and changes when the artwork changes.
    if (name.isEmpty() && !icon.isNull()) {
        name = rawIconKey(idx, appId(index), icon);
        TaskIconProvider::registerRawIcon(name, icon);
        return name;
    }

    // KWin/LibTaskManager can provide these named placeholders when a window
    // has no resolved decoration. Prefer a resolvable TaskManager/KService
    // AppId, but preserve the usable placeholder when no fallback exists.
    static const QSet<QString> genericPlaceholderIconNames{QStringLiteral("wayland"), QStringLiteral("unknown")};
    if (genericPlaceholderIconNames.contains(name)) {
        const QString app = appId(index);
        if (!app.isEmpty() && !QIcon::fromTheme(app).isNull()) {
            return app;
        }
        return name;
    }

    // AppId is the TaskManager/KService desktop-entry or executable identity,
    // not a promise that the raw Wayland app_id is a theme icon name.
    if (name.isEmpty() || QIcon::fromTheme(name).isNull()) {
        const QString app = appId(index);
        if (!app.isEmpty() && !QIcon::fromTheme(app).isNull()) {
            return app;
        }
    }

    if (name.isEmpty() && diagnosticTaskLoggingEnabled()) {
        // The only path that makes QML clear an icon source. Record why, so a
        // reorder can be compared with a task insertion (DND-ICON-REG-01).
        qCInfo(lcModel).noquote() << iconReorderPrefix()
            << "iconName EMPTY taskIndex=" << index
            << "decorationName=" << icon.name() << "decorationNull=" << icon.isNull()
            << "appId=" << appId(index);
    }
    return name;
}

QString DockModel::iconRevision(int index) const
{
    const QModelIndex idx = m_tasksModel->index(index, 0);
    if (!idx.isValid()) {
        return {};
    }
    const QIcon icon = idx.data(Qt::DecorationRole).value<QIcon>();
    const QString revision = QString::number(static_cast<qulonglong>(icon.cacheKey()), 16);
    if (icon.isNull() && diagnosticTaskLoggingEnabled()) {
        qCInfo(lcModel).noquote() << iconReorderPrefix()
            << "iconRevision NULL taskIndex=" << index << "revision=" << revision
            << "appId=" << appId(index);
    }
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    if (m_performanceDiagnosticsEnabled) {
        QString identity;
        QStringList ids = windowIdStrings(idx);
        std::sort(ids.begin(), ids.end());
        if (!ids.isEmpty()) {
            identity = QStringLiteral("windows:%1").arg(ids.join(QLatin1Char(',')));
        } else {
            const QUrl launcher = idx.data(TaskManager::AbstractTasksModel::LauncherUrlWithoutIcon).toUrl();
            identity = launcher.isValid() ? QStringLiteral("launcher:%1").arg(launcher.toString(QUrl::RemoveQuery))
                                          : QStringLiteral("row:%1").arg(index);
        }
        auto *self = const_cast<DockModel *>(this);
        const auto previous = self->m_lastObservedIconRevisions.constFind(identity);
        if (previous != self->m_lastObservedIconRevisions.cend() && previous.value() != revision) {
            ++self->m_iconRevisionChangesObserved;
        }
        if (previous != self->m_lastObservedIconRevisions.cend()
            || self->m_lastObservedIconRevisions.size() < 1024) {
            self->m_lastObservedIconRevisions.insert(identity, revision);
        }
    }
#endif
    return revision;
}

bool DockModel::chooseFolderStackThemeIcon(const QString &entryId, QObject *transientParent)
{
    KIconDialog dialog(QApplication::activeWindow());
    dialog.setup(KIconLoader::Panel, KIconLoader::Place, false, KIconLoader::SizeLarge);
    dialog.setWindowTitle(i18nc("@title:window", "Choose folder icon"));
    dialog.setWindowModality(Qt::ApplicationModal);

    // A dock is a QQuickWindow rather than a QWidget, so it cannot be passed
    // as KIconDialog's QWidget parent. Set the Wayland transient parent on
    // the native dialog window instead, before KIconDialog starts its modal
    // event loop.
    if (auto *hostWindow = qobject_cast<QWindow *>(transientParent)) {
        dialog.winId();
        if (QWindow *dialogWindow = dialog.windowHandle()) {
            dialogWindow->setTransientParent(hostWindow);
        }
    }

    const QString selected = dialog.openDialog();
    if (selected.isEmpty()) {
        return false;
    }
    return m_dockEntriesModel->setFolderStackIcon(entryId, selected);
}

bool DockModel::chooseBuiltInWidgetIcon(const QString &entryId, QObject *transientParent)
{
    KIconDialog dialog(QApplication::activeWindow());
    dialog.setup(KIconLoader::Panel, KIconLoader::Place, false, KIconLoader::SizeLarge);
    dialog.setWindowTitle(i18nc("@title:window", "Choose Application Launcher icon"));
    dialog.setWindowModality(Qt::ApplicationModal);
    if (auto *hostWindow = qobject_cast<QWindow *>(transientParent)) {
        dialog.winId();
        if (QWindow *dialogWindow = dialog.windowHandle()) {
            dialogWindow->setTransientParent(hostWindow);
        }
    }
    const QString selected = dialog.openDialog();
    return !selected.isEmpty() && m_dockEntriesModel->setBuiltInWidgetIcon(entryId, selected);
}

bool DockModel::chooseFolderStackImage(const QString &entryId)
{
    const QUrl selected = QFileDialog::getOpenFileUrl(nullptr, i18nc("@title:window", "Choose folder image"),
                                                       QUrl::fromLocalFile(QDir::homePath()),
                                                       i18nc("file filter", "Images (*.png *.jpg *.jpeg *.webp *.svg)"));
    if (selected.isEmpty() || !selected.isLocalFile()) {
        return false;
    }
    QImageReader reader(selected.toLocalFile());
    if (!reader.canRead()) {
        return false;
    }
    return m_dockEntriesModel->setFolderStackIcon(entryId, {}, selected);
}

bool DockModel::resetFolderStackIcon(const QString &entryId)
{
    return m_dockEntriesModel->setFolderStackIcon(entryId, {}, {});
}

QString DockModel::chooseDownloadsStackThemeIcon(QObject *transientParent)
{
    KIconDialog dialog(QApplication::activeWindow());
    dialog.setup(KIconLoader::Panel, KIconLoader::Place, false, KIconLoader::SizeLarge);
    dialog.setWindowTitle(i18nc("@title:window", "Choose Downloads icon"));
    dialog.setWindowModality(Qt::ApplicationModal);
    if (auto *hostWindow = qobject_cast<QWindow *>(transientParent)) {
        dialog.winId();
        if (QWindow *dialogWindow = dialog.windowHandle()) {
            dialogWindow->setTransientParent(hostWindow);
        }
    }
    return dialog.openDialog();
}

QUrl DockModel::chooseDownloadsStackImage(QObject *transientParent)
{
    Q_UNUSED(transientParent)
    const QUrl selected = QFileDialog::getOpenFileUrl(nullptr, i18nc("@title:window", "Choose Downloads icon"),
                                                       QUrl::fromLocalFile(QDir::homePath()),
                                                       i18nc("file filter", "Images (*.png *.jpg *.jpeg *.webp *.svg)"));
    if (selected.isEmpty() || !selected.isLocalFile()) {
        return {};
    }
    QImageReader reader(selected.toLocalFile());
    return reader.canRead() ? selected : QUrl{};
}

QUrl DockModel::launcherUrl(int index) const
{
    const QModelIndex idx = m_tasksModel->index(index, 0);
    if (!idx.isValid()) {
        return {};
    }
    return idx.data(TaskManager::AbstractTasksModel::LauncherUrlWithoutIcon).toUrl();
}

bool DockModel::isDesktopFile(const QUrl &url) const
{
    if (url.scheme() == QLatin1String("applications")) {
        return true;
    }
    if (url.isLocalFile() && url.toLocalFile().endsWith(QLatin1String(".desktop"))) {
        return true;
    }
    return false;
}

bool DockModel::isLocalDirectory(const QUrl &url) const
{
    return url.isValid() && url.isLocalFile() && QFileInfo(url.toLocalFile()).isDir();
}

bool DockModel::isPinned(int index) const
{
    return isPinnedTask(*m_tasksModel, m_tasksModel->index(index, 0));
}

QVariantList DockModel::windowIds(int index) const
{
    const QModelIndex idx = m_tasksModel->index(index, 0);
    if (!idx.isValid()) {
        return {};
    }
    return idx.data(TaskManager::AbstractTasksModel::WinIdList).toList();
}

int DockModel::childCount(int index) const
{
    const QModelIndex idx = m_tasksModel->index(index, 0);
    if (!idx.isValid()) {
        return 0;
    }
    return m_tasksModel->rowCount(idx);
}

QModelIndex DockModel::taskModelIndex(int index) const
{
    return m_tasksModel->index(index, 0);
}

void DockModel::publishDelegateGeometry(int index, QObject *delegate)
{
    if (!delegate) {
        return;
    }

    const QModelIndex idx = m_tasksModel->index(index, 0);
    if (!idx.isValid()
        || (!idx.data(TaskManager::AbstractTasksModel::IsWindow).toBool()
            && !idx.data(TaskManager::AbstractTasksModel::IsGroupParent).toBool())) {
        return;
    }

    m_tasksModel->requestPublishDelegateGeometry(idx, QRect{}, delegate);
}

void DockModel::noteDockDelegateCreated()
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    if (m_performanceDiagnosticsEnabled) {
        ++m_delegateCreated;
        ++m_delegateLive;
    }
#endif
}

void DockModel::noteDockDelegateDestroyed()
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    if (m_performanceDiagnosticsEnabled) {
        ++m_delegateDestroyed;
        m_delegateLive = std::max<quint64>(0, m_delegateLive - 1);
    }
#endif
}

QString DockModel::appId(int index) const
{
    const QModelIndex idx = m_tasksModel->index(index, 0);
    if (!idx.isValid()) {
        return {};
    }
    return idx.data(TaskManager::AbstractTasksModel::AppId).toString();
}

int DockModel::virtualDesktopMode() const
{
    return m_virtualDesktopMode;
}

void DockModel::setVirtualDesktopMode(int mode)
{
    if (m_virtualDesktopMode == mode) {
        return;
    }
    m_virtualDesktopMode = mode;
    // Mode 2 (CurrentOnly): use TasksModel built-in filter
    m_tasksModel->setFilterByVirtualDesktop(mode == 2);
    Q_EMIT virtualDesktopModeChanged();
}

QVariant DockModel::currentDesktop() const
{
    return m_virtualDesktopInfo->currentDesktop();
}

bool DockModel::isOnCurrentDesktop(int index) const
{
    const QModelIndex idx = m_tasksModel->index(index, 0);
    if (!idx.isValid()) {
        return true;
    }

    // Launchers (no window) are always considered "on current desktop"
    if (!idx.data(TaskManager::AbstractTasksModel::IsWindow).toBool()) {
        return true;
    }

    // Windows on all desktops are always visible
    if (idx.data(TaskManager::AbstractTasksModel::IsOnAllVirtualDesktops).toBool()) {
        return true;
    }

    // Check if any of the task's desktops match the current desktop
    const QVariant currentDesktop = m_virtualDesktopInfo->currentDesktop();
    const QVariantList desktops = idx.data(TaskManager::AbstractTasksModel::VirtualDesktops).toList();
    return desktops.contains(currentDesktop);
}

} // namespace kdockw
