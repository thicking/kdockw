// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#include "models/downloadprogresssource.h"
#include "models/downloadsstackmodel.h"

#include <KIO/Global>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{

class FakeProgressSource final : public kdockw::DownloadProgressSource
{
public:
    QVariantList entries;

    [[nodiscard]] QVariantList visibleProgressEntries() const override
    {
        return entries;
    }

    [[nodiscard]] QObject *progressNotifier() override
    {
        return nullptr;
    }
};

void writeFile(const QString &path, const QByteArray &contents = QByteArrayLiteral("data"))
{
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    REQUIRE(file.write(contents) == contents.size());
    file.close();
}

[[nodiscard]] QStringList modelNames(const kdockw::DownloadsStackModel &model)
{
    QStringList names;
    for (int row = 0; row < model.rowCount(); ++row) {
        names.append(model.data(model.index(row, 0), Qt::DisplayRole).toString());
    }
    return names;
}

void waitForInitialScan(kdockw::DownloadsStackModel &model, QSignalSpy &loadingSpy)
{
    QTRY_VERIFY_WITH_TIMEOUT(loadingSpy.count() >= 2, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(model.loading(), false, 5000);
}

} // namespace

TEST_CASE("Downloads stack lists existing files, empty folders, and live directory changes", "[downloads-stack]")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    writeFile(directory.filePath(QStringLiteral("a.txt")));
    writeFile(directory.filePath(QStringLiteral("b.txt")));
    REQUIRE(QDir(directory.path()).mkpath(QStringLiteral("Folder")));

    kdockw::DownloadsStackModel model;
    QSignalSpy loadingSpy(&model, &kdockw::DownloadsStackModel::loadingChanged);
    model.setDirectoryPath(directory.path());
    waitForInitialScan(model, loadingSpy);

    CHECK(model.directoryExists());
    CHECK(model.count() == 3);
    CHECK(modelNames(model).contains(QStringLiteral("Folder")));
    CHECK(modelNames(model).contains(QStringLiteral("a.txt")));
    CHECK(modelNames(model).contains(QStringLiteral("b.txt")));
    const int folderRow = modelNames(model).indexOf(QStringLiteral("Folder"));
    REQUIRE(folderRow >= 0);
    CHECK(model.data(model.index(folderRow, 0), kdockw::DownloadsStackModel::IsDirectoryRole).toBool());
    CHECK(model.data(model.index(folderRow, 0), kdockw::DownloadsStackModel::IconNameRole).toString()
          == KIO::iconNameForUrl(QUrl::fromLocalFile(directory.filePath(QStringLiteral("Folder")))));

    writeFile(directory.filePath(QStringLiteral("new.txt")));
    QTRY_COMPARE_WITH_TIMEOUT(model.count(), 4, 5000);
    CHECK(modelNames(model).contains(QStringLiteral("new.txt")));

    REQUIRE(QFile::remove(directory.filePath(QStringLiteral("b.txt"))));
    QTRY_COMPARE_WITH_TIMEOUT(model.count(), 3, 5000);
    CHECK_FALSE(modelNames(model).contains(QStringLiteral("b.txt")));

    REQUIRE(QFile::rename(directory.filePath(QStringLiteral("a.txt")),
                          directory.filePath(QStringLiteral("renamed.txt"))));
    QTRY_VERIFY_WITH_TIMEOUT(modelNames(model).contains(QStringLiteral("renamed.txt")), 5000);
    CHECK_FALSE(modelNames(model).contains(QStringLiteral("a.txt")));

    QTemporaryDir emptyDirectory;
    REQUIRE(emptyDirectory.isValid());
    QSignalSpy secondLoadingSpy(&model, &kdockw::DownloadsStackModel::loadingChanged);
    model.setDirectoryPath(emptyDirectory.path());
    waitForInitialScan(model, secondLoadingSpy);
    CHECK(model.directoryExists());
    CHECK(model.count() == 0);
    CHECK(model.stackItems().isEmpty());
}

