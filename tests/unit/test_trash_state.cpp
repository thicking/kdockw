// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#include "models/trashstate.h"

#include "app/application.h"

#include <catch2/catch_test_macros.hpp>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>
#include <KJob>
#include <KIO/Global>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTemporaryFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace kdockw
{
class TrashStateTestPeer
{
public:
    static void addMoveJob(TrashState &state, QPointer<KJob> job) { state.m_moveJobs.append(job); }
    static void setEmptyJob(TrashState &state, QPointer<KJob> job) { state.m_emptyJob = job; }
    static void finishMove(TrashState &state, QPointer<KJob> job, int error, const QString &text)
    {
        state.handleMoveResult(job, error, text);
    }
    static void finishEmpty(TrashState &state, QPointer<KJob> job, int error, const QString &text)
    {
        state.handleEmptyResult(job, error, text);
    }
    static bool hasMoveJobs(const TrashState &state) { return !state.m_moveJobs.isEmpty(); }
    static bool hasEmptyJob(const TrashState &state) { return !state.m_emptyJob.isNull(); }
};
} // namespace kdockw

namespace
{

class FakeJob : public KJob
{
public:
    explicit FakeJob(QObject *parent = nullptr)
        : KJob(parent)
    {
    }

    void start() override { }
};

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

class ScopedEnvironmentValue
{
public:
    ScopedEnvironmentValue(const char *name, const QByteArray &value)
        : m_name(name)
        , m_previous(qgetenv(name))
        , m_hadPrevious(qEnvironmentVariableIsSet(name))
    {
        qputenv(name, value);
    }

    ~ScopedEnvironmentValue()
    {
        if (m_hadPrevious) {
            qputenv(m_name.constData(), m_previous);
        } else {
            qunsetenv(m_name.constData());
        }
    }

    ScopedEnvironmentValue(const ScopedEnvironmentValue &) = delete;
    ScopedEnvironmentValue &operator=(const ScopedEnvironmentValue &) = delete;

private:
    QByteArray m_name;
    QByteArray m_previous;
    bool m_hadPrevious = false;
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

#ifdef KDOCKW_DIAGNOSTIC_BUILD
/// Creates an explicit fixture root and diagnostic store in a temporary
/// directory and points the diagnostic environment at them for one test.
class ScopedDiagnosticTrash
{
public:
    ScopedDiagnosticTrash()
        : m_previousTrash(qgetenv("KDOCKW_DIAGNOSTIC_TRASH"))
        , m_previousFixture(qgetenv("KDOCKW_DIAGNOSTIC_TRASH_FIXTURE_ROOT"))
        , m_previousStore(qgetenv("KDOCKW_DIAGNOSTIC_TRASH_STORE"))
        , m_hadTrash(qEnvironmentVariableIsSet("KDOCKW_DIAGNOSTIC_TRASH"))
        , m_hadFixture(qEnvironmentVariableIsSet("KDOCKW_DIAGNOSTIC_TRASH_FIXTURE_ROOT"))
        , m_hadStore(qEnvironmentVariableIsSet("KDOCKW_DIAGNOSTIC_TRASH_STORE"))
    {
        if (!m_dir.isValid()) {
            return;
        }
        m_fixtureRoot = m_dir.filePath(QStringLiteral("fixtures"));
        m_storeRoot = m_dir.filePath(QStringLiteral("store"));
        m_outsideRoot = m_dir.filePath(QStringLiteral("outside"));
        QDir().mkpath(m_fixtureRoot + QStringLiteral("/folder"));
        QDir().mkpath(m_storeRoot + QStringLiteral("/files"));
        QDir().mkpath(m_outsideRoot);
        qputenv("KDOCKW_DIAGNOSTIC_TRASH", "1");
        qputenv("KDOCKW_DIAGNOSTIC_TRASH_FIXTURE_ROOT", m_fixtureRoot.toUtf8());
        qputenv("KDOCKW_DIAGNOSTIC_TRASH_STORE", m_storeRoot.toUtf8());
    }

