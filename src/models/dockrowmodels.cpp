// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#include "dockrowmodels.h"

#include <taskmanager/abstracttasksmodel.h>

#include <QUrl>

#include <algorithm>

namespace kdockw
{

DockVisibleRowsModel::DockVisibleRowsModel(DockPresentationModel *source, QObject *parent)
    : QAbstractListModel(parent)
    , m_source(source)
{
    if (!m_source) {
        return;
    }
    connect(m_source, &QAbstractItemModel::dataChanged, this, &DockVisibleRowsModel::sourceDataChanged);
    connect(m_source, &QAbstractItemModel::rowsInserted, this, &DockVisibleRowsModel::sourceRowsChanged);
    connect(m_source, &QAbstractItemModel::rowsRemoved, this, &DockVisibleRowsModel::sourceRowsChanged);
    connect(m_source, &QAbstractItemModel::rowsMoved, this, &DockVisibleRowsModel::sourceRowsChanged);
    connect(m_source, &QAbstractItemModel::layoutChanged, this, &DockVisibleRowsModel::sourceRowsChanged);
    connect(m_source, &QAbstractItemModel::modelReset, this, &DockVisibleRowsModel::sourceReset);
    m_visibleRows = m_source->rowCount();
}

int DockVisibleRowsModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid() || !m_source) {
        return 0;
    }
    return m_visibleRows + (m_overflowActive ? 1 : 0);
}

int DockVisibleRowsModel::count() const
{
    return rowCount();
}

int DockVisibleRowsModel::visibleRowCount() const
{
    return m_visibleRows;
}

bool DockVisibleRowsModel::overflowActive() const
{
    return m_overflowActive;
}

QVariant DockVisibleRowsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.column() != 0 || index.row() < 0 || index.row() >= rowCount()) {
        return {};
    }
    if (index.row() < m_visibleRows) {
        return m_source->data(m_source->index(index.row(), 0), role);
    }

    switch (role) {
    case Qt::DisplayRole:
        return QStringLiteral("More items");
    case DockPresentationModel::TaskIndexRole:
        return -1;
    case DockPresentationModel::EntryIdRole:
        return QStringLiteral("overflow:stack");
    case DockPresentationModel::EntryTypeRole:
        return QStringLiteral("overflowStack");
    case DockPresentationModel::EntryUrlRole:
        return QUrl();
    case DockPresentationModel::IconNameRole:
    case DockPresentationModel::IconUrlRole:
    case DockPresentationModel::WidgetKindRole:
        return QString();
    case DockPresentationModel::PlacementSlotRole:
        return QStringLiteral("end");
    case DockPresentationModel::IsPinnedRole:
        return false;
    case DockPresentationModel::WidgetSizeRole:
        return 0;
    case DockPresentationModel::WidgetVisibleRole:
        return true;
    case DockPresentationModel::IconIsCustomRole:
        return false;
    case TaskManager::AbstractTasksModel::AppId:
    case TaskManager::AbstractTasksModel::LauncherUrl:
    case TaskManager::AbstractTasksModel::LauncherUrlWithoutIcon:
        return role == TaskManager::AbstractTasksModel::AppId ? QVariant(QString()) : QVariant(QUrl());
    case TaskManager::AbstractTasksModel::ChildCount:
        return 0;
    case TaskManager::AbstractTasksModel::IsWindow:
    case TaskManager::AbstractTasksModel::IsGroupParent:
    case TaskManager::AbstractTasksModel::IsActive:
    case TaskManager::AbstractTasksModel::IsMinimized:
    case TaskManager::AbstractTasksModel::IsLauncher:
    case TaskManager::AbstractTasksModel::IsStartup:
    case TaskManager::AbstractTasksModel::IsDemandingAttention:
        return false;
    default:
        return {};
    }
}

QHash<int, QByteArray> DockVisibleRowsModel::roleNames() const
{
    return m_source ? m_source->roleNames() : QHash<int, QByteArray>{};
}

void DockVisibleRowsModel::setVisibleLayout(int visibleRows, bool overflowActive)
{
    if (!m_source) {
        return;
    }
    m_explicitVisibleRows = true;
    const int clampedVisible = std::clamp(visibleRows, 0, m_source->rowCount());
    const bool changed = clampedVisible != m_visibleRows || overflowActive != m_overflowActive;
    if (!changed) {
        return;
    }

    const int previousVisible = m_visibleRows;
    const int oldCount = rowCount();
    const int newCount = clampedVisible + (overflowActive ? 1 : 0);
    if (newCount < oldCount) {
        beginRemoveRows({}, newCount, oldCount - 1);
    } else if (newCount > oldCount) {
        beginInsertRows({}, oldCount, newCount - 1);
    }
    m_visibleRows = clampedVisible;
    m_overflowActive = overflowActive;
    if (newCount < oldCount) {
        endRemoveRows();
    } else if (newCount > oldCount) {
        endInsertRows();
    } else if (newCount > 0) {
        Q_EMIT dataChanged(index(0, 0), index(newCount - 1, 0));
    }
    // The ellipsis moves to a different row when the prefix changes. Notify
    // both the old and new boundary; otherwise a delegate can keep displaying
    // the previous real row (or the ellipsis) at the same index.
    const int boundaries[] = {previousVisible, clampedVisible};
    for (const int boundary : boundaries) {
        if (boundary >= 0 && boundary < newCount) {
            Q_EMIT dataChanged(index(boundary, 0), index(boundary, 0));
        }
    }
    Q_EMIT countChanged();
}

