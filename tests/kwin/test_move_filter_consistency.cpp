// SPDX-FileCopyrightText: 2026 Krema Contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// DockModel::moveTask() must leave TasksModel consistent: a pinned
// running application appears exactly once, other pinned launchers keep
// their rows, unpinned tasks survive, and repeated reorders do not
// accumulate duplicates. Before DockModel refreshed the
// hideActivatedLaunchers filter after move() + syncLaunchers(), moving
// a running pinned app left its launcher row visible next to the
// window row and dropped a displaced launcher row (DND-ICON-REG-01).
//
// Must run under run-with-kwin.sh.

#include "models/dockmodel.h"

#include <taskmanager/abstracttasksmodel.h>
#include <taskmanager/tasksmodel.h>

#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMainWindow>
#include <QProcess>
#include <QStandardPaths>
#include <QTest>

#include <memory>
#include <vector>

namespace
{

using TaskManager::AbstractTasksModel;

constexpr int kTimeoutMs = 15000;
const QStringList kAppIds{QStringLiteral("kdockw-movefilter-a"), QStringLiteral("kdockw-movefilter-b"),
                          QStringLiteral("kdockw-movefilter-c")};

kdockw::DockModel &model()
{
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

// Row order as "L<n>" for pinned launcher n, "W<n>" for a window task
// backed by launcher n, and "W-1" for any other window task.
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
        QTest::qWait(500);
    }
    const QStringList actual = layout();
    UNSCOPED_INFO("expected " << expected.join(QLatin1Char(' ')).toStdString() << ", have " << actual.join(QLatin1Char(' ')).toStdString());
    return actual == expected;
}

bool installDesktopEntries()
{
    for (const QString &appId : kAppIds) {
        const QString path = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/applications/") + appId
            + QStringLiteral(".desktop");
        if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
            return false;
        }
        QFile desktop(path);
        if (!desktop.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            return false;
        }
        desktop.write(QStringLiteral("[Desktop Entry]\n"
                                     "Type=Application\n"
                                     "Name=%1\n"
                                     "Exec=true\n"
                                     "Icon=utilities-terminal\n")
                          .arg(appId)
                          .toUtf8());
    }
    return QProcess::execute(QStringLiteral("kbuildsycoca6"), {}) == 0;
}

class Children
{
public:
    ~Children()
    {
        for (const auto &process : m_processes) {
            process->kill();
            process->waitForFinished(kTimeoutMs);
        }
    }

    bool start(const QString &appId)
    {
        auto process = std::make_unique<QProcess>();
        process->start(QCoreApplication::applicationFilePath(), {QStringLiteral("--child"), appId, title(appId)});
        const bool started = process->waitForStarted(kTimeoutMs);
        m_processes.push_back(std::move(process));
        return started;
    }

private:
    std::vector<std::unique_ptr<QProcess>> m_processes;
};

void configure(bool separate)
{
    model().setSeparateLaunchers(separate);
    model().setPinnedLaunchers({launcher(kAppIds[0]), launcher(kAppIds[1]), launcher(kAppIds[2])});
}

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

} // namespace