    ~ScopedDiagnosticTrash()
    {
        unlockStore();
        restore("KDOCKW_DIAGNOSTIC_TRASH", m_previousTrash, m_hadTrash);
        restore("KDOCKW_DIAGNOSTIC_TRASH_FIXTURE_ROOT", m_previousFixture, m_hadFixture);
        restore("KDOCKW_DIAGNOSTIC_TRASH_STORE", m_previousStore, m_hadStore);
    }

    ScopedDiagnosticTrash(const ScopedDiagnosticTrash &) = delete;
    ScopedDiagnosticTrash &operator=(const ScopedDiagnosticTrash &) = delete;

    [[nodiscard]] bool isValid() const { return m_dir.isValid(); }
    [[nodiscard]] QString fixtureRoot() const { return m_fixtureRoot; }
    [[nodiscard]] QString storeRoot() const { return m_storeRoot; }
    [[nodiscard]] QString outsideRoot() const { return m_outsideRoot; }

    QString writeFixture(const QString &relative)
    {
        const QString path = m_fixtureRoot + QLatin1Char('/') + relative;
        QDir().mkpath(QFileInfo(path).absolutePath());
        return writeFile(path);
    }

    QString writeOutside(const QString &name)
    {
        return writeFile(m_outsideRoot + QLatin1Char('/') + name);
    }

    QStringList storeEntries() const
    {
        return QDir(m_storeRoot + QStringLiteral("/files"))
            .entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    }

    void setStorePath(const QString &path) { qputenv("KDOCKW_DIAGNOSTIC_TRASH_STORE", path.toUtf8()); }

    bool lockStore()
    {
        return QFile::setPermissions(m_storeRoot + QStringLiteral("/files"),
                                     QFileDevice::ReadOwner | QFileDevice::ExeOwner);
    }

    void unlockStore()
    {
        if (!m_storeRoot.isEmpty()) {
            (void)QFile::setPermissions(m_storeRoot + QStringLiteral("/files"),
                                        QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        }
    }

    QString writeStoreItem(const QString &name)
    {
        return writeFile(m_storeRoot + QStringLiteral("/files/") + name);
    }

private:
    static void restore(const char *name, const QByteArray &previous, bool wasSet)
    {
        if (wasSet) {
            qputenv(name, previous);
        } else {
            qunsetenv(name);
        }
    }

    QTemporaryDir m_dir;
    QString m_fixtureRoot;
    QString m_storeRoot;
    QString m_outsideRoot;
    QByteArray m_previousTrash;
    QByteArray m_previousFixture;
    QByteArray m_previousStore;
    bool m_hadTrash = false;
    bool m_hadFixture = false;
    bool m_hadStore = false;
};
#endif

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
    const ScopedConfigHome configHome;
    const ScopedDataHome dataHome;
    kdockw::TrashState trash;
    QTemporaryDir files;
    REQUIRE(files.isValid());

    const QString file = writeFile(files.filePath(QStringLiteral("note.txt")));
    const QString desktop = writeFile(files.filePath(QStringLiteral("user.desktop")));
    const QString folder = files.filePath(QStringLiteral("folder"));
    const QString unicode = writeFile(files.filePath(QStringLiteral("привет мир.txt")));
    REQUIRE(!file.isEmpty());
    REQUIRE(!desktop.isEmpty());
    REQUIRE(!unicode.isEmpty());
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
    const QUrl localhostFile(QStringLiteral("file://localhost") + file);
    const QString spacedFile = files.filePath(QStringLiteral("note space.txt"));
    writeFile(spacedFile);
    const QUrl encodedFile(QStringLiteral("file://")
                           + QString::fromLatin1(QUrl::toPercentEncoding(spacedFile, QByteArrayLiteral("/"))));

    CHECK(trash.canTrashUrls({localFile}));
    CHECK(trash.canTrashUrls({localhostFile}));
    CHECK(trash.canTrashUrls({encodedFile}));
    CHECK(trash.canTrashUrls({QUrl::fromLocalFile(unicode)}));
    CHECK(trash.canTrashUrls({localDesktop}));
    CHECK(trash.canTrashUrls({localFolder}));
    CHECK(trash.canTrashUrls({QUrl::fromLocalFile(link)}));
    CHECK(trash.canTrashUrls({QUrl::fromLocalFile(brokenLink)}));
    CHECK(trash.canTrashUrls({localFile, localFolder, localDesktop}));

