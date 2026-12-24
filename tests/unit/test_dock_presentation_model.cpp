// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#include "models/dockpresentationmodel.h"
#include "models/dockrowmodels.h"

#include <taskmanager/abstracttasksmodel.h>

#include <QFileInfo>
#include <QCryptographicHash>
#include <QCoreApplication>
#include <QLoggingCategory>
#include <QStandardItemModel>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QFile>
#include <QSignalBlocker>
#include <QSet>
#include <QTest>

#include <memory>

#include <catch2/catch_test_macros.hpp>

namespace
{
QStringList capturedQtMessages;

void captureQtMessage(QtMsgType, const QMessageLogContext &, const QString &message)
{
    capturedQtMessages.append(message);
}

int appendTask(QStandardItemModel &model, const QString &name, const QUrl &launcherUrl)
{
    auto *item = new QStandardItem(name);
    item->setData(launcherUrl, TaskManager::AbstractTasksModel::LauncherUrlWithoutIcon);
    item->setData(name.toLower(), TaskManager::AbstractTasksModel::AppId);
    item->setData(QStringList{name + QStringLiteral("-window")}, TaskManager::AbstractTasksModel::WinIdList);
    model.appendRow(item);
    return model.rowCount() - 1;
}

// Minimal TasksModel stand-in that moves rows through a single
// beginMoveRows()/endMoveRows() pair, like TasksModel::move(). Using
// takeRow()/insertRow() instead would emit rowsRemoved/rowsInserted and
// take the presentation model's remove/insert path, hiding the rowsMoved
// window this regression test guards.
class MovableTasksModel : public QAbstractListModel
{
public:
    struct Task {
        QString name;
        QString appId;
        QUrl launcherUrl;
        QStringList windowIds;
        bool isLauncher = false;
    };

    void appendTask(const Task &task)
    {
        beginInsertRows(QModelIndex{}, rowCount(), rowCount());
        m_tasks.append(task);
        endInsertRows();
    }

    void insertTaskAt(int row, const Task &task)
    {
        beginInsertRows(QModelIndex{}, row, row);
        m_tasks.insert(row, task);
        endInsertRows();
    }

    void removeTaskAt(int row)
    {
        beginRemoveRows(QModelIndex{}, row, row);
        m_tasks.removeAt(row);
        endRemoveRows();
    }

    bool moveRowTo(int sourceRow, int destChild)
    {
        if (!beginMoveRows(QModelIndex{}, sourceRow, sourceRow, QModelIndex{}, destChild)) {
            return false;
        }
        m_tasks.move(sourceRow, destChild);
        endMoveRows();
        return true;
    }

    bool moveRow(int sourceRow, int newRow)
    {
        if (sourceRow == newRow || sourceRow < 0 || sourceRow >= m_tasks.size()
            || newRow < 0 || newRow >= m_tasks.size()) {
            return false;
        }
        const int destinationChild = newRow > sourceRow ? newRow + 1 : newRow;
        if (!beginMoveRows(QModelIndex{}, sourceRow, sourceRow, QModelIndex{}, destinationChild)) {
            return false;
        }
        m_tasks.move(sourceRow, newRow);
        endMoveRows();
        return true;
    }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : m_tasks.size();
    }

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override
    {
        if (!index.isValid() || index.column() != 0 || index.row() < 0 || index.row() >= m_tasks.size()) {
            return {};
        }
        const Task &task = m_tasks.at(index.row());
        using Role = TaskManager::AbstractTasksModel;
        switch (role) {
        case Qt::DisplayRole:
            return task.name;
        case Role::AppId:
            return task.appId;
        case Role::LauncherUrl:
        case Role::LauncherUrlWithoutIcon:
            return task.launcherUrl;
        case Role::WinIdList: {
            QVariantList ids;
            for (const QString &id : task.windowIds) {
                ids.append(id);
            }
            return ids;
        }
        case Role::IsLauncher:
            return task.isLauncher;
        case Role::IsWindow:
            return !task.isLauncher;
        case Role::IsGroupParent:
        case Role::IsActive:
        case Role::IsMinimized:
        case Role::IsDemandingAttention:
        case Role::IsStartup:
            return false;
        case Role::ChildCount:
            return 0;
        default:
            return {};
        }
    }

    QHash<int, QByteArray> roleNames() const override
    {
        using Role = TaskManager::AbstractTasksModel;
        return {
            {Qt::DisplayRole, "display"}, {Qt::DecorationRole, "decoration"},
            {Role::AppId, "appId"}, {Role::LauncherUrl, "launcherUrl"},
            {Role::LauncherUrlWithoutIcon, "launcherUrlWithoutIcon"},
            {Role::WinIdList, "winIdList"}, {Role::IsLauncher, "isLauncher"},
            {Role::IsWindow, "isWindow"}, {Role::IsGroupParent, "isGroupParent"},
            {Role::ChildCount, "childCount"}, {Role::IsActive, "isActive"},
            {Role::IsMinimized, "isMinimized"}, {Role::IsDemandingAttention, "isDemandingAttention"},
            {Role::IsStartup, "isStartup"}, {Role::AppName, "appName"},
        };
    }

    const QList<Task> &tasks() const { return m_tasks; }

private:
    QList<Task> m_tasks;
};

std::unique_ptr<QStandardItem> makeTask(const QString &name, const QUrl &launcherUrl, const QStringList &windows = {})
{
    auto item = std::make_unique<QStandardItem>(name);
    item->setData(launcherUrl, TaskManager::AbstractTasksModel::LauncherUrlWithoutIcon);
    item->setData(name.toLower(), TaskManager::AbstractTasksModel::AppId);
    item->setData(windows.isEmpty() ? QStringList{name + QStringLiteral("-window")} : windows,
                  TaskManager::AbstractTasksModel::WinIdList);
    return item;
}
}

TEST_CASE("Dock presentation forwards one task notification without entering an update loop",
          "[dock-presentation][dock-widgets][stability]")
{
    const QUrl launcherUrl(QStringLiteral("applications:org.example.Editor"));
    QStandardItemModel tasks;
    const int taskRow = appendTask(tasks, QStringLiteral("Editor"), launcherUrl);
    kdockw::DockEntriesModel entries;
    entries.setEntries({kdockw::DockEntry::task(launcherUrl)});
    kdockw::DockPresentationModel presentation(&tasks, &entries);
    QTRY_COMPARE_WITH_TIMEOUT(presentation.rowCount(), 1, 2000);
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();

    QSignalSpy changed(&presentation, &QAbstractItemModel::dataChanged);
    tasks.item(taskRow)->setText(QStringLiteral("Editor — document"));
    CHECK(changed.count() == 1);

    // Drain queued rebuild work and ensure it settles rather than feeding a
    // new task-model notification back into the presentation model.
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();
    CHECK(changed.count() == 1);
    CHECK(presentation.data(presentation.index(0, 0), Qt::DisplayRole).toString()
          == QStringLiteral("Editor — document"));
}

TEST_CASE("DecorationRole stays narrow while diagnostic traces record icon updates",
          "[dock-presentation][taskmanager-regression]")
{
    const QUrl launcherUrl(QStringLiteral("applications:org.example.Editor"));
    QStandardItemModel tasks;
    const int taskRow = appendTask(tasks, QStringLiteral("Editor"), launcherUrl);
    kdockw::DockEntriesModel entries;
    entries.setEntries({kdockw::DockEntry::task(launcherUrl)});
    kdockw::DockPresentationModel presentation(&tasks, &entries, nullptr, true);
    QTRY_COMPARE_WITH_TIMEOUT(presentation.rowCount(), 1, 2000);

    QSignalSpy changed(&presentation, &QAbstractItemModel::dataChanged);
    capturedQtMessages.clear();
    const QtMessageHandler previousHandler = qInstallMessageHandler(captureQtMessage);
    tasks.item(taskRow)->setData(QStringLiteral("icon-update"), Qt::DecorationRole);
    qInstallMessageHandler(previousHandler);

    REQUIRE(changed.count() == 1);
    const QList<int> forwardedRoles = changed.takeFirst().at(2).value<QList<int>>();
    CHECK(forwardedRoles == QList<int>{Qt::DecorationRole});
    CHECK(capturedQtMessages.join(QLatin1Char('\n')).contains(QStringLiteral("incomingRoles= QList(1)")));
}

