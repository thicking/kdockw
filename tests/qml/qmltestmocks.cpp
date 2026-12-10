// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#include "qmltestmocks.h"

#include "utils/zoomlayoutvariant.h"

#include <QMetaEnum>
#include <QQmlEngine>

#include <algorithm>

namespace KDockWQmlTest
{

MockPipeWireTracker *MockPipeWireTracker::instance()
{
    static MockPipeWireTracker tracker;
    return &tracker;
}

void MockPipeWireTracker::sourceCreated()
{
    ++m_activeCount;
    Q_EMIT activeCountChanged();
}

void MockPipeWireTracker::sourceDestroyed()
{
    --m_activeCount;
    Q_EMIT activeCountChanged();
}

MockPipeWireSourceItem::MockPipeWireSourceItem(QQuickItem *parent)
    : QQuickItem(parent)
{
    MockPipeWireTracker::instance()->sourceCreated();
}

MockPipeWireSourceItem::~MockPipeWireSourceItem()
{
    MockPipeWireTracker::instance()->sourceDestroyed();
}

MockTasksModel::MockTasksModel(QObject *parent)
    : QStandardItemModel(parent)
{
    m_roleNames.insert(Qt::DisplayRole, QByteArrayLiteral("display"));
    m_roleNames.insert(Qt::DecorationRole, QByteArrayLiteral("decoration"));
    const QMetaEnum roles = QMetaEnum::fromType<MockAbstractTasksModel::AdditionalRoles>();
    for (int i = 0; i < roles.keyCount(); ++i) {
        m_roleNames.insert(roles.value(i), QByteArray(roles.key(i)));
    }
    m_roleNames.insert(MockAbstractTasksModel::IconNameForDockItem, QByteArrayLiteral("iconName"));
    m_roleNames.insert(MockAbstractTasksModel::IconIsCustom, QByteArrayLiteral("iconIsCustom"));
    m_roleNames.insert(MockAbstractTasksModel::TaskIndex, QByteArrayLiteral("taskIndex"));
    m_roleNames.insert(MockAbstractTasksModel::EntryId, QByteArrayLiteral("entryId"));
    m_roleNames.insert(MockAbstractTasksModel::EntryType, QByteArrayLiteral("entryType"));
    m_roleNames.insert(MockAbstractTasksModel::EntryUrl, QByteArrayLiteral("entryUrl"));
    m_roleNames.insert(MockAbstractTasksModel::WidgetKind, QByteArrayLiteral("widgetKind"));
    m_roleNames.insert(MockAbstractTasksModel::PlacementSlot, QByteArrayLiteral("placementSlot"));
    m_roleNames.insert(MockAbstractTasksModel::WidgetSize, QByteArrayLiteral("widgetSize"));
    m_roleNames.insert(MockAbstractTasksModel::WidgetVisible, QByteArrayLiteral("widgetVisible"));
    m_roleNames.insert(MockAbstractTasksModel::IsPinned, QByteArrayLiteral("isPinned"));
    connect(this, &QAbstractItemModel::rowsInserted, this, &MockTasksModel::countChanged);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &MockTasksModel::countChanged);
}

QHash<int, QByteArray> MockTasksModel::roleNames() const
{
    return m_roleNames;
}

int MockTasksModel::count() const
{
    return rowCount();
}

int MockTasksModel::mediaPlayerDisplayMode() const
{
    return m_mediaPlayerDisplayMode;
}

void MockTasksModel::setMediaPlayerDisplayMode(int mode)
{
    const int bounded = std::clamp(mode, 0, 2);
    if (m_mediaPlayerDisplayMode == bounded) {
        return;
    }
    m_mediaPlayerDisplayMode = bounded;
    Q_EMIT mediaPlayerDisplayModeChanged();
}

int MockTasksModel::activateRequests() const
{
    return m_activateRequests;
}

int MockTasksModel::closeRequests() const
{
    return m_closeRequests;
}

int MockTasksModel::lastRequestRow() const
{
    return m_lastRequestRow;
}

int MockTasksModel::lastRequestChild() const
{
    return m_lastRequestChild;
}

int MockTasksModel::roleForName(const QString &name) const
{
    const QByteArray key = name.toUtf8();
    for (auto it = m_roleNames.cbegin(); it != m_roleNames.cend(); ++it) {
        if (it.value() == key) {
            return it.key();
        }
    }
    qWarning("MockTasksModel: unknown role name '%s'", key.constData());
    return -1;
}