    CHECK_FALSE(trash.canTrashUrls({}));
    CHECK_FALSE(trash.canTrashUrls({QUrl::fromLocalFile(installed)}));
    CHECK_FALSE(trash.canTrashUrls({QUrl::fromLocalFile(userInstalled)}));
    CHECK_FALSE(trash.canTrashUrls({QUrl::fromLocalFile(homeTrashItem)}));
    CHECK_FALSE(trash.canTrashUrls({QUrl(QStringLiteral("applications:org.kde.dolphin.desktop"))}));
    CHECK_FALSE(trash.canTrashUrls({QUrl(QStringLiteral("trash:/0-old.txt"))}));
    CHECK_FALSE(trash.canTrashUrls({QUrl(QStringLiteral("https://example.test/file"))}));
    CHECK_FALSE(trash.canTrashUrls({QUrl(QStringLiteral("smb://server/share/file"))}));
    CHECK_FALSE(trash.canTrashUrls({QUrl(QStringLiteral("file://server/share/file"))}));
    CHECK_FALSE(trash.canTrashUrls({QUrl::fromLocalFile(files.filePath(QStringLiteral("missing.txt")))}));
    // A relative file: URL is rejected even though the file exists relative to
    // the test process CWD: KIO would resolve it in the worker's context.
    CHECK_FALSE(trash.canTrashUrls({relativeUrl}));
    // One invalid URL rejects the whole request instead of silently dropping
    // part of the user's selection.
    CHECK_FALSE(trash.canTrashUrls({localFile, QUrl(QStringLiteral("https://example.test/file"))}));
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


TEST_CASE("Diagnostic Trash moves and empties only its isolated store", "[trash][diagnostic]")
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    ScopedDiagnosticTrash diagnostic;
    REQUIRE(diagnostic.isValid());
    kdockw::TrashState trash;
    CHECK(trash.diagnosticBackendActive());
    CHECK(trash.diagnosticBackendReady());
    CHECK(trash.isEmpty());

    const QString file = diagnostic.writeFixture(QStringLiteral("note.txt"));
    REQUIRE(!file.isEmpty());
    CHECK(trash.canTrashUrls({QUrl::fromLocalFile(file)}));
    CHECK(trash.moveToTrash({QUrl::fromLocalFile(file)}));
    CHECK_FALSE(QFileInfo::exists(file));
    CHECK_FALSE(trash.isEmpty());
    CHECK(diagnostic.storeEntries().size() == 1);

    trash.setConfirmationPresenterForTesting([] {
        return true;
    });
    trash.emptyTrash();
    CHECK(trash.isEmpty());
    CHECK(diagnostic.storeEntries().isEmpty());
    CHECK(QFileInfo(diagnostic.storeRoot() + QStringLiteral("/files")).isDir());
#else
    SUCCEED("Diagnostic Trash backend is compiled only in diagnostic builds");
#endif
}

TEST_CASE("Diagnostic Trash rejects fixture-root escape and keeps symlink targets", "[trash][diagnostic]")
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    ScopedDiagnosticTrash diagnostic;
    REQUIRE(diagnostic.isValid());
    kdockw::TrashState trash;
    REQUIRE(trash.diagnosticBackendReady());

    const QString outside = diagnostic.writeOutside(QStringLiteral("outside.txt"));
    REQUIRE(!outside.isEmpty());
    const QString escape = diagnostic.fixtureRoot() + QStringLiteral("/../outside/outside.txt");
    CHECK_FALSE(trash.canTrashUrls({QUrl::fromLocalFile(escape)}));
    CHECK_FALSE(trash.moveToTrash({QUrl::fromLocalFile(escape)}));
    CHECK(QFileInfo::exists(outside));

    const QString link = diagnostic.fixtureRoot() + QStringLiteral("/outside-link");
    REQUIRE(QFile::link(outside, link));
    CHECK(trash.canTrashUrls({QUrl::fromLocalFile(link)}));
    CHECK(trash.moveToTrash({QUrl::fromLocalFile(link)}));
    CHECK_FALSE(QFileInfo::exists(link));
    CHECK(QFileInfo::exists(outside));