TEST_CASE("Downloads stack sorts by added, name, modification, and type", "[downloads-stack]")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    writeFile(directory.filePath(QStringLiteral("10.txt")));
    writeFile(directory.filePath(QStringLiteral("2.txt")));
    writeFile(directory.filePath(QStringLiteral("photo.png")));
    REQUIRE(QDir(directory.path()).mkpath(QStringLiteral("Folder")));

    const QDateTime oldTime(QDate(2020, 1, 1), QTime(12, 0), QTimeZone::UTC);
    const QDateTime photoTime(QDate(2022, 1, 1), QTime(12, 0), QTimeZone::UTC);
    const QDateTime newTime(QDate(2024, 1, 1), QTime(12, 0), QTimeZone::UTC);
    {
        QFile oldFile(directory.filePath(QStringLiteral("10.txt")));
        REQUIRE(oldFile.open(QIODevice::ReadWrite));
        CHECK(oldFile.setFileTime(oldTime, QFileDevice::FileModificationTime));
    }
    {
        QFile photoFile(directory.filePath(QStringLiteral("photo.png")));
        REQUIRE(photoFile.open(QIODevice::ReadWrite));
        CHECK(photoFile.setFileTime(photoTime, QFileDevice::FileModificationTime));
    }
    {
        QFile newFile(directory.filePath(QStringLiteral("2.txt")));
        REQUIRE(newFile.open(QIODevice::ReadWrite));
        CHECK(newFile.setFileTime(newTime, QFileDevice::FileModificationTime));
    }

    kdockw::DownloadsStackModel model;
    QSignalSpy loadingSpy(&model, &kdockw::DownloadsStackModel::loadingChanged);
    model.setDirectoryPath(directory.path());
    waitForInitialScan(model, loadingSpy);

    model.setSortMode(kdockw::DownloadsStackModel::Name);
    const QStringList byName = modelNames(model);
    INFO("Name order: " << byName.join(QStringLiteral(", ")).toStdString());
    REQUIRE(byName.size() == 4);
    CHECK(byName.at(0) == QStringLiteral("Folder"));
    CHECK(byName.at(1) == QStringLiteral("2.txt"));
    CHECK(byName.at(2) == QStringLiteral("10.txt"));
    CHECK(byName.at(3) == QStringLiteral("photo.png"));

    model.setSortMode(kdockw::DownloadsStackModel::ModifiedFirst);
    const QStringList byModified = modelNames(model);
    INFO("Modified order: " << byModified.join(QStringLiteral(", ")).toStdString());
    REQUIRE(byModified.size() == 4);
    CHECK(byModified.at(0) == QStringLiteral("Folder"));
    CHECK(byModified.at(1) == QStringLiteral("2.txt"));
    CHECK(byModified.at(2) == QStringLiteral("photo.png"));
    CHECK(byModified.at(3) == QStringLiteral("10.txt"));

    model.setSortMode(kdockw::DownloadsStackModel::Type);
    const QStringList byType = modelNames(model);
    REQUIRE(byType.size() == 4);
    CHECK(byType.at(0) == QStringLiteral("Folder"));
    CHECK(byType.at(1) == QStringLiteral("photo.png"));
    CHECK(byType.at(2) == QStringLiteral("2.txt"));
    CHECK(byType.at(3) == QStringLiteral("10.txt"));

    // A file added while the model is running is treated as new even when the
    // filesystem exposes no usable creation time.
    writeFile(directory.filePath(QStringLiteral("zzz-new.txt")));
    QTRY_COMPARE_WITH_TIMEOUT(model.count(), 5, 5000);
    model.setSortMode(kdockw::DownloadsStackModel::AddedFirst);
    QTRY_COMPARE_WITH_TIMEOUT(modelNames(model).value(0), QStringLiteral("zzz-new.txt"), 5000);
    CHECK(model.data(model.index(0, 0), kdockw::DownloadsStackModel::AddedTimeReliableRole).toBool());
}