void MockTasksModel::applyRoles(QStandardItem *item, const QVariantMap &roles) const
{
    for (auto it = roles.cbegin(); it != roles.cend(); ++it) {
        const int role = roleForName(it.key());
        if (role >= 0) {
            item->setData(it.value(), role);
        }
    }
}

int MockTasksModel::addTask(const QVariantMap &roles)
{
    auto *item = new QStandardItem;
    QVariantMap effectiveRoles = roles;
    if (!effectiveRoles.contains(QStringLiteral("entryId"))) {
        // Production presentation rows expose a stable entryId role even when
        // tests only provide the backing TaskManager AppId/launcher URL. Keep
        // the mock's row role consistent with entryIdForDockIndex().
        QString entryId = roles.value(QStringLiteral("AppId")).toString();
        if (entryId.isEmpty()) {
            entryId = roles.value(QStringLiteral("LauncherUrlWithoutIcon")).toString();
        }
        if (!entryId.isEmpty()) {
            effectiveRoles.insert(QStringLiteral("entryId"), entryId);
        }
    }
    applyRoles(item, effectiveRoles);
    appendRow(item);
    return item->row();
}

int MockTasksModel::addChildTask(int parentRow, const QVariantMap &roles)
{
    QStandardItem *parentItem = item(parentRow);
    if (!parentItem) {
        qWarning("MockTasksModel: addChildTask on missing row %d", parentRow);
        return -1;
    }
    auto *child = new QStandardItem;
    applyRoles(child, roles);
    parentItem->appendRow(child);
    setData(index(parentRow, 0), parentItem->rowCount(), MockAbstractTasksModel::ChildCount);
    return child->row();
}

void MockTasksModel::removeChildTask(int parentRow, int childRow)
{
    QStandardItem *parentItem = item(parentRow);
    if (!parentItem) {
        qWarning("MockTasksModel: removeChildTask on missing row %d", parentRow);
        return;
    }
    parentItem->removeRow(childRow);
    setData(index(parentRow, 0), parentItem->rowCount(), MockAbstractTasksModel::ChildCount);
}

void MockTasksModel::setTaskData(int row, const QString &roleName, const QVariant &value)
{
    const int role = roleForName(roleName);
    if (role >= 0) {
        setData(index(row, 0), value, role);
    }
}

void MockTasksModel::setChildTaskData(int parentRow, int childRow, const QString &roleName, const QVariant &value)
{
    const int role = roleForName(roleName);
    if (role >= 0) {
        const QModelIndex childIndex = index(childRow, 0, index(parentRow, 0));
        if (childIndex.isValid()) {
            setData(childIndex, value, role);
        }
    }
}

void MockTasksModel::removeTask(int row)
{
    removeRow(row);
}

void MockTasksModel::reset()
{
    removeRows(0, rowCount());
    m_activateRequests = 0;
    m_closeRequests = 0;
    m_lastRequestRow = -1;
    m_lastRequestChild = -1;
    Q_EMIT requestsChanged();
}

int MockTasksModel::taskIndexForDockIndex(int dockIndex) const
{
    if (dockIndex < 0 || dockIndex >= rowCount()) {
        return -1;
    }
    const QModelIndex idx = index(dockIndex, 0);
    if (idx.data(MockAbstractTasksModel::EntryType).toString() == QStringLiteral("folderStack")) {
        return -1;
    }
    const QVariant explicitIndex = idx.data(MockAbstractTasksModel::TaskIndex);
    return explicitIndex.isValid() ? explicitIndex.toInt() : dockIndex;
}

int MockTasksModel::dockIndexForTaskIndex(int taskIndex) const
{
    for (int row = 0; row < rowCount(); ++row) {
        if (taskIndexForDockIndex(row) == taskIndex) {
            return row;
        }
    }
    return -1;
}

int MockTasksModel::dockIndexForEntryId(const QString &entryId) const
{
    for (int row = 0; row < rowCount(); ++row) {
        if (entryIdForDockIndex(row) == entryId) {
            return row;
        }
    }
    return -1;
}

QString MockTasksModel::entryIdForDockIndex(int dockIndex) const
{
    if (dockIndex < 0 || dockIndex >= rowCount()) {
        return {};
    }
    const QModelIndex idx = index(dockIndex, 0);
    const QString explicitId = idx.data(MockAbstractTasksModel::EntryId).toString();
    if (!explicitId.isEmpty()) {
        return explicitId;
    }
    const QUrl launcherUrl = idx.data(MockAbstractTasksModel::LauncherUrlWithoutIcon).toUrl();
    if (launcherUrl.isValid()) {
        return launcherUrl.toString();
    }
    return idx.data(MockAbstractTasksModel::AppId).toString();
}