    // Emptying the diagnostic store must remove the stored link, never its
    // external target.
    trash.setConfirmationPresenterForTesting([] {
        return true;
    });
    trash.emptyTrash();
    CHECK(trash.isEmpty());
    CHECK(QFileInfo::exists(outside));
#else
    SUCCEED("Diagnostic Trash backend is compiled only in diagnostic builds");
#endif
}

TEST_CASE("Diagnostic Trash fails closed when the store root is a symlink", "[trash][diagnostic]")
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    ScopedDiagnosticTrash diagnostic;
    REQUIRE(diagnostic.isValid());
    const QString linkStore = diagnostic.outsideRoot() + QStringLiteral("/store-link");
    REQUIRE(QFile::link(diagnostic.storeRoot(), linkStore));
    diagnostic.setStorePath(linkStore);

    kdockw::TrashState trash;
    CHECK(trash.diagnosticBackendActive());
    CHECK_FALSE(trash.diagnosticBackendReady());

    QList<QString> messages;
    trash.setErrorPresenterForTesting([&messages](const QString &message) {
        messages.append(message);
    });
    const QString file = diagnostic.writeFixture(QStringLiteral("blocked.txt"));
    REQUIRE(!file.isEmpty());
    CHECK_FALSE(trash.canTrashUrls({QUrl::fromLocalFile(file)}));
    CHECK_FALSE(trash.moveToTrash({QUrl::fromLocalFile(file)}));
    CHECK(QFileInfo::exists(file));
    QCoreApplication::processEvents();
    CHECK(!messages.isEmpty());
#else
    SUCCEED("Diagnostic Trash backend is compiled only in diagnostic builds");
#endif
}

TEST_CASE("A diagnostic session without Trash paths fails closed", "[trash][diagnostic]")
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    const ScopedEnvironmentValue session("KDOCKW_DIAGNOSTIC_SESSION", QByteArrayLiteral("1"));
    const ScopedEnvironmentValue trashMode("KDOCKW_DIAGNOSTIC_TRASH", QByteArrayLiteral("1"));
    const ScopedEnvironmentValue fixtureRoot("KDOCKW_DIAGNOSTIC_TRASH_FIXTURE_ROOT", QByteArray{});
    const ScopedEnvironmentValue storeRoot("KDOCKW_DIAGNOSTIC_TRASH_STORE", QByteArray{});
    kdockw::TrashState trash;
    CHECK(trash.diagnosticBackendActive());
    CHECK_FALSE(trash.diagnosticBackendReady());
    CHECK_FALSE(trash.moveToTrash({QUrl::fromLocalFile(QStringLiteral("/tmp/does-not-matter"))}));
#else
    SUCCEED("Diagnostic fail-closed behavior is compiled only in diagnostic builds");
#endif
}

TEST_CASE("Production builds ignore diagnostic Trash environment variables", "[trash][diagnostic]")
{
#ifndef KDOCKW_DIAGNOSTIC_BUILD
    const ScopedConfigHome configHome;
    const ScopedDataHome dataHome;
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const QString fixture = directory.filePath(QStringLiteral("fixtures"));
    const QString store = directory.filePath(QStringLiteral("store"));
    REQUIRE(QDir().mkpath(fixture));
    REQUIRE(QDir().mkpath(store + QStringLiteral("/files")));

    const ScopedEnvironmentValue trashMode("KDOCKW_DIAGNOSTIC_TRASH", QByteArrayLiteral("1"));
    const ScopedEnvironmentValue fixtureRoot("KDOCKW_DIAGNOSTIC_TRASH_FIXTURE_ROOT", fixture.toUtf8());
    const ScopedEnvironmentValue storeRoot("KDOCKW_DIAGNOSTIC_TRASH_STORE", store.toUtf8());
    kdockw::TrashState trash;
    CHECK_FALSE(trash.diagnosticBackendActive());
    CHECK_FALSE(trash.diagnosticBackendReady());
#else
    SUCCEED("Production behavior is checked only in production builds");
#endif
}