TEST_CASE("Dock presentation derives grouped window count from live child rows",
          "[dock-presentation][taskmanager-regression][indicators]")
{
    const QUrl launcherUrl(QStringLiteral("applications:org.kde.konsole"));
    QStandardItemModel tasks;
    auto group = makeTask(QStringLiteral("Konsole"), launcherUrl, {});
    group->setData(true, TaskManager::AbstractTasksModel::IsWindow);
    group->setData(true, TaskManager::AbstractTasksModel::IsGroupParent);
    // Model this known failure shape: TaskManager's aggregate role is stale,
    // while the child rows used by grouped previews are already current.
    group->setData(3, TaskManager::AbstractTasksModel::ChildCount);
    for (int i = 0; i < 3; ++i) {
        group->appendRow(new QStandardItem(QStringLiteral("Konsole %1").arg(i + 1)));
    }
    tasks.appendRow(group.release());

    kdockw::DockEntriesModel entries;
    kdockw::DockPresentationModel presentation(&tasks, &entries);
    QTRY_COMPARE_WITH_TIMEOUT(presentation.rowCount(), 1, 2000);
    const QModelIndex dockIndex = presentation.index(0, 0);
    const int childCountRole = TaskManager::AbstractTasksModel::ChildCount;
    QSignalSpy changes(&presentation, &QAbstractItemModel::dataChanged);

    CHECK(presentation.data(dockIndex, childCountRole).toInt() == 3);
    for (int expected = 2; expected >= 0; --expected) {
        REQUIRE(tasks.item(0)->rowCount() > 0);
        tasks.item(0)->removeRow(0);
        QTRY_COMPARE_WITH_TIMEOUT(presentation.data(dockIndex, childCountRole).toInt(), expected, 2000);
        REQUIRE(changes.count() > 0);
        const QList<int> roles = changes.takeLast().at(2).value<QList<int>>();
        CHECK(roles.contains(childCountRole));
    }

    // Exercise the inverse 0 -> 1 -> 2 -> 3 transition without relying on
    // manually mutating the stale ChildCount role.
    for (int expected = 1; expected <= 3; ++expected) {
        tasks.item(0)->appendRow(new QStandardItem(QStringLiteral("Konsole %1").arg(expected)));
        QTRY_COMPARE_WITH_TIMEOUT(presentation.data(dockIndex, childCountRole).toInt(), expected, 2000);
        REQUIRE(changes.count() > 0);
        const QList<int> roles = changes.takeLast().at(2).value<QList<int>>();
        CHECK(roles.contains(childCountRole));
    }
    CHECK(presentation.data(dockIndex, childCountRole).toInt()
          == tasks.rowCount(tasks.index(0, 0)));
}

TEST_CASE("Dock presentation model merges pinned entries in stable order and leaves running tasks after them", "[dock-presentation]")
{
    const QUrl appA(QStringLiteral("applications:org.example.A"));
    const QUrl appB(QStringLiteral("applications:org.example.B"));
    const QUrl appC(QStringLiteral("applications:org.example.C"));

    QStandardItemModel tasks;
    const int appBRow = appendTask(tasks, QStringLiteral("App B"), appB);
    const int appARow = appendTask(tasks, QStringLiteral("App A"), appA);
    const int runningRow = appendTask(tasks, QStringLiteral("Running C"), appC);

    kdockw::DockEntriesModel entries;
    const auto taskA = kdockw::DockEntry::task(appA);
    const auto folder = kdockw::DockEntry::folderStack(QUrl::fromLocalFile(QStringLiteral("/tmp/stack")));
    const auto taskB = kdockw::DockEntry::task(appB);
    entries.setEntries({taskA, folder, taskB});

    kdockw::DockPresentationModel model(&tasks, &entries);
    QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 4, 2000);
    CHECK(model.pinnedEntryCount() == 3);
    CHECK(model.data(model.index(0, 0), Qt::DisplayRole).toString() == QStringLiteral("App A"));
    CHECK(model.data(model.index(1, 0), kdockw::DockPresentationModel::EntryTypeRole).toString() == QStringLiteral("folderStack"));
    CHECK(model.data(model.index(1, 0), Qt::DisplayRole).toString() == QStringLiteral("stack"));
    CHECK(model.data(model.index(2, 0), Qt::DisplayRole).toString() == QStringLiteral("App B"));
    CHECK(model.data(model.index(3, 0), Qt::DisplayRole).toString() == QStringLiteral("Running C"));
    CHECK(model.taskIndexForDockIndex(0) == appARow);
    CHECK(model.taskIndexForDockIndex(1) == -1);
    CHECK(model.taskIndexForDockIndex(2) == appBRow);
    CHECK(model.taskIndexForDockIndex(3) == runningRow);
    CHECK(model.dockIndexForTaskIndex(runningRow) == 3);
    const QString runningId = model.entryIdForDockIndex(3);
    CHECK_FALSE(runningId.isEmpty());
    CHECK(model.isPinnedDockIndex(1));
    CHECK_FALSE(model.isPinnedDockIndex(3));

    QPersistentModelIndex stableAppA(model.index(0, 0));
    REQUIRE(entries.moveEntryById(folder.id, taskA.id));
    QTRY_COMPARE_WITH_TIMEOUT(model.data(model.index(0, 0), kdockw::DockPresentationModel::EntryTypeRole).toString(),
                              QStringLiteral("folderStack"), 2000);
    CHECK(stableAppA.isValid());
    CHECK(stableAppA.row() == 1);
    CHECK(model.data(model.index(0, 0), Qt::DisplayRole).toString() == QStringLiteral("stack"));
    CHECK(model.data(model.index(1, 0), Qt::DisplayRole).toString() == QStringLiteral("App A"));

    REQUIRE(entries.moveEntryById(folder.id, taskB.id));
    QTRY_COMPARE_WITH_TIMEOUT(model.data(model.index(2, 0), kdockw::DockPresentationModel::EntryTypeRole).toString(),
                              QStringLiteral("folderStack"), 2000);
    CHECK(model.data(model.index(0, 0), Qt::DisplayRole).toString() == QStringLiteral("App A"));
    CHECK(model.data(model.index(1, 0), Qt::DisplayRole).toString() == QStringLiteral("App B"));
    CHECK(model.data(model.index(2, 0), Qt::DisplayRole).toString() == QStringLiteral("stack"));

    // Move a specific pinned app around the stack. Stable entry IDs must
    // resolve to the intended row after the preceding mixed-order moves, and
    // unpinned running rows must retain their relative order.
    REQUIRE(entries.moveEntryById(taskB.id, taskA.id));
    QTRY_COMPARE_WITH_TIMEOUT(model.entryIdForDockIndex(0), taskB.id, 2000);
    CHECK(model.entryIdForDockIndex(1) == taskA.id);
    CHECK(model.entryIdForDockIndex(2) == folder.id);
    CHECK(model.entryIdForDockIndex(3) == runningId);

    REQUIRE(entries.moveEntryById(taskA.id, folder.id));
    QTRY_COMPARE_WITH_TIMEOUT(model.entryIdForDockIndex(2), taskA.id, 2000);
    CHECK(model.entryIdForDockIndex(0) == taskB.id);
    CHECK(model.entryIdForDockIndex(1) == folder.id);
    CHECK(model.entryIdForDockIndex(3) == runningId);
    CHECK(model.taskIndexForDockIndex(0) == appBRow);
    CHECK(model.taskIndexForDockIndex(1) == -1);
    CHECK(model.taskIndexForDockIndex(2) == appARow);
    CHECK(model.dockIndexForTaskIndex(runningRow) == 3);

    appendTask(tasks, QStringLiteral("Running D"), QUrl(QStringLiteral("applications:org.example.D")));
    QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 5, 2000);
    CHECK(model.data(model.index(3, 0), Qt::DisplayRole).toString() == QStringLiteral("Running C"));
    CHECK(model.data(model.index(4, 0), Qt::DisplayRole).toString() == QStringLiteral("Running D"));
}

