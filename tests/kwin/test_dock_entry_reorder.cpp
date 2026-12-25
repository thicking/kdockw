// SPDX-FileCopyrightText: 2026 Krema Contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// User-path regression for DND-ICON-REG-01. Pinned Task reorders must use
// the supported TasksModel::move() + syncLaunchers() path in both zone modes,
// preserve the mixed DockEntries order (tasks, folder stacks, widgets,
// separators, unpinned tasks), and leave exactly one visible row per pinned
// application with valid taskIndex/icon data.
//
// Must run under run-with-kwin.sh.

#include "models/dockentriesmodel.h"
#include "models/dockentry.h"
#include "models/dockmodel.h"
#include "models/dockpresentationmodel.h"

#include <taskmanager/abstracttasksmodel.h>
#include <taskmanager/tasktools.h>
#include <taskmanager/tasksmodel.h>

#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMainWindow>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

#include <memory>
#include <vector>

namespace
{

using TaskManager::AbstractTasksModel;

constexpr int kTimeoutMs = 15000;
const QString kAppA = QStringLiteral("kdockw-reorder-a");
const QString kAppB = QStringLiteral("kdockw-reorder-b");
const QString kAppC = QStringLiteral("kdockw-reorder-c");
const QString kAppD = QStringLiteral("kdockw-reorder-d");
const QString kAppU1 = QStringLiteral("kdockw-reorder-u1");
const QString kAppU2 = QStringLiteral("kdockw-reorder-u2");
const QStringList kApps{kAppA, kAppB, kAppC, kAppD, kAppU1, kAppU2};

kdockw::DockModel &model()
{
    // Keep the model alive until process exit. KWin's model owns Wayland-side
    // objects whose teardown order is not useful to this integration test.
    static auto *instance = new kdockw::DockModel;
    return *instance;
}

QString launcher(const QString &appId)
{
    return QStringLiteral("applications:%1.desktop").arg(appId);
}

QString title(const QString &appId)
{
    return appId + QStringLiteral("-window");
}

QStringList layout()
{
    auto *tasks = model().tasksModel();
    QStringList rows;
    for (int row = 0; row < tasks->rowCount(); ++row) {
        const QModelIndex index = tasks->index(row, 0);
        const int position = tasks->launcherPosition(index.data(AbstractTasksModel::LauncherUrlWithoutIcon).toUrl());
        const bool isLauncher = index.data(AbstractTasksModel::IsLauncher).toBool();
        rows.append((isLauncher ? QStringLiteral("L") : QStringLiteral("W")) + QString::number(position));
    }
    return rows;
}

bool reaches(const QStringList &expected)
{
    const bool reached = QTest::qWaitFor([&expected] { return layout() == expected; }, kTimeoutMs);
    if (reached) {
        QTest::qWait(300);
    }
    const QStringList actual = layout();
    UNSCOPED_INFO("expected " << expected.join(QLatin1Char(' ')).toStdString() << ", have " << actual.join(QLatin1Char(' ')).toStdString());
    return actual == expected;
}

bool installDesktopEntries()
{
    const QStringList icons{
        QStringLiteral("utilities-terminal"), QStringLiteral("folder"),
        QStringLiteral("accessories-text-editor"), QStringLiteral("system-file-manager"),
        QStringLiteral("system-search"), QStringLiteral("preferences-system"),
    };
    for (qsizetype i = 0; i < kApps.size(); ++i) {
        const QString &appId = kApps.at(i);
        const QString path = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
            + QStringLiteral("/applications/") + appId + QStringLiteral(".desktop");
        if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
            return false;
        }
        QFile desktop(path);
        if (!desktop.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            return false;
        }
        const QString appTitle = appId.split(QLatin1Char('-')).last();
        desktop.write(QStringLiteral("[Desktop Entry]\n"
                                     "Type=Application\n"
                                     "Name=%1\n"
                                     "Exec=true\n"
                                     "Icon=%2\n")
                          .arg(appTitle, icons.at(i))
                          .toUtf8());
    }
    return QProcess::execute(QStringLiteral("kbuildsycoca6"), {}) == 0;
}