TEST_CASE("Trash result accounting completes before error presentation", "[trash][reentrancy]")
{
    const ScopedConfigHome configHome;
    kdockw::TrashState trash;
    QList<QString> messages;
    trash.setErrorPresenterForTesting([&messages](const QString &message) {
        messages.append(message);
    });

    FakeJob moveJob;
    kdockw::TrashStateTestPeer::addMoveJob(trash, &moveJob);
    kdockw::TrashStateTestPeer::finishMove(trash, &moveJob, KIO::ERR_CANNOT_DELETE, QStringLiteral("move failed"));
    CHECK_FALSE(kdockw::TrashStateTestPeer::hasMoveJobs(trash));
    CHECK(messages.isEmpty());
    QCoreApplication::processEvents();
    REQUIRE(messages.size() == 1);

    FakeJob emptyJob;
    kdockw::TrashStateTestPeer::setEmptyJob(trash, &emptyJob);
    kdockw::TrashStateTestPeer::finishEmpty(trash, &emptyJob, KIO::ERR_CANNOT_DELETE, QStringLiteral("empty failed"));
    CHECK_FALSE(kdockw::TrashStateTestPeer::hasEmptyJob(trash));
    CHECK(messages.size() == 1);
    QCoreApplication::processEvents();
    REQUIRE(messages.size() == 2);

    FakeJob cancelledMove;
    kdockw::TrashStateTestPeer::addMoveJob(trash, &cancelledMove);
    kdockw::TrashStateTestPeer::finishMove(trash, &cancelledMove, KIO::ERR_USER_CANCELED, QStringLiteral("cancelled"));
    QCoreApplication::processEvents();
    CHECK(messages.size() == 2);

    FakeJob killedEmpty;
    kdockw::TrashStateTestPeer::setEmptyJob(trash, &killedEmpty);
    kdockw::TrashStateTestPeer::finishEmpty(trash, &killedEmpty, KJob::KilledJobError, QStringLiteral("killed"));
    QCoreApplication::processEvents();
    CHECK(messages.size() == 2);
}

TEST_CASE("Diagnostic Empty Trash requires confirmation and empties only after it", "[trash][diagnostic]")
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    ScopedDiagnosticTrash diagnostic;
    REQUIRE(diagnostic.isValid());
    kdockw::TrashState trash;
    REQUIRE(trash.diagnosticBackendReady());
    REQUIRE(!diagnostic.writeStoreItem(QStringLiteral("item.txt")).isEmpty());
    trash.refresh();
    REQUIRE_FALSE(trash.isEmpty());

    int confirmations = 0;
    trash.setConfirmationPresenterForTesting([&confirmations] {
        ++confirmations;
        return true;
    });
    trash.emptyTrash();
    CHECK(confirmations == 1);
    CHECK(trash.isEmpty());
    CHECK(diagnostic.storeEntries().isEmpty());
#else
    SUCCEED("Diagnostic Trash backend is compiled only in diagnostic builds");
#endif
}

TEST_CASE("Cancelling the diagnostic Empty Trash confirmation keeps the store", "[trash][diagnostic]")
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    ScopedDiagnosticTrash diagnostic;
    REQUIRE(diagnostic.isValid());
    kdockw::TrashState trash;
    REQUIRE(!diagnostic.writeStoreItem(QStringLiteral("item.txt")).isEmpty());
    trash.refresh();
    REQUIRE_FALSE(trash.isEmpty());

    int confirmations = 0;
    trash.setConfirmationPresenterForTesting([&confirmations] {
        ++confirmations;
        return false;
    });
    trash.emptyTrash();
    CHECK(confirmations == 1);
    CHECK_FALSE(trash.isEmpty());
    CHECK(diagnostic.storeEntries().size() == 1);
#else
    SUCCEED("Diagnostic Trash backend is compiled only in diagnostic builds");
#endif
}