TEST_CASE("Removing a pinned folder notifies the remaining visible row identity",
          "[dock-presentation][folder-stack]")
{
    const QUrl browserUrl(QStringLiteral("applications:org.example.Browser"));
    QStandardItemModel tasks;
    const int browserRow = appendTask(tasks, QStringLiteral("Browser"), browserUrl);

    kdockw::DockEntriesModel entries;
    const auto folder = kdockw::DockEntry::folderStack(
        QUrl::fromLocalFile(QStringLiteral("/tmp/stale-icon-folder")));
    entries.setEntries({folder});

    kdockw::DockPresentationModel model(&tasks, &entries);
    auto *visible = model.visibleRows();
    REQUIRE(visible);
    QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 2, 2000);
    REQUIRE(visible->rowCount() == 2);
    CHECK(visible->data(visible->index(0, 0),
                        kdockw::DockPresentationModel::EntryTypeRole).toString()
          == QStringLiteral("folderStack"));
    CHECK(visible->data(visible->index(1, 0),
                        kdockw::DockPresentationModel::TaskIndexRole).toInt() == browserRow);

    QSignalSpy changed(visible, &QAbstractItemModel::dataChanged);
    REQUIRE(entries.removeFolderStack(folder.id));
    QTRY_COMPARE_WITH_TIMEOUT(visible->rowCount(), 1, 2000);
    CHECK(visible->data(visible->index(0, 0),
                        kdockw::DockPresentationModel::EntryTypeRole).toString()
          == QStringLiteral("task"));
    CHECK(visible->data(visible->index(0, 0),
                        kdockw::DockPresentationModel::TaskIndexRole).toInt() == browserRow);
    CHECK(visible->data(visible->index(0, 0), Qt::DisplayRole).toString()
          == QStringLiteral("Browser"));

    bool rowZeroNotified = false;
    for (const QList<QVariant> &args : changed) {
        if (args.at(0).toModelIndex().row() == 0) {
            rowZeroNotified = true;
            break;
        }
    }
    CHECK(rowZeroNotified);
}

TEST_CASE("Dock presentation model places built-in widgets in slots without task identity", "[dock-presentation][dock-widgets]")
{
    const QUrl appA(QStringLiteral("applications:org.example.A"));
    const QUrl appB(QStringLiteral("applications:org.example.B"));
    QStandardItemModel tasks;
    appendTask(tasks, QStringLiteral("Pinned A"), appA);
    appendTask(tasks, QStringLiteral("Running B"), appB);

    kdockw::DockEntriesModel entries;
    const auto start = kdockw::DockEntry::separator(kdockw::DockWidgetSlot::Start);
    const auto center = kdockw::DockEntry::separator(kdockw::DockWidgetSlot::Center);
    const auto end = kdockw::DockEntry::separator(kdockw::DockWidgetSlot::End);
    entries.setEntries({kdockw::DockEntry::task(appA), center, start, end});

    kdockw::DockPresentationModel model(&tasks, &entries);
    QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 5, 2000);
    CHECK(model.entryIdForDockIndex(0) == start.id);
    CHECK(model.data(model.index(0, 0), kdockw::DockPresentationModel::WidgetKindRole).toString()
          == QStringLiteral("separator"));
    CHECK(model.entryIdForDockIndex(2) == center.id);
    CHECK(model.entryIdForDockIndex(4) == end.id);
    CHECK(model.taskIndexForDockIndex(0) == -1);
    CHECK(model.taskIndexForDockIndex(4) == -1);
    CHECK(model.isPinnedDockIndex(0));
    CHECK_FALSE(model.isPinnedDockIndex(3));
    CHECK(model.placementSlotForDockIndex(0) == QStringLiteral("start"));
    CHECK(model.placementSlotForDockIndex(1) == QStringLiteral("center"));
    CHECK(model.placementSlotForDockIndex(2) == QStringLiteral("center"));
    CHECK(model.placementSlotForDockIndex(4) == QStringLiteral("end"));
    CHECK(model.placementSlotForDockIndex(-1).isEmpty());
    CHECK(model.placementSlotForDockIndex(model.rowCount()).isEmpty());
    CHECK(entries.moveEntryById(start.id, center.id));
}

TEST_CASE("Application Launcher and compact media participate in dock magnification", "[dock-presentation][dock-widgets][zoom]")
{
    QStandardItemModel tasks;
    kdockw::DockEntriesModel entries;
    const auto separator = kdockw::DockEntry::separator(kdockw::DockWidgetSlot::Start);
    const auto spacer = kdockw::DockEntry::spacer(kdockw::DockWidgetSlot::Center, 32);
    const auto launcher = kdockw::DockEntry::applicationLauncher(kdockw::DockWidgetSlot::End);
    const auto media = kdockw::DockEntry::mediaPlayer(kdockw::DockWidgetSlot::End);
    const auto trash = kdockw::DockEntry::trash(kdockw::DockWidgetSlot::End);
    entries.setEntries({separator, spacer, launcher, media, trash});

    kdockw::DockPresentationModel model(&tasks, &entries);
    model.setMediaPlayerAvailable(true);
    QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 5, 2000);
    const QVariantList specs = model.zoomLayoutSpecs(48);
    REQUIRE(specs.size() == 5);
    for (int row = 0; row < model.rowCount(); ++row) {
        const auto kind = model.data(model.index(row, 0), kdockw::DockPresentationModel::WidgetKindRole).toString();
        const auto spec = specs.at(row).toMap();
        const double expectedSize = kind == QLatin1String("spacer") ? 32.0
            : kind == QLatin1String("mediaPlayer") ? 48.0 : 48.0;
        CHECK(spec.value(QStringLiteral("size")).toDouble() == expectedSize);
        const bool expectedScalesWithIcon = kind == QLatin1String("separator")
            || kind == QLatin1String("applicationLauncher")
            || kind == QLatin1String("mediaPlayer")
            || kind == QLatin1String("trash");
        CHECK(spec.value(QStringLiteral("scalesWithIcon")).toBool() == expectedScalesWithIcon);
        CHECK(spec.value(QStringLiteral("canMagnify")).toBool()
              == (kind == QLatin1String("applicationLauncher") || kind == QLatin1String("mediaPlayer") || kind == QLatin1String("trash")));
    }
    const QVariantList allSpecs = model.allZoomLayoutSpecs(48);
    REQUIRE(allSpecs.size() == 5);
    for (int row = 0; row < model.rowCount(); ++row) {
        const auto kind = model.data(model.index(row, 0), kdockw::DockPresentationModel::WidgetKindRole).toString();
        const auto visibleSpec = specs.at(row).toMap();
        const auto fullSpec = allSpecs.at(row).toMap();
        CHECK(fullSpec.value(QStringLiteral("size")).toDouble()
              == visibleSpec.value(QStringLiteral("size")).toDouble());
        CHECK(fullSpec.value(QStringLiteral("canMagnify")).toBool()
              == visibleSpec.value(QStringLiteral("canMagnify")).toBool());
        if (kind == QLatin1String("trash")) {
            CHECK(fullSpec.value(QStringLiteral("canMagnify")).toBool());
            CHECK(fullSpec.value(QStringLiteral("scalesWithIcon")).toBool());
        }
    }
    model.setMediaPlayerDisplayMode(1);
    CHECK_FALSE(model.zoomLayoutSpecs(48).at(3).toMap().value(QStringLiteral("canMagnify")).toBool());
    CHECK_FALSE(model.zoomLayoutSpecs(48).at(3).toMap().value(QStringLiteral("scalesWithIcon")).toBool());
    model.setMediaPlayerDisplayMode(2);
    const auto expandedSpecs = model.zoomLayoutSpecs(48);
    CHECK(expandedSpecs.at(3).toMap().value(QStringLiteral("size")).toDouble() == 200.0);
    CHECK_FALSE(expandedSpecs.at(3).toMap().value(QStringLiteral("canMagnify")).toBool());
    CHECK_FALSE(expandedSpecs.at(3).toMap().value(QStringLiteral("scalesWithIcon")).toBool());
    model.setMediaPlayerExpandedWidth(203);
    CHECK(model.zoomLayoutSpecs(48).at(3).toMap().value(QStringLiteral("size")).toDouble() == 205.0);
    model.setMediaPlayerExpandedWidth(275);
    CHECK(model.zoomLayoutSpecs(48).at(3).toMap().value(QStringLiteral("size")).toDouble() == 275.0);
    model.setMediaPlayerExpandedWidth(500);
    CHECK(model.zoomLayoutSpecs(48).at(3).toMap().value(QStringLiteral("size")).toDouble() == 300.0);
}