class Children
{
public:
    ~Children()
    {
        stop();
    }

    void stop()
    {
        for (const auto &process : m_processes) {
            process->kill();
            process->waitForFinished(kTimeoutMs);
        }
        m_processes.clear();
    }

    bool start(const QString &appId, const QString &windowTitle)
    {
        auto process = std::make_unique<QProcess>();
        process->start(QCoreApplication::applicationFilePath(),
                       {QStringLiteral("--child"), appId, windowTitle});
        const bool started = process->waitForStarted(kTimeoutMs);
        m_processes.push_back(std::move(process));
        return started;
    }

private:
    std::vector<std::unique_ptr<QProcess>> m_processes;
};

int childMain(int argc, char **argv)
{
    const QString appId = QString::fromLocal8Bit(argv[2]);
    QGuiApplication::setDesktopFileName(appId);
    QApplication application(argc, argv);
    QMainWindow window;
    window.setWindowTitle(QString::fromLocal8Bit(argv[3]));
    window.resize(240, 180);
    window.show();
    return application.exec();
}

QList<kdockw::DockEntry> mixedEntries(const QTemporaryDir &folderDir)
{
    return {
        kdockw::DockEntry::task(QUrl(launcher(kAppA))),
        kdockw::DockEntry::folderStack(QUrl::fromLocalFile(folderDir.path())),
        kdockw::DockEntry::task(QUrl(launcher(kAppB))),
        kdockw::DockEntry::separator(kdockw::DockWidgetSlot::Center),
        kdockw::DockEntry::spacer(kdockw::DockWidgetSlot::Center, 24),
        kdockw::DockEntry::task(QUrl(launcher(kAppC))),
        kdockw::DockEntry::task(QUrl(launcher(kAppD))),
    };
}

void configure(bool separate, const QList<kdockw::DockEntry> &entries)
{
    model().setSeparateLaunchers(separate);
    model().loadDockEntries(kdockw::DockEntriesCodec::encode(entries));
}

QString entryIdForUrl(const QString &url)
{
    for (const kdockw::DockEntry &entry : model().dockEntriesModel()->entries()) {
        if (entry.type == kdockw::DockEntryType::Task && entry.url.toString() == url) {
            return entry.id;
        }
    }
    return {};
}

QStringList expectedTaskPositions(const QList<kdockw::DockEntry> &entries)
{
    auto *tasks = model().tasksModel();
    QStringList positions;
    for (const kdockw::DockEntry &entry : entries) {
        if (entry.type != kdockw::DockEntryType::Task) {
            continue;
        }
        positions.append(QString::number(tasks->launcherPosition(entry.url)));
    }
    return positions;
}

QStringList taskPositions()
{
    auto *tasks = model().tasksModel();
    QStringList positions;
    for (int row = 0; row < tasks->rowCount(); ++row) {
        const QModelIndex index = tasks->index(row, 0);
        const int position = tasks->launcherPosition(index.data(AbstractTasksModel::LauncherUrlWithoutIcon).toUrl());
        if (position != -1) {
            positions.append(QString::number(position));
        }
    }
    return positions;
}

QStringList unpinnedAppIdsInTasks()
{
    auto *tasks = model().tasksModel();
    QStringList ids;
    for (int row = 0; row < tasks->rowCount(); ++row) {
        const QModelIndex index = tasks->index(row, 0);
        if (tasks->launcherPosition(index.data(AbstractTasksModel::LauncherUrlWithoutIcon).toUrl()) == -1) {
            ids.append(index.data(AbstractTasksModel::AppId).toString());
        }
    }
    return ids;
}

