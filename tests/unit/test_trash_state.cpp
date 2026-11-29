// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#include "models/trashstate.h"

#include <catch2/catch_test_macros.hpp>

#include <KConfig>
#include <KConfigGroup>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTemporaryFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace
{

/// Points XDG_CONFIG_HOME at a temporary directory so trashrc is a test file.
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

private:
    QTemporaryDir m_dir;
    QByteArray m_previous;
    bool m_hadPrevious;
};

/// Isolates the XDG data locations used by the installed-application checks.
class ScopedDataHome
{
public:
    ScopedDataHome()
        : m_previousHome(qgetenv("XDG_DATA_HOME"))
        , m_previousDirs(qgetenv("XDG_DATA_DIRS"))
        , m_hadPreviousHome(qEnvironmentVariableIsSet("XDG_DATA_HOME"))
        , m_hadPreviousDirs(qEnvironmentVariableIsSet("XDG_DATA_DIRS"))
    {
        const QString home = m_dir.filePath(QStringLiteral("home"));
        const QString system = m_dir.filePath(QStringLiteral("system"));
        QDir().mkpath(home + QStringLiteral("/applications"));
        QDir().mkpath(system + QStringLiteral("/applications"));
        qputenv("XDG_DATA_HOME", home.toLocal8Bit());
        qputenv("XDG_DATA_DIRS", system.toLocal8Bit());
    }
    ~ScopedDataHome()
    {
        if (m_hadPreviousHome) {
            qputenv("XDG_DATA_HOME", m_previousHome);
        } else {
            qunsetenv("XDG_DATA_HOME");
        }
        if (m_hadPreviousDirs) {
            qputenv("XDG_DATA_DIRS", m_previousDirs);
        } else {
            qunsetenv("XDG_DATA_DIRS");
        }
    }
    ScopedDataHome(const ScopedDataHome &) = delete;
    ScopedDataHome &operator=(const ScopedDataHome &) = delete;

    [[nodiscard]] QString home() const { return m_dir.filePath(QStringLiteral("home")); }
    [[nodiscard]] QString userApplications() const { return home() + QStringLiteral("/applications"); }
    [[nodiscard]] QString systemApplications() const
    {
        return m_dir.filePath(QStringLiteral("system")) + QStringLiteral("/applications");
    }

private:
    QTemporaryDir m_dir;
    QByteArray m_previousHome;
    QByteArray m_previousDirs;
    bool m_hadPreviousHome;
    bool m_hadPreviousDirs;
};

/// Writes trashrc the way the KIO trash worker does.
void writeTrashStatus(bool empty)
{
    KConfig config(QStringLiteral("trashrc"), KConfig::SimpleConfig);
    config.group(QStringLiteral("Status")).writeEntry("Empty", empty);
    config.sync();
}

QString writeFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return {};
    }
    file.write("fixture\n");
    file.close();
    return path;
}

} // namespace

TEST_CASE("Trash state is empty when trashrc does not exist yet", "[trash][dock-widgets]")
{
    const ScopedConfigHome home;
    const kdockw::TrashState trash;
    CHECK(trash.isEmpty());
}

TEST_CASE("Trash state reads and follows KIO's trashrc status", "[trash][dock-widgets]")
{
    const ScopedConfigHome home;
    writeTrashStatus(false);

    kdockw::TrashState trash;
    CHECK_FALSE(trash.isEmpty());

    QSignalSpy changed(&trash, &kdockw::TrashState::emptyChanged);
    writeTrashStatus(true);
    trash.refresh();
    CHECK(trash.isEmpty());
    CHECK(changed.count() == 1);

    trash.refresh();
    CHECK(changed.count() == 1); // no signal when the status did not change
}

TEST_CASE("Trash state notices trashrc rewrites without a manual refresh", "[trash][dock-widgets]")
{
    const ScopedConfigHome home;
    kdockw::TrashState trash;
    REQUIRE(trash.isEmpty());

    // trashrc is created by the first trash operation, then rewritten.
    writeTrashStatus(false);
    QTRY_VERIFY_WITH_TIMEOUT(!trash.isEmpty(), 5000);
    writeTrashStatus(true);
    QTRY_VERIFY_WITH_TIMEOUT(trash.isEmpty(), 5000);
}

TEST_CASE("Trash state follows an atomic trashrc replacement", "[trash][dock-widgets]")
{
    const ScopedConfigHome home;
    writeTrashStatus(false);
    kdockw::TrashState trash;
    REQUIRE_FALSE(trash.isEmpty());

    const QString path = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/trashrc");
    QSaveFile replacement(path);
    REQUIRE(replacement.open(QIODevice::WriteOnly));
    replacement.write("[Status]\nEmpty=true\n");
    REQUIRE(replacement.commit());

    QTRY_VERIFY_WITH_TIMEOUT(trash.isEmpty(), 5000);
}