TEST_CASE("Overflow layout exposes a virtual ellipsis and preserves hidden identities", "[dock-presentation][overflow]")
{
    QStandardItemModel tasks;
    for (int i = 0; i < 5; ++i) {
        appendTask(tasks, QStringLiteral("App %1").arg(i),
                   QUrl(QStringLiteral("applications:org.example.App%1").arg(i)));
    }
    kdockw::DockEntriesModel entries;
    kdockw::DockPresentationModel model(&tasks, &entries);
    QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 5, 2000);

    auto *visible = model.visibleRows();
    auto *overflow = model.overflowRows();
    REQUIRE(visible);
    REQUIRE(overflow);
    CHECK(visible->rowCount() == 5);
    CHECK(overflow->rowCount() == 0);

    model.setVisibleLayout(3, true);
    CHECK(model.visibleRowCount() == 3);
    CHECK(model.overflowActive());
    CHECK(visible->rowCount() == 4);
    CHECK(overflow->rowCount() == 2);
    CHECK(visible->data(visible->index(3, 0), kdockw::DockPresentationModel::EntryTypeRole).toString()
          == QStringLiteral("overflowStack"));
    CHECK(visible->data(visible->index(3, 0), kdockw::DockPresentationModel::TaskIndexRole).toInt() == -1);
    CHECK(model.taskIndexForDockIndex(3) == -1);
    CHECK(model.entryIdForDockIndex(3).isEmpty());
    CHECK_FALSE(model.isPinnedDockIndex(3));
    CHECK(model.zoomLayoutSpecs(24).size() == 4);
    CHECK(model.allZoomLayoutSpecs(24).size() == 5);

    auto *overflowModel = qobject_cast<kdockw::DockOverflowRowsModel *>(overflow);
    REQUIRE(overflowModel);
    const QVariantMap firstHidden = overflowModel->rowData(0);
    CHECK(firstHidden.value(QStringLiteral("entryType")).toString() == QStringLiteral("task"));
    CHECK(firstHidden.value(QStringLiteral("taskIndex")).toInt() > 0);

    model.setVisibleLayout(4, true);
    CHECK(visible->rowCount() == 5);
    CHECK(visible->data(visible->index(3, 0), kdockw::DockPresentationModel::EntryTypeRole).toString()
          == QStringLiteral("task"));
    CHECK(visible->data(visible->index(4, 0), kdockw::DockPresentationModel::EntryTypeRole).toString()
          == QStringLiteral("overflowStack"));

    model.setVisibleLayout(5, false);
    CHECK_FALSE(model.overflowActive());
    CHECK(visible->rowCount() == 5);
    CHECK(overflow->rowCount() == 0);
    CHECK(visible->data(visible->index(4, 0), kdockw::DockPresentationModel::EntryTypeRole).toString()
          == QStringLiteral("task"));
}

TEST_CASE("Overflow rows skip decoration and preserve mixed interactive entries", "[dock-presentation][overflow]")
{
    QStandardItemModel tasks;
    for (int i = 0; i < 3; ++i) {
        appendTask(tasks, QStringLiteral("App %1").arg(i),
                   QUrl(QStringLiteral("applications:org.example.App%1").arg(i)));
    }
    kdockw::DockEntriesModel entries;
    const auto separator = kdockw::DockEntry::separator(kdockw::DockWidgetSlot::Center);
    const auto spacer = kdockw::DockEntry::spacer(kdockw::DockWidgetSlot::Center, 32);
    const auto launcher = kdockw::DockEntry::applicationLauncher(kdockw::DockWidgetSlot::End);
    const auto media = kdockw::DockEntry::mediaPlayer(kdockw::DockWidgetSlot::End);
    const auto trash = kdockw::DockEntry::trash(kdockw::DockWidgetSlot::End);
    entries.setEntries({separator, spacer, launcher, media, trash});
    kdockw::DockPresentationModel model(&tasks, &entries);
    model.setMediaPlayerAvailable(true);
    QTRY_VERIFY_WITH_TIMEOUT(model.rowCount() >= 8, 2000);

    model.setVisibleLayout(0, true);
    auto *overflow = qobject_cast<kdockw::DockOverflowRowsModel *>(model.overflowRows());
    REQUIRE(overflow);
    CHECK(overflow->rowCount() == 6); // 3 tasks + launcher + media + Trash
    QSet<QString> kinds;
    int trashRows = 0;
    for (int row = 0; row < overflow->rowCount(); ++row) {
        const QVariantMap data = overflow->rowData(row);
        kinds.insert(data.value(QStringLiteral("entryType")).toString()
                     + QLatin1Char('/') + data.value(QStringLiteral("widgetKind")).toString());
        if (data.value(QStringLiteral("widgetKind")).toString() == QLatin1String("trash")) {
            ++trashRows;
            CHECK(data.value(QStringLiteral("entryId")).toString() == trash.id);
        }
    }
    CHECK(trashRows == 1);
    CHECK_FALSE(kinds.contains(QStringLiteral("builtInWidget/separator")));
    CHECK_FALSE(kinds.contains(QStringLiteral("builtInWidget/spacer")));
    CHECK(kinds.contains(QStringLiteral("builtInWidget/applicationLauncher")));
    CHECK(kinds.contains(QStringLiteral("builtInWidget/mediaPlayer")));
    CHECK(kinds.contains(QStringLiteral("builtInWidget/trash")));

    // The overflow is a view only: restoring the full row keeps the same
    // stable entry identity and never duplicates the widget.
    model.setVisibleLayout(model.rowCount(), false);
    CHECK_FALSE(model.overflowActive());
    CHECK(overflow->rowCount() == 0);
    const int trashIndex = model.dockIndexForEntryId(trash.id);
    REQUIRE(trashIndex >= 0);
    CHECK(model.entryIdForDockIndex(trashIndex) == trash.id);
}