TEST_CASE("Diagnostic Empty Trash ignores a reentrant confirmation request", "[trash][diagnostic]")
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    ScopedDiagnosticTrash diagnostic;
    REQUIRE(diagnostic.isValid());
    kdockw::TrashState trash;
    REQUIRE(!diagnostic.writeStoreItem(QStringLiteral("item.txt")).isEmpty());
    trash.refresh();
    REQUIRE_FALSE(trash.isEmpty());

    int confirmations = 0;
    trash.setConfirmationPresenterForTesting([&] {
        ++confirmations;
        // Simulate a queued/menu invocation while the modal confirmation is
        // still open. It must not open a second dialog or empty twice.
        trash.emptyTrash();
        return true;
    });
    trash.emptyTrash();
    CHECK(confirmations == 1);
    CHECK(trash.isEmpty());
    CHECK(diagnostic.storeEntries().isEmpty());
#else
    SUCCEED("Diagnostic Trash backend is compiled only in diagnostic builds");
#endif
}

TEST_CASE("Diagnostic Empty Trash does not confirm an already empty store", "[trash][diagnostic]")
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    ScopedDiagnosticTrash diagnostic;
    REQUIRE(diagnostic.isValid());
    kdockw::TrashState trash;
    REQUIRE(trash.isEmpty());

    int confirmations = 0;
    trash.setConfirmationPresenterForTesting([&confirmations] {
        ++confirmations;
        return true;
    });
    trash.emptyTrash();
    CHECK(confirmations == 0);
#else
    SUCCEED("Diagnostic Trash backend is compiled only in diagnostic builds");
#endif
}

TEST_CASE("Diagnostic Trash errors keep localized placeholders and never leak I18N markers", "[trash][i18n]")
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    ScopedDiagnosticTrash diagnostic;
    REQUIRE(diagnostic.isValid());
    kdockw::Application::applyLanguagePreference(QStringLiteral("ru"));

    kdockw::TrashState trash;
    REQUIRE(trash.diagnosticBackendReady());
    QList<QString> messages;
    trash.setErrorPresenterForTesting([&messages](const QString &message) {
        messages.append(message);
    });

    const QString lockedFile = diagnostic.writeFixture(QStringLiteral("locked.txt"));
    REQUIRE(!lockedFile.isEmpty());
    REQUIRE(diagnostic.lockStore());
    CHECK_FALSE(trash.moveToTrash({QUrl::fromLocalFile(lockedFile)}));
    QCoreApplication::processEvents();
    REQUIRE(messages.size() == 1);
    CAPTURE(messages.constFirst());
    CHECK(messages.constFirst().contains(QStringLiteral("Не удалось переместить")));
    CHECK_FALSE(messages.constFirst().contains(QStringLiteral("I18N_ARGUMENT_MISSING")));
    CHECK(QFileInfo::exists(lockedFile));
    diagnostic.unlockStore();

    messages.clear();
    REQUIRE(!diagnostic.writeStoreItem(QStringLiteral("stored.txt")).isEmpty());
    trash.refresh();
    REQUIRE_FALSE(trash.isEmpty());
    trash.setConfirmationPresenterForTesting([] {
        return true;
    });
    REQUIRE(diagnostic.lockStore());
    trash.emptyTrash();
    QCoreApplication::processEvents();
    REQUIRE(messages.size() == 1);
    CAPTURE(messages.constFirst());
    CHECK(messages.constFirst().contains(QStringLiteral("Не удалось удалить")));
    CHECK_FALSE(messages.constFirst().contains(QStringLiteral("I18N_ARGUMENT_MISSING")));
    diagnostic.unlockStore();

    // English source strings must also substitute the same placeholder.
    kdockw::Application::applyLanguagePreference(QStringLiteral("en"));
    messages.clear();
    const QString englishFile = diagnostic.writeFixture(QStringLiteral("english.txt"));
    REQUIRE(!englishFile.isEmpty());
    REQUIRE(diagnostic.lockStore());
    CHECK_FALSE(trash.moveToTrash({QUrl::fromLocalFile(englishFile)}));
    QCoreApplication::processEvents();
    REQUIRE(messages.size() == 1);
    CHECK(messages.constFirst().contains(QStringLiteral("Could not move")));
    CHECK_FALSE(messages.constFirst().contains(QStringLiteral("I18N_ARGUMENT_MISSING")));
    diagnostic.unlockStore();
    kdockw::Application::applyLanguagePreference(QStringLiteral("system"));
#else
    SUCCEED("Diagnostic Trash backend is compiled only in diagnostic builds");
#endif
}