void DockVisibleRowsModel::sourceDataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight,
                                             const QList<int> &roles)
{
    if (!m_source || !topLeft.isValid() || m_visibleRows <= 0) {
        return;
    }
    const int first = std::clamp(topLeft.row(), 0, m_visibleRows - 1);
    const int last = std::clamp(bottomRight.row(), first, m_visibleRows - 1);
    Q_EMIT dataChanged(index(first, 0), index(last, 0), roles);
}

void DockVisibleRowsModel::sourceRowsChanged()
{
    refreshBounds();
}

void DockVisibleRowsModel::sourceReset()
{
    beginResetModel();
    if (m_source) {
        m_visibleRows = m_explicitVisibleRows
            ? std::clamp(m_visibleRows, 0, m_source->rowCount())
            : m_source->rowCount();
    }
    endResetModel();
    Q_EMIT countChanged();
}

void DockVisibleRowsModel::refreshBounds()
{
    if (!m_source) {
        return;
    }
    const int oldCount = rowCount();
    const int newVisibleRows = m_explicitVisibleRows
        ? std::clamp(m_visibleRows, 0, m_source->rowCount())
        : m_source->rowCount();
    const int newCount = newVisibleRows + (m_overflowActive ? 1 : 0);
    if (newCount < oldCount) {
        beginRemoveRows({}, newCount, oldCount - 1);
    } else if (newCount > oldCount) {
        beginInsertRows({}, oldCount, newCount - 1);
    }
    m_visibleRows = newVisibleRows;
    if (newCount < oldCount) {
        endRemoveRows();
    } else if (newCount > oldCount) {
        endInsertRows();
    }
    // The visible rows are a prefix of the source. A source insertion or
    // removal shifts every visible row after the change even though this
    // proxy only adjusts its row count. Notify the remaining rows as well;
    // otherwise delegates keep the previous row's identity and icon.
    if (newCount > 0) {
        Q_EMIT dataChanged(index(0, 0), index(newCount - 1, 0));
    }
    if (newCount != oldCount) {
        Q_EMIT countChanged();
    }
}

DockOverflowRowsModel::DockOverflowRowsModel(DockPresentationModel *source, QObject *parent)
    : QAbstractListModel(parent)
    , m_source(source)
{
    if (!m_source) {
        return;
    }
    connect(m_source, &QAbstractItemModel::rowsInserted, this, &DockOverflowRowsModel::sourceRowsChanged);
    connect(m_source, &QAbstractItemModel::rowsRemoved, this, &DockOverflowRowsModel::sourceRowsChanged);
    connect(m_source, &QAbstractItemModel::rowsMoved, this, &DockOverflowRowsModel::sourceRowsChanged);
    connect(m_source, &QAbstractItemModel::layoutChanged, this, &DockOverflowRowsModel::sourceRowsChanged);
    connect(m_source, &QAbstractItemModel::modelReset, this, &DockOverflowRowsModel::sourceRowsChanged);
    connect(m_source, &QAbstractItemModel::dataChanged, this, &DockOverflowRowsModel::sourceDataChanged);
    m_firstSourceRow = m_source->rowCount();
    rebuild();
}

int DockOverflowRowsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_sourceRows.size();
}

int DockOverflowRowsModel::count() const
{
    return rowCount();
}

int DockOverflowRowsModel::revision() const
{
    return m_revision;
}

QVariant DockOverflowRowsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.column() != 0 || index.row() < 0 || index.row() >= m_sourceRows.size()) {
        return {};
    }
    return m_source->data(m_source->index(m_sourceRows.at(index.row()), 0), role);
}

QHash<int, QByteArray> DockOverflowRowsModel::roleNames() const
{
    return m_source ? m_source->roleNames() : QHash<int, QByteArray>{};
}