TEST_CASE("Trash validation accepts user files and rejects application or remote URLs", "[trash][dock-widgets]")
{
    const ScopedDataHome dataHome;
    QTemporaryDir files;
    REQUIRE(files.isValid());

    const QString file = writeFile(files.filePath(QStringLiteral("note.txt")));
    const QString desktop = writeFile(files.filePath(QStringLiteral("user.desktop")));
    const QString folder = files.filePath(QStringLiteral("folder"));
    REQUIRE(!file.isEmpty());
    REQUIRE(!desktop.isEmpty());
    REQUIRE(QDir().mkpath(folder));

    const QString link = files.filePath(QStringLiteral("note-link"));
    REQUIRE(QFile::link(file, link));
    const QString brokenLink = files.filePath(QStringLiteral("broken-link"));
    REQUIRE(QFile::link(files.filePath(QStringLiteral("missing")), brokenLink));

    const QString installed = writeFile(dataHome.systemApplications() + QStringLiteral("/installed.desktop"));
    const QString userInstalled = writeFile(dataHome.userApplications() + QStringLiteral("/user-installed.desktop"));
    REQUIRE(QDir().mkpath(dataHome.home() + QStringLiteral("/Trash/files")));
    const QString homeTrashItem = writeFile(dataHome.home() + QStringLiteral("/Trash/files/old.txt"));
    REQUIRE(!installed.isEmpty());
    REQUIRE(!userInstalled.isEmpty());
    REQUIRE(!homeTrashItem.isEmpty());

    QTemporaryFile relativeFile(QDir::current().filePath(QStringLiteral("kdockw-trash-relative-XXXXXX")));
    REQUIRE(relativeFile.open());
    const QString relativeName = QFileInfo(relativeFile.fileName()).fileName();
    const QUrl relativeUrl(QStringLiteral("file:") + relativeName);

    const QUrl localFile = QUrl::fromLocalFile(file);
    const QUrl localDesktop = QUrl::fromLocalFile(desktop);
    const QUrl localFolder = QUrl::fromLocalFile(folder);

    CHECK(kdockw::TrashState::canTrashUrls({localFile}));
    CHECK(kdockw::TrashState::canTrashUrls({localDesktop}));
    CHECK(kdockw::TrashState::canTrashUrls({localFolder}));
    CHECK(kdockw::TrashState::canTrashUrls({QUrl::fromLocalFile(link)}));
    CHECK(kdockw::TrashState::canTrashUrls({QUrl::fromLocalFile(brokenLink)}));
    CHECK(kdockw::TrashState::canTrashUrls({localFile, localFolder, localDesktop}));

    CHECK_FALSE(kdockw::TrashState::canTrashUrls({}));
    CHECK_FALSE(kdockw::TrashState::canTrashUrls({QUrl::fromLocalFile(installed)}));
    CHECK_FALSE(kdockw::TrashState::canTrashUrls({QUrl::fromLocalFile(userInstalled)}));
    CHECK_FALSE(kdockw::TrashState::canTrashUrls({QUrl::fromLocalFile(homeTrashItem)}));
    CHECK_FALSE(kdockw::TrashState::canTrashUrls({QUrl(QStringLiteral("applications:org.kde.dolphin.desktop"))}));
    CHECK_FALSE(kdockw::TrashState::canTrashUrls({QUrl(QStringLiteral("trash:/0-old.txt"))}));
    CHECK_FALSE(kdockw::TrashState::canTrashUrls({QUrl(QStringLiteral("https://example.test/file"))}));
    CHECK_FALSE(kdockw::TrashState::canTrashUrls({QUrl(QStringLiteral("smb://server/share/file"))}));
    CHECK_FALSE(kdockw::TrashState::canTrashUrls({QUrl(QStringLiteral("file://server/share/file"))}));
    CHECK_FALSE(kdockw::TrashState::canTrashUrls({QUrl::fromLocalFile(files.filePath(QStringLiteral("missing.txt")))}));
    // A relative file: URL is rejected even though the file exists relative to
    // the test process CWD: KIO would resolve it in the worker's context.
    CHECK_FALSE(kdockw::TrashState::canTrashUrls({relativeUrl}));
    // One invalid URL rejects the whole request instead of silently dropping
    // part of the user's selection.
    CHECK_FALSE(kdockw::TrashState::canTrashUrls({localFile, QUrl(QStringLiteral("https://example.test/file"))}));
}

TEST_CASE("Trash move rejects invalid requests without starting an operation", "[trash][dock-widgets]")
{
    const ScopedDataHome dataHome;
    const ScopedConfigHome configHome;
    kdockw::TrashState trash;
    CHECK_FALSE(trash.moveToTrash({}));
    CHECK_FALSE(trash.moveToTrash({QUrl(QStringLiteral("applications:org.kde.dolphin.desktop"))}));
    CHECK_FALSE(trash.moveToTrash({QUrl(QStringLiteral("https://example.test/file"))}));
    CHECK_FALSE(trash.moveToTrash({QUrl(QStringLiteral("trash:/0-old.txt"))}));
}