TEST_CASE("Dock presentation follows TaskManager order when pinned and running zones are combined", "[dock-presentation][taskmanager-regression]")
{
    const QUrl appA(QStringLiteral("applications:org.example.A"));
    const QUrl appB(QStringLiteral("applications:org.example.B"));
    const QUrl appC(QStringLiteral("applications:org.example.C"));

    QStandardItemModel tasks;
    const int appARow = appendTask(tasks, QStringLiteral("Pinned A"), appA);
    const int runningRow = appendTask(tasks, QStringLiteral("Running C"), appC);
    const int appBRow = appendTask(tasks, QStringLiteral("Pinned B"), appB);

    kdockw::DockEntriesModel entries;
    const auto pinA = kdockw::DockEntry::task(appA);
    const auto folder = kdockw::DockEntry::folderStack(QUrl::fromLocalFile(QStringLiteral("/tmp/stack")));
    const auto pinB = kdockw::DockEntry::task(appB);
    entries.setEntries({pinA, folder, pinB});

    kdockw::DockPresentationModel model(&tasks, &entries);
    QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 4, 2000);
    CHECK(model.data(model.index(0, 0), Qt::DisplayRole).toString() == QStringLiteral("Pinned A"));
    CHECK(model.data(model.index(1, 0), Qt::DisplayRole).toString() == QStringLiteral("stack"));
    CHECK(model.data(model.index(2, 0), Qt::DisplayRole).toString() == QStringLiteral("Pinned B"));
    CHECK(model.data(model.index(3, 0), Qt::DisplayRole).toString() == QStringLiteral("Running C"));

    model.setSeparateLaunchers(false);
    CHECK(model.data(model.index(0, 0), Qt::DisplayRole).toString() == QStringLiteral("Pinned A"));
    CHECK(model.data(model.index(1, 0), Qt::DisplayRole).toString() == QStringLiteral("Running C"));
    CHECK(model.data(model.index(2, 0), Qt::DisplayRole).toString() == QStringLiteral("stack"));
    CHECK(model.data(model.index(3, 0), Qt::DisplayRole).toString() == QStringLiteral("Pinned B"));
    CHECK(model.taskIndexForDockIndex(0) == appARow);
    CHECK(model.taskIndexForDockIndex(1) == runningRow);
    CHECK(model.taskIndexForDockIndex(2) == -1);
    CHECK(model.taskIndexForDockIndex(3) == appBRow);
    CHECK(model.isPinnedDockIndex(0));
    CHECK_FALSE(model.isPinnedDockIndex(1));
    CHECK(model.isPinnedDockIndex(2));
    CHECK(model.isPinnedDockIndex(3));
}

TEST_CASE("Dock presentation matches TaskManager launcher URLs with metadata and survives repeated mixed reorders",
          "[dock-presentation][dock-dnd]")
{
    const QUrl pinnedA(QStringLiteral("applications:org.example.Writer?activity=current"));
    const QUrl taskA(QStringLiteral("applications:org.example.Writer?iconData=encoded"));
    const QUrl pinnedB(QStringLiteral("applications:org.example.Editor"));
    const QUrl taskB(QStringLiteral("applications:org.example.Editor"));
    const QUrl runningUrl(QStringLiteral("applications:org.example.Terminal"));

    QStandardItemModel tasks;
    const int taskARow = appendTask(tasks, QStringLiteral("Writer window"), taskA);
    const int taskBRow = appendTask(tasks, QStringLiteral("Editor window"), taskB);
    const int runningRow = appendTask(tasks, QStringLiteral("Terminal window"), runningUrl);

    kdockw::DockEntriesModel entries;
    const auto writer = kdockw::DockEntry::task(pinnedA);
    const auto stack = kdockw::DockEntry::folderStack(QUrl::fromLocalFile(QStringLiteral("/tmp/stack")));
    const auto editor = kdockw::DockEntry::task(pinnedB);
    entries.setEntries({writer, stack, editor});

    kdockw::DockPresentationModel model(&tasks, &entries);
    QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 4, 2000);
    CHECK(model.pinnedEntryCount() == 3);
    CHECK(model.entryIdForDockIndex(0) == writer.id);
    CHECK(model.entryIdForDockIndex(1) == stack.id);
    CHECK(model.entryIdForDockIndex(2) == editor.id);
    const QString runningId = model.entryIdForDockIndex(3);
    REQUIRE_FALSE(runningId.isEmpty());
    CHECK(model.taskIndexForDockIndex(0) == taskARow);
    CHECK(model.taskIndexForDockIndex(1) == -1);
    CHECK(model.taskIndexForDockIndex(2) == taskBRow);
    CHECK(model.taskIndexForDockIndex(3) == runningRow);

    const QList<QPair<QString, QString>> moves{
        {stack.id, writer.id},
        {editor.id, stack.id},
        {writer.id, editor.id},
        {stack.id, editor.id},
        {writer.id, stack.id},
        {editor.id, writer.id},
        {stack.id, writer.id},
        {writer.id, editor.id},
        {editor.id, stack.id},
        {stack.id, editor.id},
    };
    for (const auto &[sourceId, targetId] : moves) {
        REQUIRE(entries.moveEntryById(sourceId, targetId));
        QTRY_COMPARE_WITH_TIMEOUT(model.entryIdForDockIndex(0), entries.entries().at(0).id, 2000);
        REQUIRE(model.rowCount() == 4);
        QSet<QString> identities;
        for (int row = 0; row < model.rowCount(); ++row) {
            const QString id = model.entryIdForDockIndex(row);
            CHECK_FALSE(id.isEmpty());
            CHECK_FALSE(identities.contains(id));
            identities.insert(id);
        }
        CHECK(model.entryIdForDockIndex(3) == runningId);
        CHECK(model.taskIndexForDockIndex(model.dockIndexForEntryId(writer.id)) == taskARow);
        CHECK(model.taskIndexForDockIndex(model.dockIndexForEntryId(editor.id)) == taskBRow);
        CHECK(model.taskIndexForDockIndex(model.dockIndexForEntryId(stack.id)) == -1);
    }

    const auto restored = kdockw::DockEntriesCodec::decode(kdockw::DockEntriesCodec::encode(entries.entries()));
    REQUIRE(restored.validDocument);
    REQUIRE(restored.entries.size() == entries.entries().size());
    for (int row = 0; row < restored.entries.size(); ++row) {
        CHECK(restored.entries.at(row).id == entries.entries().at(row).id);
        CHECK(restored.entries.at(row).url == entries.entries().at(row).url);
    }
}