QStringList unpinnedAppIdsInPresentation()
{
    auto *presentation = model().dockPresentationModel();
    QStringList ids;
    for (int row = 0; row < presentation->rowCount(); ++row) {
        if (presentation->isPinnedDockIndex(row)) {
            continue;
        }
        const int taskIndex = presentation->taskIndexForDockIndex(row);
        if (taskIndex < 0 || taskIndex >= model().tasksModel()->rowCount()) {
            continue;
        }
        ids.append(model().tasksModel()->index(taskIndex, 0)
                       .data(AbstractTasksModel::AppId).toString());
    }
    return ids;
}

bool hasGroupWithChildren(int launcherPosition, int childCount)
{
    auto *tasks = model().tasksModel();
    for (int row = 0; row < tasks->rowCount(); ++row) {
        const QModelIndex index = tasks->index(row, 0);
        if (tasks->launcherPosition(index.data(AbstractTasksModel::LauncherUrlWithoutIcon).toUrl()) == launcherPosition
            && index.data(AbstractTasksModel::IsGroupParent).toBool()
            && index.data(AbstractTasksModel::ChildCount).toInt() == childCount) {
            return true;
        }
    }
    return false;
}

void requireConsistent(const QList<kdockw::DockEntry> &expectedEntries,
                       const QStringList &expectedUnpinned)
{
    auto *entries = model().dockEntriesModel();
    auto *tasks = model().tasksModel();
    auto *presentation = model().dockPresentationModel();

    REQUIRE(entries->entries().size() == expectedEntries.size());
    for (qsizetype i = 0; i < expectedEntries.size(); ++i) {
        CHECK(entries->entries().at(i).id == expectedEntries.at(i).id);
        CHECK(entries->entries().at(i).type == expectedEntries.at(i).type);
    }

    // Every pinned Task entry has exactly one root TaskManager row and no
    // launcher/window duplicate; unpinned rows keep their relative order.
    const QStringList expectedPositions = expectedTaskPositions(expectedEntries);
    CHECK(taskPositions() == expectedPositions);
    CHECK(tasks->rowCount() == expectedPositions.size() + expectedUnpinned.size());
    CHECK(unpinnedAppIdsInTasks() == expectedUnpinned);
    CHECK(unpinnedAppIdsInPresentation() == expectedUnpinned);

    // The grouped application's launcher position follows the expected pinned
    // Task order; it is not always position 0 after a reorder.
    int groupedLauncherPosition = -1;
    int pinnedTaskOrdinal = 0;
    for (const kdockw::DockEntry &entry : expectedEntries) {
        if (entry.type != kdockw::DockEntryType::Task) {
            continue;
        }
        if (entry.url.toString() == launcher(kAppA)) {
            groupedLauncherPosition = pinnedTaskOrdinal;
        }
        ++pinnedTaskOrdinal;
    }
    REQUIRE(groupedLauncherPosition >= 0);
    CHECK(hasGroupWithChildren(groupedLauncherPosition, 2));

    QSet<int> usedTaskIndices;
    QStringList pinnedRowIds;
    int pinnedTaskCount = 0;
    for (int row = 0; row < presentation->rowCount(); ++row) {
        if (presentation->isPinnedDockIndex(row)) {
            pinnedRowIds.append(presentation->entryIdForDockIndex(row));
        }
    }
    QStringList expectedPinnedIds;
    for (const kdockw::DockEntry &entry : expectedEntries) {
        expectedPinnedIds.append(entry.id);
    }
    CHECK(pinnedRowIds == expectedPinnedIds);

    for (const kdockw::DockEntry &entry : expectedEntries) {
        const int dockRow = presentation->dockIndexForEntryId(entry.id);
        REQUIRE(dockRow >= 0);
        const int taskIndex = presentation->taskIndexForDockIndex(dockRow);
        if (entry.type == kdockw::DockEntryType::Task) {
            ++pinnedTaskCount;
            CHECK(taskIndex >= 0);
            CHECK(taskIndex < tasks->rowCount());
            if (taskIndex >= 0 && taskIndex < tasks->rowCount()) {
                CHECK_FALSE(usedTaskIndices.contains(taskIndex));
                usedTaskIndices.insert(taskIndex);
                const QModelIndex rowIndex = tasks->index(taskIndex, 0);
                CHECK(TaskManager::launcherUrlsMatch(
                    entry.url,
                    rowIndex.data(AbstractTasksModel::LauncherUrlWithoutIcon).toUrl(),
                    TaskManager::IgnoreQueryItems));
                CHECK_FALSE(model().iconName(taskIndex).isEmpty());
            }
        } else {
            CHECK(taskIndex == -1);
        }
    }
    CHECK(usedTaskIndices.size() == pinnedTaskCount);
}