QString MockTasksModel::placementSlotForDockIndex(int dockIndex) const
{
    if (dockIndex < 0 || dockIndex >= rowCount()) {
        return {};
    }
    const QModelIndex idx = index(dockIndex, 0);
    const auto names = roleNames();
    for (auto it = names.cbegin(); it != names.cend(); ++it) {
        if (it.value() == QByteArrayLiteral("placementSlot")) {
            const QString slot = idx.data(it.key()).toString();
            return slot.isEmpty() ? QStringLiteral("center") : slot;
        }
    }
    return QStringLiteral("center");
}

bool MockTasksModel::isPinnedDockIndex(int dockIndex) const
{
    if (dockIndex < 0 || dockIndex >= rowCount()) {
        return false;
    }
    const QModelIndex idx = index(dockIndex, 0);
    const QVariant explicitPinned = idx.data(MockAbstractTasksModel::IsPinned);
    return explicitPinned.isValid() ? explicitPinned.toBool() : idx.data(MockAbstractTasksModel::IsLauncher).toBool();
}

QVariantList MockTasksModel::zoomLayoutSpecs(qreal iconSize) const
{
    QVariantList specs;
    for (int row = 0; row < rowCount(); ++row) {
        const QString type = get(row, QStringLiteral("entryType")).toString();
        const QString kind = get(row, QStringLiteral("widgetKind")).toString();
        const bool widget = type == QLatin1String("builtInWidget");
        const int widgetSize = get(row, QStringLiteral("widgetSize")).toInt();
        const bool media = widget && kind == QLatin1String("mediaPlayer");
        const bool mediaExpanded = media && m_mediaPlayerDisplayMode == 2;
        const bool mediaControls = media && m_mediaPlayerDisplayMode == 1;
        const bool sizedWidget = widget && widgetSize > 0;
        const bool usesIconExtent = !sizedWidget && !mediaExpanded && !mediaControls;
        const qreal size = mediaExpanded ? 200.0
            : mediaControls ? std::max(96.0, iconSize)
            : sizedWidget ? std::max(4, widgetSize) : std::max(1.0, iconSize);
        const bool mediaCanMagnify = media && m_mediaPlayerDisplayMode == 0;
        const bool launcherCanMagnify = kind == QLatin1String("applicationLauncher");
        specs.append(QVariantMap{{QStringLiteral("size"), size},
                                 {QStringLiteral("scalesWithIcon"), usesIconExtent},
                                 {QStringLiteral("canMagnify"), !widget || launcherCanMagnify || mediaCanMagnify}});
    }
    return specs;
}

bool MockTasksModel::moveByEntryId(const QString &entryId, const QString &targetEntryId)
{
    int from = -1;
    int to = -1;
    for (int row = 0; row < rowCount(); ++row) {
        const QString currentId = entryIdForDockIndex(row);
        if (currentId == entryId) from = row;
        if (currentId == targetEntryId) to = row;
    }
    if (from < 0 || to < 0 || from == to) {
        return false;
    }
    QList<QStandardItem *> moved = takeRow(from);
    insertRow(to, moved);
    return true;
}

QVariant MockTasksModel::get(int row, const QString &roleName) const
{
    const int role = roleForName(roleName);
    return role >= 0 ? data(index(row, 0), role) : QVariant();
}

QModelIndex MockTasksModel::makeModelIndex(int row, int childRow) const
{
    const QModelIndex parentIndex = index(row, 0);
    return childRow < 0 ? parentIndex : index(childRow, 0, parentIndex);
}

void MockTasksModel::recordRequest(const QModelIndex &index)
{
    if (index.parent().isValid()) {
        m_lastRequestRow = index.parent().row();
        m_lastRequestChild = index.row();
    } else {
        m_lastRequestRow = index.row();
        m_lastRequestChild = -1;
    }
}

void MockTasksModel::requestActivate(const QModelIndex &index)
{
    ++m_activateRequests;
    recordRequest(index);
    Q_EMIT requestsChanged();
}