TEST_CASE("Dock presentation keeps live TaskManager rows mapped during repeated insertions and removals",
          "[dock-presentation][taskmanager-regression]")
{
    const QUrl appA(QStringLiteral("applications:org.example.A"));
    const QUrl appB(QStringLiteral("applications:org.example.B"));
    const QUrl appC(QStringLiteral("applications:org.example.C"));
    const QUrl duplicate(QStringLiteral("applications:org.example.Shared"));
    QStandardItemModel tasks;
    appendTask(tasks, QStringLiteral("Pinned B"), appB);
    appendTask(tasks, QStringLiteral("Running C"), appC);
    appendTask(tasks, QStringLiteral("Pinned A"), appA);
    appendTask(tasks, QStringLiteral("Running D"), QUrl(QStringLiteral("applications:org.example.D")));

    kdockw::DockEntriesModel entries;
    const auto pinA = kdockw::DockEntry::task(appA);
    const auto folder = kdockw::DockEntry::folderStack(QUrl::fromLocalFile(QStringLiteral("/tmp/projects")));
    const auto pinB = kdockw::DockEntry::task(appB);
    entries.setEntries({pinA, folder, pinB});
    kdockw::DockPresentationModel model(&tasks, &entries);
    QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 5, 2000);

    const auto checkRows = [&] {
        CHECK(model.rowCount() == 5);
        CHECK(model.entryIdForDockIndex(0) == pinA.id);
        CHECK(model.data(model.index(0, 0), Qt::DisplayRole).toString() == QStringLiteral("Pinned A"));
        CHECK(model.entryIdForDockIndex(1) == folder.id);
        CHECK(model.entryIdForDockIndex(2) == pinB.id);
        CHECK(model.data(model.index(2, 0), Qt::DisplayRole).toString() == QStringLiteral("Pinned B"));
        CHECK(model.data(model.index(3, 0), Qt::DisplayRole).toString() == QStringLiteral("Running C"));
        CHECK(model.data(model.index(4, 0), Qt::DisplayRole).toString() == QStringLiteral("Running D"));
        for (int dockIndex = 0; dockIndex < model.rowCount(); ++dockIndex) {
            const int taskIndex = model.taskIndexForDockIndex(dockIndex);
            if (taskIndex >= 0) {
                CHECK(model.data(model.index(dockIndex, 0), TaskManager::AbstractTasksModel::AppId).toString()
                      == tasks.data(tasks.index(taskIndex, 0), TaskManager::AbstractTasksModel::AppId).toString());
            }
        }
    };
    checkRows();

    for (int iteration = 0; iteration < 4; ++iteration) {
        auto *newRow = makeTask(QStringLiteral("Transient %1").arg(iteration), duplicate,
                                {QStringLiteral("shared-window-%1").arg(iteration)}).release();
        newRow->setData(QStringLiteral("shared"), TaskManager::AbstractTasksModel::AppId);
        tasks.insertRow(0, newRow);
        // Structural updates are reconciled synchronously: reading the model
        // before processing the queued event loop must never return a neighbor.
        CHECK(model.data(model.index(0, 0), Qt::DisplayRole).toString() == QStringLiteral("Pinned A"));
        CHECK(model.data(model.index(2, 0), Qt::DisplayRole).toString() == QStringLiteral("Pinned B"));
        CHECK(model.rowCount() == 6);
        const QString insertedId = model.entryIdForDockIndex(3);
        CHECK_FALSE(insertedId.isEmpty());
        CHECK(model.taskIndexForDockIndex(3) == 0);
        CHECK(model.data(model.index(3, 0), Qt::DisplayRole).toString() == QStringLiteral("Transient %1").arg(iteration));
        QSet<QString> ids;
        for (int row = 0; row < model.rowCount(); ++row) {
            const QString id = model.entryIdForDockIndex(row);
            CHECK_FALSE(ids.contains(id));
            ids.insert(id);
        }

        tasks.removeRow(0);
        CHECK(model.rowCount() == 5);
        CHECK(model.data(model.index(0, 0), Qt::DisplayRole).toString() == QStringLiteral("Pinned A"));
        CHECK(model.data(model.index(2, 0), Qt::DisplayRole).toString() == QStringLiteral("Pinned B"));
        CHECK(model.data(model.index(3, 0), Qt::DisplayRole).toString() == QStringLiteral("Running C"));
        CHECK(model.data(model.index(4, 0), Qt::DisplayRole).toString() == QStringLiteral("Running D"));
    }
}

TEST_CASE("Dock presentation keeps a pinned launcher identity through the running-window transition",
          "[dock-presentation][taskmanager-regression]")
{
    const QUrl launcherUrl(QStringLiteral("applications:org.example.Writer"));
    QStandardItemModel tasks;
    auto launcher = std::make_unique<QStandardItem>(QStringLiteral("Writer"));
    launcher->setData(launcherUrl, TaskManager::AbstractTasksModel::LauncherUrlWithoutIcon);
    launcher->setData(QStringLiteral("org.example.writer"), TaskManager::AbstractTasksModel::AppId);
    launcher->setData(true, TaskManager::AbstractTasksModel::IsLauncher);
    launcher->setData(false, TaskManager::AbstractTasksModel::IsWindow);
    launcher->setData(QVariantList{}, TaskManager::AbstractTasksModel::WinIdList);
    tasks.appendRow(launcher.release());

    kdockw::DockEntriesModel entries;
    const auto pinnedEntry = kdockw::DockEntry::task(launcherUrl);
    entries.setEntries({pinnedEntry});

    kdockw::DockPresentationModel model(&tasks, &entries);
    QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 1, 2000);
    CHECK(model.entryIdForDockIndex(0) == pinnedEntry.id);
    CHECK(model.taskIndexForDockIndex(0) == 0);
    CHECK(model.data(model.index(0, 0), Qt::DisplayRole).toString() == QStringLiteral("Writer"));
    CHECK(model.isPinnedDockIndex(0));

    // TaskManager promotes the launcher's row to a running task. The visual
    // row must keep the saved pin identity while all dynamic presentation
    // roles continue to come from that same, current TaskManager row.
    auto *item = tasks.item(0);
    REQUIRE(item != nullptr);
    {
        // KF 6.31 can update DisplayRole while only announcing the window
        // transition roles. Model this role-list omission explicitly.
        const QSignalBlocker blocker(&tasks);
        item->setData(QStringLiteral("Writer — report.txt"), Qt::DisplayRole);
        item->setData(QVariantList{QStringLiteral("window-42")}, TaskManager::AbstractTasksModel::WinIdList);
        item->setData(false, TaskManager::AbstractTasksModel::IsLauncher);
        item->setData(true, TaskManager::AbstractTasksModel::IsWindow);
        item->setData(true, TaskManager::AbstractTasksModel::IsActive);
        item->setData(QStringLiteral("org.example.writer"), TaskManager::AbstractTasksModel::AppId);
    }
    QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
    tasks.dataChanged(tasks.index(0, 0), tasks.index(0, 0),
                      {TaskManager::AbstractTasksModel::IsLauncher, TaskManager::AbstractTasksModel::IsWindow,
                       TaskManager::AbstractTasksModel::WinIdList, TaskManager::AbstractTasksModel::IsActive});

    CHECK(model.rowCount() == 1);
    CHECK(model.entryIdForDockIndex(0) == pinnedEntry.id);
    CHECK(model.taskIndexForDockIndex(0) == 0);
    CHECK(model.data(model.index(0, 0), Qt::DisplayRole).toString() == QStringLiteral("Writer — report.txt"));
    CHECK(model.data(model.index(0, 0), TaskManager::AbstractTasksModel::WinIdList).toList()
          == QVariantList{QStringLiteral("window-42")});
    CHECK(model.data(model.index(0, 0), TaskManager::AbstractTasksModel::IsWindow).toBool());
    CHECK(model.data(model.index(0, 0), TaskManager::AbstractTasksModel::IsActive).toBool());
    CHECK(model.isPinnedDockIndex(0));
    REQUIRE(changed.count() >= 1);
    CHECK(changed.last().at(2).value<QList<int>>().contains(Qt::DisplayRole));

    tasks.removeRow(0);
    QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 1, 2000);
    CHECK(model.entryIdForDockIndex(0) == pinnedEntry.id);
    CHECK(model.taskIndexForDockIndex(0) == -1);
    CHECK(model.data(model.index(0, 0), Qt::DisplayRole).toString()
          == QFileInfo(pinnedEntry.url.path()).completeBaseName());
    CHECK(model.isPinnedDockIndex(0));
}