void settleAndCheck(const QList<kdockw::DockEntry> &expectedEntries,
                    const QStringList &expectedUnpinned)
{
    // Presentation rebuilds for non-Task entry moves are queued; verify the
    // settled state, twice, without requiring the pre-rebuild snapshot to
    // already match.
    QTest::qWait(150);
    QCoreApplication::processEvents();
    requireConsistent(expectedEntries, expectedUnpinned);
    QTest::qWait(150);
    QCoreApplication::processEvents();
    requireConsistent(expectedEntries, expectedUnpinned);
}

} // namespace

TEST_CASE("Pinned reorder through moveDockEntry keeps mixed entries and one row per application in separate-launchers mode",
          "[dock-entry-reorder][separate-launchers]")
{
    REQUIRE(installDesktopEntries());
    QTemporaryDir folderDir;
    REQUIRE(folderDir.isValid());

    const QList<kdockw::DockEntry> original = mixedEntries(folderDir);
    configure(true, original);
    REQUIRE(reaches({QStringLiteral("L0"), QStringLiteral("L1"), QStringLiteral("L2"), QStringLiteral("L3")}));

    const QString idA = entryIdForUrl(launcher(kAppA));
    const QString idFolder = original.at(1).id;
    const QString idB = entryIdForUrl(launcher(kAppB));
    const QString idSep = original.at(3).id;
    const QString idSpacer = original.at(4).id;
    const QString idC = entryIdForUrl(launcher(kAppC));
    const QString idD = entryIdForUrl(launcher(kAppD));
    REQUIRE_FALSE(idA.isEmpty());
    REQUIRE_FALSE(idB.isEmpty());
    REQUIRE_FALSE(idC.isEmpty());
    REQUIRE_FALSE(idD.isEmpty());
    REQUIRE_FALSE(idFolder.isEmpty());
    REQUIRE_FALSE(idSep.isEmpty());
    REQUIRE_FALSE(idSpacer.isEmpty());

    Children children;
    // Two windows of A exercise grouped applications / multiple instances.
    REQUIRE(children.start(kAppA, QStringLiteral("A window 1")));
    REQUIRE(children.start(kAppA, QStringLiteral("A window 2")));
    REQUIRE(children.start(kAppC, title(kAppC)));
    REQUIRE(children.start(kAppU1, title(kAppU1)));
    REQUIRE(children.start(kAppU2, title(kAppU2)));
    REQUIRE(reaches({QStringLiteral("W0"), QStringLiteral("L1"), QStringLiteral("W2"), QStringLiteral("L3"),
                     QStringLiteral("W-1"), QStringLiteral("W-1")}));
    REQUIRE(QTest::qWaitFor([&] { return hasGroupWithChildren(0, 2); }, kTimeoutMs));

    auto *entries = model().dockEntriesModel();
    const QStringList unpinned = unpinnedAppIdsInTasks();
    REQUIRE(unpinned.size() == 2);
    requireConsistent(original, unpinned);

    // Move the running pinned A past pinned C (the owner's failing drag):
    // the supported path must not leave a duplicate A launcher row or drop a
    // displaced pinned application.
    REQUIRE(model().moveDockEntry(idA, idC));
    QList<kdockw::DockEntry> expected = original;
    expected.move(0, 5);
    REQUIRE(expected.at(0).id == idFolder);
    REQUIRE(expected.at(5).id == idA);
    settleAndCheck(expected, unpinned);

    // Return to the exact original order: entries, task order and grouping heal.
    REQUIRE(model().moveDockEntry(idA, idFolder));
    settleAndCheck(original, unpinned);

    // Repeat a long downward move and return to origin several times.
    for (int iteration = 0; iteration < 3; ++iteration) {
        REQUIRE(model().moveDockEntry(idA, idC));
        settleAndCheck(expected, unpinned);
        REQUIRE(model().moveDockEntry(idA, idFolder));
        settleAndCheck(original, unpinned);
    }

    // Moving a non-task entry across tasks keeps the TaskManager order and
    // preserves the mixed entry order.
    REQUIRE(model().moveDockEntry(idFolder, idD));
    QList<kdockw::DockEntry> folderMoved = original;
    folderMoved.move(1, 6);
    settleAndCheck(folderMoved, unpinned);

    // Keep references used for the expected order meaningful.
    CHECK(entries->entries().at(0).id == idA);
    CHECK(entries->entries().at(1).id == idB);
    CHECK(entries->entries().at(2).id == idSep);
    CHECK(entries->entries().at(3).id == idSpacer);
    CHECK(entries->entries().at(4).id == idC);
    CHECK(entries->entries().at(5).id == idD);

    // Kill children and wait for the pinned launchers to return before the
    // next test configures the shared model.
    children.stop();
    REQUIRE(reaches({QStringLiteral("L0"), QStringLiteral("L1"), QStringLiteral("L2"), QStringLiteral("L3")}));
}

