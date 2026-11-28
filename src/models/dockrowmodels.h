// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#pragma once

#include "dockpresentationmodel.h"

#include <QAbstractListModel>
#include <QVector>

namespace kdockw
{

/**
 * The visible dock rows plus the virtual Overflow Stack row.
 *
 * The first visibleRowCount() source rows are exposed unchanged. When overflow
 * is active, one synthetic "overflowStack" row follows them. Keeping this as a
 * prefix view means QML delegate indices still address the same source rows;
 * the full presentation model remains the only owner of task identity.
 */
class DockVisibleRowsModel final : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    explicit DockVisibleRowsModel(DockPresentationModel *source, QObject *parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;
    [[nodiscard]] int count() const;

    [[nodiscard]] int visibleRowCount() const;
    [[nodiscard]] bool overflowActive() const;
    void setVisibleLayout(int visibleRows, bool overflowActive);

Q_SIGNALS:
    void countChanged();

private:
    void sourceDataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight, const QList<int> &roles);
    void sourceRowsChanged();
    void sourceReset();
    void refreshBounds();

    DockPresentationModel *m_source = nullptr;
    int m_visibleRows = 0;
    bool m_overflowActive = false;
    bool m_explicitVisibleRows = false;
};

/**
 * The hidden suffix exposed to the Overflow Stack popup.
 *
 * Spacers and separators are layout decoration and are skipped; tasks, Folder
 * Stacks, the Launcher, the media widget and Trash remain addressable by their
 * real task/entry identities.
 */
class DockOverflowRowsModel final : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)

public:
    explicit DockOverflowRowsModel(DockPresentationModel *source, QObject *parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;
    [[nodiscard]] int count() const;
    [[nodiscard]] int revision() const;

    Q_INVOKABLE QVariantMap rowData(int row) const;
    void setFirstRow(int firstRow);

Q_SIGNALS:
    void countChanged();
    void revisionChanged();

private:
    void rebuild();
    void sourceRowsChanged();
    void sourceDataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight, const QList<int> &roles);
    [[nodiscard]] bool representsRow(int sourceRow) const;

    DockPresentationModel *m_source = nullptr;
    QVector<int> m_sourceRows;
    int m_firstSourceRow = 0;
    int m_revision = 0;
    bool m_explicitFirstRow = false;
};

} // namespace kdockw