TEST_CASE("Dock presentation keeps the grouped application title when its active child changes",
          "[dock-presentation][taskmanager-regression][qt611]")
{
    const QUrl launcherUrl(QStringLiteral("applications:org.example.Browser"));
    QStandardItemModel tasks;
    auto group = std::make_unique<QStandardItem>(QStringLiteral("Browser"));
    group->setData(launcherUrl, TaskManager::AbstractTasksModel::LauncherUrlWithoutIcon);
    group->setData(QStringLiteral("org.example.browser"), TaskManager::AbstractTasksModel::AppId);
    group->setData(true, TaskManager::AbstractTasksModel::IsGroupParent);
    group->setData(QStringList{QStringLiteral("window-1"), QStringLiteral("window-2")},
                   TaskManager::AbstractTasksModel::WinIdList);

    auto firstWindow = std::make_unique<QStandardItem>(QStringLiteral("Browser - Docs"));
    firstWindow->setData(false, TaskManager::AbstractTasksModel::IsActive);
    auto secondWindow = std::make_unique<QStandardItem>(QStringLiteral("Browser - Mail"));
    secondWindow->setData(true, TaskManager::AbstractTasksModel::IsActive);
    group->appendRow(firstWindow.release());
    group->appendRow(secondWindow.release());
    tasks.appendRow(group.release());

    kdockw::DockEntriesModel entries;
    const auto pinned = kdockw::DockEntry::task(launcherUrl);
    entries.setEntries({pinned});
    kdockw::DockPresentationModel model(&tasks, &entries);
    QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 1, 2000);

    const QModelIndex dockIndex = model.index(0, 0);
    QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
    CHECK(model.entryIdForDockIndex(0) == pinned.id);
    CHECK(model.taskIndexForDockIndex(0) == 0);
    CHECK(model.data(dockIndex, Qt::DisplayRole).toString() == QStringLiteral("Browser"));

    auto *rootItem = tasks.item(0);
    rootItem->child(1)->setData(false, TaskManager::AbstractTasksModel::IsActive);
    rootItem->child(0)->setData(true, TaskManager::AbstractTasksModel::IsActive);
    rootItem->child(0)->setText(QStringLiteral("Browser - Calendar"));
    CHECK(model.rowCount() == 1);
    CHECK(model.entryIdForDockIndex(0) == pinned.id);
    CHECK(model.data(dockIndex, Qt::DisplayRole).toString() == QStringLiteral("Browser"));
    CHECK(changed.count() == 0);
}

TEST_CASE("Dock presentation refreshes a pinned row when TaskManager replaces it structurally",
          "[dock-presentation][taskmanager-regression][rows]")
{
    const QUrl launcherUrl(QStringLiteral("applications:org.example.Editor"));
    QStandardItemModel tasks;
    auto launcher = std::make_unique<QStandardItem>(QStringLiteral("Editor"));
    launcher->setData(launcherUrl, TaskManager::AbstractTasksModel::LauncherUrlWithoutIcon);
    launcher->setData(QStringLiteral("org.example.editor"), TaskManager::AbstractTasksModel::AppId);
    launcher->setData(true, TaskManager::AbstractTasksModel::IsLauncher);
    launcher->setData(false, TaskManager::AbstractTasksModel::IsWindow);
    tasks.appendRow(launcher.release());

    kdockw::DockEntriesModel entries;
    const auto pinnedEntry = kdockw::DockEntry::task(launcherUrl);
    const auto folderEntry = kdockw::DockEntry::folderStack(QUrl::fromLocalFile(QStringLiteral("/tmp/notes")));
    entries.setEntries({pinnedEntry, folderEntry});

    kdockw::DockPresentationModel model(&tasks, &entries);
    QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 2, 2000);
    const QString stableId = model.entryIdForDockIndex(0);
    CHECK(stableId == pinnedEntry.id);
    CHECK(model.entryIdForDockIndex(1) == folderEntry.id);
    CHECK(model.data(model.index(0, 0), Qt::DisplayRole).toString() == QStringLiteral("Editor"));

    // Some TaskManager implementations remove and insert the root row as a
    // launcher becomes a window, without emitting dataChanged for the
    // surviving pinned presentation row. Keep its stable dock identity and
    // notify the delegate so it reads the replacement TaskManager row.
    tasks.removeRow(0);
    auto running = std::make_unique<QStandardItem>(QStringLiteral("Editor — Draft"));
    running->setData(launcherUrl, TaskManager::AbstractTasksModel::LauncherUrlWithoutIcon);
    running->setData(QStringLiteral("org.example.editor"), TaskManager::AbstractTasksModel::AppId);
    running->setData(false, TaskManager::AbstractTasksModel::IsLauncher);
    running->setData(true, TaskManager::AbstractTasksModel::IsWindow);
    tasks.insertRow(0, running.release());

    CHECK(model.rowCount() == 2);
    CHECK(model.entryIdForDockIndex(0) == stableId);
    CHECK(model.entryIdForDockIndex(1) == folderEntry.id);
    CHECK(model.taskIndexForDockIndex(0) == 0);
    CHECK(model.isPinnedDockIndex(0));
    CHECK(model.data(model.index(0, 0), Qt::DisplayRole).toString() == QStringLiteral("Editor — Draft"));
}

TEST_CASE("Dock presentation publishes fresh task indices during rowsMoved",
          "[dock-presentation][dnd-icon-regression][rowsMoved]")
{
    // Four running tasks, each with a unique window id. Presentation rows are
    // keyed by the window-id hash, so a row's entryId identifies its task.
    MovableTasksModel tasks;
    for (const QString &name : {QStringLiteral("AnyDesk"), QStringLiteral("Konsole"),
                                QStringLiteral("Dolphin"), QStringLiteral("Firefox")}) {
        tasks.appendTask({name,
                          QStringLiteral("org.example.%1").arg(name.toLower()),
                          QUrl(QStringLiteral("applications:org.example.%1").arg(name.toLower())),
                          QStringList{QStringLiteral("window-%1").arg(name.toLower())}});
    }
    kdockw::DockEntriesModel entries;
    kdockw::DockPresentationModel model(&tasks, &entries);
    QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 4, 2000);

    const auto expectedEntryId = [](const QStringList &windowIds) {
        QStringList sorted = windowIds;
        std::sort(sorted.begin(), sorted.end());
        return QStringLiteral("running:%1").arg(QString::fromLatin1(
            QCryptographicHash::hash(sorted.join(QLatin1Char('\x1f')).toUtf8(), QCryptographicHash::Sha256).toHex()));
    };

    // Observe every rowsMoved emission: this is the exact moment the visible
    // proxy forwards dataChanged and QML delegates read taskIndex to resolve
    // iconName()/iconRevision(). A row whose taskIndex still points at the
    // pre-move TaskManager order resolves the icon and name of a different
    // application, which is how other apps' icons and duplicates appeared
    // during drag-and-drop reordering (DND-ICON-REG-01).
    int badStates = 0;
    QString firstBad;
    auto *observer = new QObject(&model);
    QObject::connect(&model, &QAbstractItemModel::rowsMoved, observer, [&] {
        for (int row = 0; row < model.rowCount(); ++row) {
            const QString entryId = model.data(model.index(row, 0),
                                                kdockw::DockPresentationModel::EntryIdRole).toString();
            const int taskIndex = model.data(model.index(row, 0),
                                             kdockw::DockPresentationModel::TaskIndexRole).toInt();
            if (taskIndex < 0 || taskIndex >= tasks.rowCount()) {
                ++badStates;
                if (firstBad.isEmpty()) {
                    firstBad = QStringLiteral("row %1 has invalid taskIndex %2").arg(row).arg(taskIndex);
                }
                continue;
            }
            if (expectedEntryId(tasks.tasks().at(taskIndex).windowIds) != entryId) {
                ++badStates;
                if (firstBad.isEmpty()) {
                    firstBad = QStringLiteral("row %1 entryId %2 resolves to taskIndex %3 (%4)")
                                   .arg(row)
                                   .arg(entryId)
                                   .arg(taskIndex)
                                   .arg(tasks.data(tasks.index(taskIndex, 0), Qt::DisplayRole).toString());
                }
            }
        }
    });

    const auto checkMove = [&] {
        if (badStates > 0) {
            INFO(firstBad.toStdString());
        }
        CHECK(badStates == 0);
        badStates = 0;
        firstBad.clear();
    };

    REQUIRE(tasks.moveRowTo(0, 3));
    checkMove();
    REQUIRE(tasks.moveRowTo(3, 0));
    checkMove();
    REQUIRE(tasks.moveRowTo(1, 3));
    checkMove();
    REQUIRE(tasks.moveRowTo(3, 1));
    checkMove();

    // Final state: dock order follows the TaskManager order, each row keeping
    // its own task index.
    REQUIRE(model.rowCount() == 4);
    for (int row = 0; row < 4; ++row) {
        CHECK(model.entryIdForDockIndex(row) == expectedEntryId(tasks.tasks().at(row).windowIds));
        CHECK(model.taskIndexForDockIndex(row) == row);
    }
}