TEST_CASE("Downloads stack detects completion, cancellation, and never repeats one animation", "[downloads-stack]")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    kdockw::DownloadsStackModel model;
    QSignalSpy loadingSpy(&model, &kdockw::DownloadsStackModel::loadingChanged);
    QSignalSpy completionSpy(&model, &kdockw::DownloadsStackModel::downloadCompleted);
    model.setDirectoryPath(directory.path());
    waitForInitialScan(model, loadingSpy);
    CHECK(completionSpy.isEmpty());

    writeFile(directory.filePath(QStringLiteral("report.pdf.part")));
    QTRY_VERIFY_WITH_TIMEOUT(model.activeDownload(), 5000);
    CHECK(model.count() == 0);
    CHECK_FALSE(model.progressKnown());
    CHECK(model.activeDownloadCount() == 1);

    REQUIRE(QFile::rename(directory.filePath(QStringLiteral("report.pdf.part")),
                          directory.filePath(QStringLiteral("report.pdf"))));
    QTRY_COMPARE_WITH_TIMEOUT(model.count(), 1, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(completionSpy.count(), 1, 5000);
    CHECK(modelNames(model).constFirst() == QStringLiteral("report.pdf"));
    CHECK_FALSE(model.activeDownload());

    model.refresh();
    QTest::qWait(500);
    CHECK(completionSpy.count() == 1);

    writeFile(directory.filePath(QStringLiteral("cancelled.zip.part")));
    QTRY_VERIFY_WITH_TIMEOUT(model.activeDownload(), 5000);
    REQUIRE(QFile::remove(directory.filePath(QStringLiteral("cancelled.zip.part"))));
    QTRY_VERIFY_WITH_TIMEOUT(!model.activeDownload(), 5000);
    QTRY_COMPARE_WITH_TIMEOUT(model.count(), 1, 5000);
    CHECK(completionSpy.count() == 1);

    writeFile(directory.filePath(QStringLiteral("existing.dat")), QByteArrayLiteral("old"));
    QTRY_COMPARE_WITH_TIMEOUT(model.count(), 2, 5000);
    writeFile(directory.filePath(QStringLiteral("existing.dat.part")), QByteArrayLiteral("new content"));
    QTRY_VERIFY_WITH_TIMEOUT(model.activeDownload(), 5000);
    REQUIRE(QFile::remove(directory.filePath(QStringLiteral("existing.dat.part"))));
    QTRY_VERIFY_WITH_TIMEOUT(!model.activeDownload(), 5000);
    QTest::qWait(400);
    CHECK(completionSpy.count() == 1);

    writeFile(directory.filePath(QStringLiteral("existing.dat.part")), QByteArrayLiteral("replacement content"));
    QTRY_VERIFY_WITH_TIMEOUT(model.activeDownload(), 5000);
    REQUIRE(QFile::remove(directory.filePath(QStringLiteral("existing.dat"))));
    REQUIRE(QFile::rename(directory.filePath(QStringLiteral("existing.dat.part")),
                          directory.filePath(QStringLiteral("existing.dat"))));
    QTRY_COMPARE_WITH_TIMEOUT(completionSpy.count(), 2, 5000);
}