TEST_CASE("Combined mode reorders pinned tasks through moveTask and moveDockEntry without duplicates",
          "[dock-entry-reorder][combined]")
{
    REQUIRE(installDesktopEntries());
    QTemporaryDir folderDir;
    REQUIRE(folderDir.isValid());

    const QList<kdockw::DockEntry> original = mixedEntries(folderDir);
    configure(false, original);
    REQUIRE(reaches({QStringLiteral("L0"), QStringLiteral("L1"), QStringLiteral("L2"), QStringLiteral("L3")}));

    const QString idA = entryIdForUrl(launcher(kAppA));
    const QString idFolder = original.at(1).id;
    const QString idB = entryIdForUrl(launcher(kAppB));
    const QString idSep = original.at(3).id;
    const QString idSpacer = original.at(4).id;
    const QString idC = entryIdForUrl(launcher(kAppC));
    const QString idD = entryIdForUrl(launcher(kAppD));
    REQUIRE_FALSE(idA.isEmpty());
    REQUIRE_FALSE(idB.isEmpty());
    REQUIRE_FALSE(idC.isEmpty());
    REQUIRE_FALSE(idD.isEmpty());

    Children children;
    REQUIRE(children.start(kAppA, QStringLiteral("A window 1")));
    REQUIRE(children.start(kAppA, QStringLiteral("A window 2")));
    REQUIRE(children.start(kAppC, title(kAppC)));
    REQUIRE(children.start(kAppU1, title(kAppU1)));
    REQUIRE(children.start(kAppU2, title(kAppU2)));
    REQUIRE(reaches({QStringLiteral("W0"), QStringLiteral("L1"), QStringLiteral("W2"), QStringLiteral("L3"),
                     QStringLiteral("W-1"), QStringLiteral("W-1")}));
    REQUIRE(QTest::qWaitFor([&] { return hasGroupWithChildren(0, 2); }, kTimeoutMs));

    auto *presentation = model().dockPresentationModel();
    const QStringList unpinned = unpinnedAppIdsInTasks();
    REQUIRE(unpinned.size() == 2);
    requireConsistent(original, unpinned);

    // QML routes Task-to-Task reorders through DockActions.moveTask() in
    // combined mode. Move A onto B, then return to the original order.
    const int aDock = presentation->dockIndexForEntryId(idA);
    const int bDock = presentation->dockIndexForEntryId(idB);
    REQUIRE(aDock >= 0);
    REQUIRE(bDock >= 0);
    const int aTask = presentation->taskIndexForDockIndex(aDock);
    const int bTask = presentation->taskIndexForDockIndex(bDock);
    REQUIRE(aTask >= 0);
    REQUIRE(bTask >= 0);
    REQUIRE(model().moveTask(aTask, bTask));

    // syncTaskOrder() in moveTask keeps non-task entries in their slots and
    // replaces Task entries in the new TaskManager order (B then A).
    const auto tasksInPlace = [&original](const QString &firstUrl, const QString &secondUrl) {
        QList<kdockw::DockEntry> entries = original;
        const QList<QString> taskUrls{firstUrl, secondUrl, launcher(kAppC), launcher(kAppD)};
        qsizetype taskIndex = 0;
        for (kdockw::DockEntry &entry : entries) {
            if (entry.type == kdockw::DockEntryType::Task) {
                entry.url = QUrl(taskUrls.at(taskIndex++));
                entry.id = kdockw::DockEntry::task(entry.url).id;
            }
        }
        return entries;
    };
    QList<kdockw::DockEntry> expected = tasksInPlace(launcher(kAppB), launcher(kAppA));
    settleAndCheck(expected, unpinned);

    const int movedADock = presentation->dockIndexForEntryId(idA);
    const int movedBDock = presentation->dockIndexForEntryId(idB);
    REQUIRE(movedADock >= 0);
    REQUIRE(movedBDock >= 0);
    REQUIRE(model().moveTask(presentation->taskIndexForDockIndex(movedADock),
                             presentation->taskIndexForDockIndex(movedBDock)));
    settleAndCheck(original, unpinned);

    // A Task-to-Folder drop uses moveDockEntry; here it crosses B, so the
    // TaskManager order changes as well while folder/widget slots stay in the
    // saved mixed sequence.
    REQUIRE(model().moveDockEntry(idC, idFolder));
    QList<kdockw::DockEntry> mixed1 = original;
    mixed1.move(5, 1); // A, C, Folder, B, Sep, Spacer, D
    REQUIRE(mixed1.at(1).id == idC);
    settleAndCheck(mixed1, unpinned);

    // Repeat mixed reorders that change both the Task entry order and the
    // surrounding widgets, returning to the same state each time.
    QList<kdockw::DockEntry> mixed2 = mixed1;
    mixed2.move(1, 6); // A, Folder, B, Sep, Spacer, D, C
    for (int iteration = 0; iteration < 2; ++iteration) {
        REQUIRE(model().moveDockEntry(idC, idD));
        settleAndCheck(mixed2, unpinned);
        REQUIRE(model().moveDockEntry(idC, idFolder));
        settleAndCheck(mixed1, unpinned);
    }

    // Restore the original mixed order and verify the explicit return.
    REQUIRE(model().moveDockEntry(idC, idSpacer));
    settleAndCheck(original, unpinned);

    // A non-task widget reorder in combined mode leaves task rows intact.
    REQUIRE(model().moveDockEntry(idSep, idSpacer));
    QList<kdockw::DockEntry> widgetsMoved = original;
    widgetsMoved.move(3, 4); // A, Folder, B, Spacer, Sep, C, D
    settleAndCheck(widgetsMoved, unpinned);

    children.stop();
    REQUIRE(reaches({QStringLiteral("L0"), QStringLiteral("L1"), QStringLiteral("L2"), QStringLiteral("L3")}));
}

int main(int argc, char *argv[])
{
    if (argc > 1 && qstrcmp(argv[1], "--child") == 0) {
        if (argc != 4) {
            return 2;
        }
        return childMain(argc, argv);
    }

    QApplication application(argc, argv);
    return Catch::Session().run(argc, argv);
}