TEST_CASE("Dock presentation resolves a pinned launcher icon from its stable URL when TaskManager has no row",
          "[dock-presentation][dock-widgets][taskIndex-minus-one]")
{
    // A pinned entry can temporarily have no TasksModel row (for example
    // while a launcher row is filtered or absent). Its presentation row must
    // stay unique and show the icon from the stable entry URL instead of
    // asking DockModel.iconName(-1), which is always empty.
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString proxyPath = dir.filePath(QStringLiteral("proxy-reset.desktop"));
    {
        QFile file(proxyPath);
        REQUIRE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        REQUIRE(file.write("[Desktop Entry]\n"
                            "Type=Application\n"
                            "Name=Proxy Reset\n"
                            "Exec=proxy-reset\n"
                            "Icon=proxy-reset-test-icon\n") > 0);
    }
    const QUrl proxyUrl = QUrl::fromLocalFile(proxyPath);
    const QUrl kateUrl(QStringLiteral("applications:org.example.kate"));
    const QUrl anydeskUrl(QStringLiteral("applications:org.example.anydesk"));
    const QUrl localsendUrl(QStringLiteral("applications:org.example.localsend"));

    MovableTasksModel tasks;
    tasks.appendTask({QStringLiteral("Kate"), QStringLiteral("org.example.kate"), kateUrl,
                      QStringList{QStringLiteral("window-kate")}});
    tasks.appendTask({QStringLiteral("Proxy Reset"), QStringLiteral("proxy-reset"), proxyUrl, {}, true});
    tasks.appendTask({QStringLiteral("AnyDesk"), QStringLiteral("org.example.anydesk"), anydeskUrl, {}, true});
    tasks.appendTask({QStringLiteral("LocalSend"), QStringLiteral("org.example.localsend"), localsendUrl, {}, true});

    kdockw::DockEntriesModel entries;
    const auto kate = kdockw::DockEntry::task(kateUrl);
    const auto proxy = kdockw::DockEntry::task(proxyUrl);
    const auto anydesk = kdockw::DockEntry::task(anydeskUrl);
    const auto localsend = kdockw::DockEntry::task(localsendUrl);
    entries.setEntries({kate, proxy, anydesk, localsend});

    kdockw::DockPresentationModel model(&tasks, &entries);
    model.setSeparateLaunchers(true);
    QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 4, 2000);
    const int proxyDock = model.dockIndexForEntryId(proxy.id);
    REQUIRE(proxyDock >= 0);
    CHECK(model.taskIndexForDockIndex(proxyDock) == 1);

    // Remove the matching TasksModel row: no duplicate is invented and the
    // pinned row keeps a stable, URL-resolved icon.
    tasks.removeTaskAt(1);
    CHECK(model.rowCount() == 4);
    CHECK(model.taskIndexForDockIndex(proxyDock) == -1);
    CHECK(model.data(model.index(proxyDock, 0), kdockw::DockPresentationModel::IconNameRole).toString()
          == QStringLiteral("proxy-reset-test-icon"));
    CHECK(model.data(model.index(proxyDock, 0), Qt::DisplayRole).toString()
          == QStringLiteral("proxy-reset"));

    // Reinserting the row restores the live mapping and notifies the
    // surviving row even though its position did not change.
    QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
    tasks.insertTaskAt(1, {QStringLiteral("Proxy Reset"), QStringLiteral("proxy-reset"), proxyUrl, {}, true});
    CHECK(model.taskIndexForDockIndex(model.dockIndexForEntryId(proxy.id)) == 1);
    CHECK(model.data(model.index(model.dockIndexForEntryId(proxy.id), 0), Qt::DisplayRole).toString()
          == QStringLiteral("Proxy Reset"));
    bool proxyNotified = false;
    for (const QList<QVariant> &args : changed) {
        for (int row = args.at(0).toModelIndex().row(); row <= args.at(1).toModelIndex().row(); ++row) {
            if (row == model.dockIndexForEntryId(proxy.id)) {
                proxyNotified = true;
            }
        }
    }
    CHECK(proxyNotified);
}

TEST_CASE("Dock presentation notifies only changed surviving rows on an order-only TaskManager move",
          "[dock-presentation][dnd-icon-regression][targeted-dataChanged]")
{
    const QUrl urlA(QStringLiteral("applications:org.example.A"));
    const QUrl urlB(QStringLiteral("applications:org.example.B"));
    const QUrl urlC(QStringLiteral("applications:org.example.C"));

    MovableTasksModel tasks;
    tasks.appendTask({QStringLiteral("App A"), QStringLiteral("org.example.a"), urlA, {}, true});
    tasks.appendTask({QStringLiteral("App B"), QStringLiteral("org.example.b"), urlB, {}, true});
    tasks.appendTask({QStringLiteral("App C"), QStringLiteral("org.example.c"), urlC, {}, true});

    kdockw::DockEntriesModel entries;
    const auto entryA = kdockw::DockEntry::task(urlA);
    const auto entryB = kdockw::DockEntry::task(urlB);
    const auto entryC = kdockw::DockEntry::task(urlC);
    entries.setEntries({entryA, entryB, entryC});

    kdockw::DockPresentationModel model(&tasks, &entries);
    model.setSeparateLaunchers(true);
    QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 3, 2000);
    CHECK(model.taskIndexForDockIndex(model.dockIndexForEntryId(entryA.id)) == 0);
    CHECK(model.taskIndexForDockIndex(model.dockIndexForEntryId(entryB.id)) == 1);
    CHECK(model.taskIndexForDockIndex(model.dockIndexForEntryId(entryC.id)) == 2);

    // Swapping A and B changes their taskIndex while the pinned entries order
    // (and therefore the presentation Row keys/order) stays the same. C is
    // unchanged and must not receive a broadcast notification.
    QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
    REQUIRE(tasks.moveRow(0, 1));
    CHECK(model.rowCount() == 3);
    CHECK(model.taskIndexForDockIndex(model.dockIndexForEntryId(entryA.id)) == 1);
    CHECK(model.taskIndexForDockIndex(model.dockIndexForEntryId(entryB.id)) == 0);
    CHECK(model.taskIndexForDockIndex(model.dockIndexForEntryId(entryC.id)) == 2);

    QSet<int> notifiedRows;
    for (const QList<QVariant> &args : changed) {
        for (int row = args.at(0).toModelIndex().row(); row <= args.at(1).toModelIndex().row(); ++row) {
            notifiedRows.insert(row);
        }
    }
    CHECK(notifiedRows == QSet<int>{0, 1});
}