TEST_CASE("Downloads stack accepts only browser aggregate progress while temporary activity exists", "[downloads-stack]")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    FakeProgressSource progress;
    kdockw::DownloadsStackModel model(&progress);
    QSignalSpy loadingSpy(&model, &kdockw::DownloadsStackModel::loadingChanged);
    model.setDirectoryPath(directory.path());
    waitForInitialScan(model, loadingSpy);

    writeFile(directory.filePath(QStringLiteral("movie.mp4.part")));
    QTRY_VERIFY_WITH_TIMEOUT(model.activeDownload(), 5000);
    CHECK_FALSE(model.progressKnown());

    progress.entries = {
        QVariantMap{
            {QStringLiteral("appId"), QStringLiteral("yandex-browser.desktop")},
            {QStringLiteral("name"), QStringLiteral("Yandex Browser")},
            {QStringLiteral("progress"), 42},
        },
        QVariantMap{
            {QStringLiteral("appId"), QStringLiteral("org.kde.discover.desktop")},
            {QStringLiteral("name"), QStringLiteral("Discover")},
            {QStringLiteral("progress"), 90},
        },
        QVariantMap{
            {QStringLiteral("appId"), QStringLiteral("org.kde.dolphin.desktop")},
            {QStringLiteral("name"), QStringLiteral("Dolphin")},
            {QStringLiteral("progress"), 70},
        },
    };
    model.refresh();
    QTRY_VERIFY_WITH_TIMEOUT(model.progressKnown(), 5000);
    CHECK(model.progress() == Catch::Approx(0.42));
    CHECK(model.progressSource() == QStringLiteral("Yandex Browser"));

    progress.entries = {
        QVariantMap{
            {QStringLiteral("appId"), QStringLiteral("org.kde.discover.desktop")},
            {QStringLiteral("name"), QStringLiteral("Discover")},
            {QStringLiteral("progress"), 90},
        },
    };
    model.refresh();
    QTRY_VERIFY_WITH_TIMEOUT(!model.progressKnown(), 5000);
    CHECK(model.activeDownload());
    CHECK(model.progress() == 0.0);

    progress.entries.append(QVariantMap{
        {QStringLiteral("appId"), QStringLiteral("firefox.desktop")},
        {QStringLiteral("name"), QStringLiteral("Firefox")},
        {QStringLiteral("progress"), 20},
    });
    progress.entries.append(QVariantMap{
        {QStringLiteral("appId"), QStringLiteral("chromium-browser.desktop")},
        {QStringLiteral("name"), QStringLiteral("Chromium")},
        {QStringLiteral("progress"), 30},
    });
    model.refresh();
    QTest::qWait(400);
    CHECK_FALSE(model.progressKnown());

    REQUIRE(QFile::remove(directory.filePath(QStringLiteral("movie.mp4.part"))));
    QTRY_VERIFY_WITH_TIMEOUT(!model.activeDownload(), 5000);
    CHECK_FALSE(model.progressKnown());
}