TEST_CASE("Moving a running pinned app keeps exactly one row per application", "[move-filter]")
{
    REQUIRE(installDesktopEntries());
    configure(false);
    REQUIRE(reaches({QStringLiteral("L0"), QStringLiteral("L1"), QStringLiteral("L2")}));

    Children children;
    REQUIRE(children.start(kAppIds[0]));
    REQUIRE(children.start(kAppIds[2]));
    REQUIRE(children.start(QStringLiteral("kdockw-movefilter-unpinned")));
    REQUIRE(reaches({QStringLiteral("W0"), QStringLiteral("L1"), QStringLiteral("W2"), QStringLiteral("W-1")}));

    auto *tasks = model().tasksModel();
    const auto rowOfLauncher = [tasks](int launcherPos) {
        for (int row = 0; row < tasks->rowCount(); ++row) {
            if (tasks->launcherPosition(tasks->index(row, 0).data(AbstractTasksModel::LauncherUrlWithoutIcon).toUrl()) == launcherPos) {
                return row;
            }
        }
        return -1;
    };

    // Move the C window up to the front (the owner's drag direction):
    // exactly one row per application, launcher positions renumber.
    // The layout must already be consistent synchronously after moveTask:
    // a stale hideActivatedLaunchers filter shows up here, before any
    // asynchronous window update can heal it.
    REQUIRE(model().moveTask(2, 0));
    CHECK(layout() == QStringList{QStringLiteral("W0"), QStringLiteral("W1"), QStringLiteral("L2"), QStringLiteral("W-1")});
    CHECK(reaches({QStringLiteral("W0"), QStringLiteral("W1"), QStringLiteral("L2"), QStringLiteral("W-1")}));
    REQUIRE(model().moveTask(0, 2));
    CHECK(layout() == QStringList{QStringLiteral("W0"), QStringLiteral("L1"), QStringLiteral("W2"), QStringLiteral("W-1")});
    CHECK(reaches({QStringLiteral("W0"), QStringLiteral("L1"), QStringLiteral("W2"), QStringLiteral("W-1")}));

    // Move the running A window past the B launcher: exactly one A row, B
    // launcher intact, C window and the unpinned task untouched.
    REQUIRE(model().moveTask(0, 1));
    CHECK(layout() == QStringList{QStringLiteral("L0"), QStringLiteral("W1"), QStringLiteral("W2"), QStringLiteral("W-1")});
    CHECK(reaches({QStringLiteral("L0"), QStringLiteral("W1"), QStringLiteral("W2"), QStringLiteral("W-1")}));

    // Move it back, then repeat: no duplicates accumulate.
    REQUIRE(model().moveTask(rowOfLauncher(1), 0));
    CHECK(reaches({QStringLiteral("W0"), QStringLiteral("L1"), QStringLiteral("W2"), QStringLiteral("W-1")}));
    for (int i = 0; i < 3; ++i) {
        REQUIRE(model().moveTask(0, 1));
        CHECK(reaches({QStringLiteral("L0"), QStringLiteral("W1"), QStringLiteral("W2"), QStringLiteral("W-1")}));
        REQUIRE(model().moveTask(rowOfLauncher(1), 0));
        CHECK(reaches({QStringLiteral("W0"), QStringLiteral("L1"), QStringLiteral("W2"), QStringLiteral("W-1")}));
    }

    // A second window of the same app groups into one row; moving the
    // other pinned app afterwards must not duplicate or drop it.
    REQUIRE(children.start(kAppIds[0]));
    CHECK(QTest::qWaitFor([tasks] {
        for (int row = 0; row < tasks->rowCount(); ++row) {
            if (tasks->index(row, 0).data(AbstractTasksModel::IsGroupParent).toBool()
                && tasks->index(row, 0).data(AbstractTasksModel::ChildCount).toInt() == 2) {
                return true;
            }
        }
        return false;
    }, kTimeoutMs));
    CHECK(tasks->rowCount() == 4);
    REQUIRE(model().moveTask(rowOfLauncher(1), 2));
    // Launcher positions renumber with the new launcher order: A stays
    // first (grouped), C second, B third; the group must survive the move.
    CHECK(reaches({QStringLiteral("W0"), QStringLiteral("W1"), QStringLiteral("L2"), QStringLiteral("W-1")}));
    CHECK(tasks->rowCount() == 4);
    CHECK(QTest::qWaitFor([tasks] {
        for (int row = 0; row < tasks->rowCount(); ++row) {
            if (tasks->index(row, 0).data(AbstractTasksModel::IsGroupParent).toBool()
                && tasks->index(row, 0).data(AbstractTasksModel::ChildCount).toInt() == 2) {
                return true;
            }
        }
        return false;
    }, kTimeoutMs));
}

TEST_CASE("Moving a running pinned app across many launchers keeps one row per application", "[move-filter]")
{
    // Wider launcher list and a long upward move, matching the owner's
    // session shape (Kate window moved past several launcher rows).
    const QStringList apps{QStringLiteral("kdockw-movefilter-f0"), QStringLiteral("kdockw-movefilter-f1"),
                           QStringLiteral("kdockw-movefilter-f2"), QStringLiteral("kdockw-movefilter-f3"),
                           QStringLiteral("kdockw-movefilter-f4"), QStringLiteral("kdockw-movefilter-f5")};
    for (const QString &appId : apps) {
        const QString path = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/applications/") + appId
            + QStringLiteral(".desktop");
        REQUIRE(QDir().mkpath(QFileInfo(path).absolutePath()));
        QFile desktop(path);
        REQUIRE(desktop.open(QIODevice::WriteOnly | QIODevice::Truncate));
        REQUIRE(desktop.write(QStringLiteral("[Desktop Entry]\nType=Application\nName=%1\nExec=true\nIcon=utilities-terminal\n")
                                  .arg(appId)
                                  .toUtf8()) > 0);
    }
    REQUIRE(QProcess::execute(QStringLiteral("kbuildsycoca6"), {}) == 0);

    model().setSeparateLaunchers(false);
    QStringList launchers;
    for (const QString &appId : apps) {
        launchers.append(launcher(appId));
    }
    model().setPinnedLaunchers(launchers);
    REQUIRE(reaches({QStringLiteral("L0"), QStringLiteral("L1"), QStringLiteral("L2"),
                      QStringLiteral("L3"), QStringLiteral("L4"), QStringLiteral("L5")}));

    Children children;
    REQUIRE(children.start(apps[0]));
    REQUIRE(children.start(apps[5]));
    REQUIRE(reaches({QStringLiteral("W0"), QStringLiteral("L1"), QStringLiteral("L2"),
                      QStringLiteral("L3"), QStringLiteral("L4"), QStringLiteral("W5")}));

    // Move the last window to the front, synchronously checking consistency.
    REQUIRE(model().moveTask(5, 0));
    CHECK(layout() == QStringList{QStringLiteral("W0"), QStringLiteral("W1"), QStringLiteral("L2"),
                                   QStringLiteral("L3"), QStringLiteral("L4"), QStringLiteral("L5")});
    CHECK(reaches({QStringLiteral("W0"), QStringLiteral("W1"), QStringLiteral("L2"),
                   QStringLiteral("L3"), QStringLiteral("L4"), QStringLiteral("L5")}));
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