bool MockTasksModel::requestActivateByUuid(const QString &windowUuid)
{
    if (windowUuid.isEmpty()) {
        return false;
    }
    const int winIdListRole = roleForName(QStringLiteral("WinIdList"));
    const auto matches = [this, &windowUuid, winIdListRole](const QModelIndex &index) {
        if (!index.isValid() || !index.data(MockAbstractTasksModel::IsWindow).toBool()) {
            return false;
        }
        const QVariantList ids = index.data(winIdListRole).toList();
        return std::any_of(ids.cbegin(), ids.cend(), [&windowUuid](const QVariant &id) {
            return id.toString() == windowUuid;
        });
    };

    for (int row = 0; row < rowCount(); ++row) {
        const QModelIndex parentIndex = index(row, 0);
        if (rowCount(parentIndex) == 0) {
            if (matches(parentIndex)) {
                requestActivate(parentIndex);
                return true;
            }
            continue;
        }
        for (int child = 0; child < rowCount(parentIndex); ++child) {
            const QModelIndex childIndex = makeModelIndex(row, child);
            if (matches(childIndex)) {
                requestActivate(childIndex);
                return true;
            }
        }
    }
    return false;
}

void MockTasksModel::requestClose(const QModelIndex &index)
{
    ++m_closeRequests;
    recordRequest(index);
    Q_EMIT requestsChanged();
}

void MockScreencastingRequest::setUuid(const QString &uuid)
{
    if (m_uuid != uuid) {
        m_uuid = uuid;
        Q_EMIT uuidChanged();
    }
}

QVariantMap ZoomLayoutEngine::zoomLayout(int count,
                                         qreal restStart,
                                         qreal iconSize,
                                         qreal spacing,
                                         int boundary,
                                         qreal boundaryGap,
                                         qreal restBackgroundStart,
                                         qreal restBackgroundEnd,
                                         qreal maxZoomFactor,
                                         int style,
                                         bool active,
                                         qreal cursor,
                                         qreal minEdge,
                                         qreal maxEdge) const
{
    // The production conversion, as DockView::zoomLayout uses it.
    return kdockw::zoomLayoutVariant(count,
                                    restStart,
                                    iconSize,
                                    spacing,
                                    boundary,
                                    boundaryGap,
                                    restBackgroundStart,
                                    restBackgroundEnd,
                                    maxZoomFactor,
                                    style,
                                    active,
                                    cursor,
                                    minEdge,
                                    maxEdge);
}

QVariantMap ZoomLayoutEngine::zoomLayoutForItems(const QVariantList &specs,
                                                  qreal restStart,
                                                  qreal spacing,
                                                  int boundary,
                                                  qreal boundaryGap,
                                                  qreal restBackgroundStart,
                                                  qreal restBackgroundEnd,
                                                  qreal maxZoomFactor,
                                                  int style,
                                                  bool active,
                                                  qreal cursor,
                                                  qreal minEdge,
                                                  qreal maxEdge) const
{
    return kdockw::zoomLayoutItemsVariant(specs, restStart, spacing, boundary, boundaryGap,
                                          restBackgroundStart, restBackgroundEnd, maxZoomFactor,
                                          style, active, cursor, minEdge, maxEdge);
}

void registerMockTypes()
{
    // The mocks/ import path carries a type-less qmldir for these URIs, which
    // shadows the real (installed) plugins so only these registrations are used.
    qmlRegisterUncreatableType<MockAbstractTasksModel>("org.kde.taskmanager", 0, 1, "AbstractTasksModel", QStringLiteral("Role enum holder"));
    qmlRegisterType<MockScreencastingRequest>("org.kde.taskmanager", 0, 1, "ScreencastingRequest");
    qmlRegisterType<MockPipeWireSourceItem>("org.kde.pipewire", 0, 1, "PipeWireSourceItem");
    qmlRegisterType<MockClippedPipeWireSourceItem>("com.thicking.kdockw", 1, 0, "ClippedPipeWireSourceItem");
    qmlRegisterType<MockPlasmaFavoritesReader>("com.thicking.kdockw", 1, 0, "PlasmaFavoritesReader");
    qmlRegisterSingletonType<MockPipeWireTracker>("kdockw.test", 1, 0, "PipeWireTracker", [](QQmlEngine *, QJSEngine *) -> QObject * {
        auto *tracker = MockPipeWireTracker::instance();
        QQmlEngine::setObjectOwnership(tracker, QQmlEngine::CppOwnership);
        return tracker;
    });
    qmlRegisterType<MockTasksModel>("kdockw.test", 1, 0, "MockTasksModel");
    qmlRegisterType<MockFolderStackModel>("com.thicking.kdockw", 1, 0, "FolderStackModel");
    qmlRegisterSingletonType<ZoomLayoutEngine>("kdockw.test", 1, 0, "ZoomLayoutEngine", [](QQmlEngine *, QJSEngine *) -> QObject * {
        return new ZoomLayoutEngine;
    });
}

} // namespace KDockWQmlTest