QVariantMap DockOverflowRowsModel::rowData(int row) const
{
    if (row < 0 || row >= m_sourceRows.size() || !m_source) {
        return {};
    }
    const int sourceRow = m_sourceRows.at(row);
    const QModelIndex sourceIndex = m_source->index(sourceRow, 0);
    const auto value = [this, &sourceIndex](int role) {
        return m_source->data(sourceIndex, role);
    };
    const auto stringValue = [&value](int role) {
        return value(role).toString();
    };

    return {
        {QStringLiteral("sourceRow"), sourceRow},
        {QStringLiteral("taskIndex"), value(DockPresentationModel::TaskIndexRole)},
        {QStringLiteral("entryId"), stringValue(DockPresentationModel::EntryIdRole)},
        {QStringLiteral("entryType"), stringValue(DockPresentationModel::EntryTypeRole)},
        {QStringLiteral("entryUrl"), value(DockPresentationModel::EntryUrlRole)},
        {QStringLiteral("display"), stringValue(Qt::DisplayRole)},
        {QStringLiteral("iconName"), stringValue(DockPresentationModel::IconNameRole)},
        {QStringLiteral("iconUrl"), value(DockPresentationModel::IconUrlRole)},
        {QStringLiteral("widgetKind"), stringValue(DockPresentationModel::WidgetKindRole)},
        {QStringLiteral("isPinned"), value(DockPresentationModel::IsPinnedRole)},
        {QStringLiteral("appId"), stringValue(TaskManager::AbstractTasksModel::AppId)},
        {QStringLiteral("launcherUrl"), value(TaskManager::AbstractTasksModel::LauncherUrlWithoutIcon)},
        {QStringLiteral("isWindow"), value(TaskManager::AbstractTasksModel::IsWindow)},
        {QStringLiteral("isGroupParent"), value(TaskManager::AbstractTasksModel::IsGroupParent)},
        {QStringLiteral("childCount"), value(TaskManager::AbstractTasksModel::ChildCount)},
        {QStringLiteral("isActive"), value(TaskManager::AbstractTasksModel::IsActive)},
        {QStringLiteral("isMinimized"), value(TaskManager::AbstractTasksModel::IsMinimized)},
    };
}

void DockOverflowRowsModel::setFirstRow(int firstRow)
{
    m_explicitFirstRow = true;
    const int clamped = std::clamp(firstRow, 0, m_source ? m_source->rowCount() : 0);
    if (clamped == m_firstSourceRow) {
        return;
    }
    m_firstSourceRow = clamped;
    rebuild();
}

void DockOverflowRowsModel::sourceRowsChanged()
{
    if (!m_source) {
        return;
    }
    if (!m_explicitFirstRow) {
        m_firstSourceRow = m_source->rowCount();
    } else {
        m_firstSourceRow = std::clamp(m_firstSourceRow, 0, m_source->rowCount());
    }
    rebuild();
}

bool DockOverflowRowsModel::representsRow(int sourceRow) const
{
    if (!m_source || sourceRow < 0 || sourceRow >= m_source->rowCount()) {
        return false;
    }
    const QModelIndex index = m_source->index(sourceRow, 0);
    const QString entryType = m_source->data(index, DockPresentationModel::EntryTypeRole).toString();
    if (entryType == QLatin1String("task") || entryType == QLatin1String("folderStack")) {
        return true;
    }
    if (entryType != QLatin1String("builtInWidget")) {
        return false;
    }
    const QString widgetKind = m_source->data(index, DockPresentationModel::WidgetKindRole).toString();
    return widgetKind == QLatin1String("applicationLauncher")
        || widgetKind == QLatin1String("mediaPlayer")
        || widgetKind == QLatin1String("trash");
}

void DockOverflowRowsModel::rebuild()
{
    beginResetModel();
    m_sourceRows.clear();
    if (m_source) {
        for (int row = m_firstSourceRow; row < m_source->rowCount(); ++row) {
            if (representsRow(row)) {
                m_sourceRows.push_back(row);
            }
        }
    }
    endResetModel();
    ++m_revision;
    Q_EMIT countChanged();
    Q_EMIT revisionChanged();
}

void DockOverflowRowsModel::sourceDataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight,
                                              const QList<int> &roles)
{
    if (!m_source) {
        return;
    }
    const bool structuralRole = roles.contains(DockPresentationModel::EntryTypeRole)
        || roles.contains(DockPresentationModel::WidgetKindRole)
        || roles.contains(DockPresentationModel::WidgetVisibleRole);
    if (structuralRole) {
        rebuild();
        return;
    }
    for (int row = 0; row < m_sourceRows.size(); ++row) {
        const int sourceRow = m_sourceRows.at(row);
        if (sourceRow >= topLeft.row() && sourceRow <= bottomRight.row()) {
            Q_EMIT dataChanged(index(row, 0), index(row, 0), roles);
        }
    }
    ++m_revision;
    Q_EMIT revisionChanged();
}

} // namespace kdockw