TEST_CASE("Downloads stack recognizes Yandex hidden temporary files and their completion", "[downloads-stack]")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    FakeProgressSource progress;
    kdockw::DownloadsStackModel model(&progress);
    QSignalSpy loadingSpy(&model, &kdockw::DownloadsStackModel::loadingChanged);
    QSignalSpy completionSpy(&model, &kdockw::DownloadsStackModel::downloadCompleted);
    model.setDirectoryPath(directory.path());
    waitForInitialScan(model, loadingSpy);

    const QString stale = directory.filePath(QStringLiteral(".ru.yandex.desktop.browser.aBcD12"));
    writeFile(stale, QByteArrayLiteral("stale"));
    {
        QFile staleFile(stale);
        REQUIRE(staleFile.open(QIODevice::ReadWrite));
        CHECK(staleFile.setFileTime(QDateTime::currentDateTimeUtc().addDays(-2),
                                    QFileDevice::FileModificationTime));
    }
    QTest::qWait(800);
    CHECK_FALSE(model.activeDownload());

    const QString temporary = directory.filePath(QStringLiteral(".ru.yandex.desktop.browser.iVfz0z"));
    const QString finalFile = directory.filePath(QStringLiteral("kdockw-yandex-test.bin"));
    writeFile(temporary, QByteArrayLiteral("partial"));

    QTRY_VERIFY_WITH_TIMEOUT(model.activeDownload(), 5000);
    CHECK(model.count() == 0);
    CHECK(model.activeDownloadCount() == 1);
    CHECK_FALSE(model.progressKnown());

    progress.entries = {
        QVariantMap{
            {QStringLiteral("appId"), QStringLiteral("yandex-browser.desktop")},
            {QStringLiteral("name"), QStringLiteral("Yandex Browser")},
            {QStringLiteral("progress"), 64},
        },
    };
    model.refresh();
    QTRY_VERIFY_WITH_TIMEOUT(model.progressKnown(), 5000);
    CHECK(model.progress() == Catch::Approx(0.64));
    CHECK(model.progressSource() == QStringLiteral("Yandex Browser"));

    // The dotted desktop file is also a valid Yandex identity.
    progress.entries = {
        QVariantMap{
            {QStringLiteral("appId"), QStringLiteral("ru.yandex.desktop.browser.desktop")},
            {QStringLiteral("name"), QStringLiteral("Yandex Browser")},
            {QStringLiteral("progress"), 55},
        },
    };
    model.refresh();
    QTRY_VERIFY_WITH_TIMEOUT(model.progressKnown(), 5000);
    QTRY_COMPARE_WITH_TIMEOUT(model.progress(), 0.55, 5000);

    REQUIRE(QFile::rename(temporary, finalFile));
    QTRY_COMPARE_WITH_TIMEOUT(model.count(), 1, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(completionSpy.count(), 1, 5000);
    CHECK(modelNames(model).constFirst() == QStringLiteral("kdockw-yandex-test.bin"));
    CHECK_FALSE(model.activeDownload());
    CHECK_FALSE(model.progressKnown());

    // A hidden temporary file that disappears without a final file is a
    // cancellation and must not produce a completion animation.
    const QString cancelled = directory.filePath(QStringLiteral(".ru.yandex.desktop.browser.a1B2c3"));
    writeFile(cancelled, QByteArrayLiteral("partial"));
    QTRY_VERIFY_WITH_TIMEOUT(model.activeDownload(), 5000);
    REQUIRE(QFile::remove(cancelled));
    QTRY_VERIFY_WITH_TIMEOUT(!model.activeDownload(), 5000);
    QTest::qWait(400);
    CHECK(completionSpy.count() == 1);

    // Chromium's localized "Unconfirmed <id>.~" is also opaque.
    const QString unconfirmed = directory.filePath(QStringLiteral("Unconfirmed 123456.~"));
    writeFile(unconfirmed, QByteArrayLiteral("partial"));
    QTRY_VERIFY_WITH_TIMEOUT(model.activeDownload(), 5000);
    REQUIRE(QFile::rename(unconfirmed, directory.filePath(QStringLiteral("confirmed.zip"))));
    QTRY_COMPARE_WITH_TIMEOUT(completionSpy.count(), 2, 5000);
    CHECK(modelNames(model).contains(QStringLiteral("confirmed.zip")));
    CHECK_FALSE(model.activeDownload());
}

TEST_CASE("Downloads stack follows a missing and recreated XDG directory", "[downloads-stack]")
{
    QTemporaryDir parent;
    REQUIRE(parent.isValid());
    const QString downloadsPath = parent.filePath(QStringLiteral("Downloads"));

    kdockw::DownloadsStackModel model;
    QSignalSpy loadingSpy(&model, &kdockw::DownloadsStackModel::loadingChanged);
    model.setDirectoryPath(downloadsPath);
    QTRY_COMPARE_WITH_TIMEOUT(model.directoryExists(), false, 5000);
    QTest::qWait(100);
    CHECK(model.count() == 0);

    REQUIRE(QDir(parent.path()).mkpath(QStringLiteral("Downloads")));
    QTRY_VERIFY_WITH_TIMEOUT(model.directoryExists(), 5000);
    writeFile(QDir(downloadsPath).filePath(QStringLiteral("created.txt")));
    QTRY_COMPARE_WITH_TIMEOUT(model.count(), 1, 5000);

    REQUIRE(QDir(downloadsPath).removeRecursively());
    QTRY_COMPARE_WITH_TIMEOUT(model.directoryExists(), false, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(model.count(), 0, 5000);

    REQUIRE(QDir(parent.path()).mkpath(QStringLiteral("Downloads")));
    QTRY_VERIFY_WITH_TIMEOUT(model.directoryExists(), 5000);
    writeFile(QDir(downloadsPath).filePath(QStringLiteral("again.txt")));
    QTRY_COMPARE_WITH_TIMEOUT(model.count(), 1, 5000);
    CHECK(modelNames(model).constFirst() == QStringLiteral("again.txt"));
}
