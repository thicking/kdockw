// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#include "models/taskiconprovider.h"

#include <catch2/catch_test_macros.hpp>

#include <QColor>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QRect>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QSize>
#include <QString>
#include <QUrl>
#include <QTemporaryDir>
#include <QStringList>
#include <QThread>

#include <algorithm>
#include <memory>
#include <thread>
#include <vector>

namespace
{

QGuiApplication &guiApplication()
{
    static int argc = 1;
    static char appName[] = "kdockw-unit-tests";
    static char *argv[] = {appName, nullptr};
    static bool platformSelected = [] {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        return true;
    }();
    Q_UNUSED(platformSelected);
    // Keep the application alive through static QIcon cache destruction at process exit.
    static QGuiApplication *application = new QGuiApplication(argc, argv);
    return *application;
}

QIcon coloredIcon(const QColor &color, const QRect &content, int canvasSize = 32)
{
    QImage image(canvasSize, canvasSize, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);

    QPainter painter(&image);
    painter.fillRect(content, color);
    painter.end();
    return QIcon(QPixmap::fromImage(image));
}

QRect alphaBounds(const QPixmap &pixmap)
{
    const QImage image = pixmap.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    int left = image.width();
    int top = image.height();
    int right = -1;
    int bottom = -1;

    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(image.pixel(x, y)) == 0) {
                continue;
            }
            left = std::min(left, x);
            top = std::min(top, y);
            right = std::max(right, x);
            bottom = std::max(bottom, y);
        }
    }

    return bottom < 0 ? QRect() : QRect(left, top, right - left + 1, bottom - top + 1);
}

QColor centerColor(const QPixmap &pixmap)
{
    const QImage image = pixmap.toImage();
    return image.pixelColor(image.width() / 2, image.height() / 2);
}

void requireColorAtCenter(const QPixmap &pixmap, const QColor &expected)
{
    const QColor actual = centerColor(pixmap);
    REQUIRE(actual.alpha() > 200);
    REQUIRE(actual.red() == expected.red());
    REQUIRE(actual.green() == expected.green());
    REQUIRE(actual.blue() == expected.blue());
}

/// Process GUI events until at least `count` signals arrived or the timeout expires.
bool waitForSignalCount(const QSignalSpy &spy, int count, int timeoutMs = 5000)
{
    QElapsedTimer timer;
    timer.start();
    while (spy.count() < count && timer.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
    return spy.count() >= count;
}

/// Keep processing GUI events until no signal arrived for `idleMs`.
int drainUntilIdle(const QSignalSpy &spy, int idleMs = 500, int timeoutMs = 20000)
{
    QElapsedTimer total;
    total.start();
    QElapsedTimer idle;
    idle.start();
    int last = spy.count();
    while (total.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
        if (spy.count() != last) {
            last = spy.count();
            idle.restart();
        } else if (idle.elapsed() >= idleMs) {
            break;
        }
    }
    return spy.count();
}

} // namespace

TEST_CASE("TaskIconProvider renders registered raw artwork", "[taskiconprovider][raw]")
{
    Q_UNUSED(guiApplication());

    kdockw::TaskIconProvider provider(false);
    const QString key = QStringLiteral("raw:test-rendering-7f7d");
    const QColor artwork(220, 35, 55);
    kdockw::TaskIconProvider::registerRawIcon(key, coloredIcon(artwork, QRect(0, 0, 32, 32)));

    QSize returnedSize;
    const QPixmap rendered = provider.requestPixmap(key + QStringLiteral("?v=19"), &returnedSize, QSize(32, 32));

    REQUIRE(returnedSize == QSize(32, 32));
    REQUIRE(rendered.size() == QSize(32, 32));
    requireColorAtCenter(rendered, artwork);
    REQUIRE(alphaBounds(rendered) == QRect(0, 0, 32, 32));
}

TEST_CASE("TaskIconProvider preserves source alpha when it scales icon artwork", "[taskiconprovider][raw][alpha]")
{
    Q_UNUSED(guiApplication());

    kdockw::TaskIconProvider provider(true);
    const QString key = QStringLiteral("raw:test-alpha-scale-3bb7");
    const QColor artwork(56, 153, 232, 255);
    QImage source(32, 32, QImage::Format_ARGB32_Premultiplied);
    source.fill(Qt::transparent);
    {
        QPainter painter(&source);
        painter.fillRect(QRect(8, 8, 16, 16), artwork);
    }
    REQUIRE(qAlpha(source.pixel(16, 16)) == 255);
    REQUIRE(qAlpha(source.pixel(1, 1)) == 0);
    kdockw::TaskIconProvider::registerRawIcon(key, QIcon(QPixmap::fromImage(source)));

    const QPixmap rendered = provider.requestPixmap(key, nullptr, QSize(96, 96));
    const QImage image = rendered.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    REQUIRE(image.size() == QSize(96, 96));
    CHECK(qAlpha(image.pixel(48, 48)) == 255);
    CHECK(qAlpha(image.pixel(1, 1)) == 0);
    CHECK(image.pixelColor(48, 48).rgb() == artwork.rgb());
}

TEST_CASE("TaskIconProvider replaces raw artwork under the same key", "[taskiconprovider][raw]")
{
    Q_UNUSED(guiApplication());

    kdockw::TaskIconProvider provider(false);
    const QString key = QStringLiteral("raw:test-replacement-3b16");
    const QColor first(235, 45, 45);
    const QColor replacement(35, 75, 235);

    kdockw::TaskIconProvider::registerRawIcon(key, coloredIcon(first, QRect(0, 0, 32, 32)));
    requireColorAtCenter(provider.requestPixmap(key, nullptr, QSize(32, 32)), first);

    kdockw::TaskIconProvider::registerRawIcon(key, coloredIcon(replacement, QRect(0, 0, 32, 32)));
    const QPixmap rendered = provider.requestPixmap(key, nullptr, QSize(32, 32));
    requireColorAtCenter(rendered, replacement);
    REQUIRE(centerColor(rendered) != first);
}

TEST_CASE("TaskIconProvider keeps distinct raw identities independent", "[taskiconprovider][raw][identity]")
{
    Q_UNUSED(guiApplication());

    kdockw::TaskIconProvider provider(false);
    const QString emptyOwnerKey = QStringLiteral("raw:owner:");
    const QString sharedOwnerKey = QStringLiteral("raw:owner:shared");
    const QColor emptyOwnerArtwork(245, 170, 25);
    const QColor sharedOwnerArtwork(25, 185, 210);

    // The two keys model distinct opaque identities even when one owner suffix is empty.
    const QIcon sharedArtwork = coloredIcon(sharedOwnerArtwork, QRect(0, 0, 32, 32));
    kdockw::TaskIconProvider::registerRawIcon(emptyOwnerKey, coloredIcon(emptyOwnerArtwork, QRect(0, 0, 32, 32)));
    kdockw::TaskIconProvider::registerRawIcon(sharedOwnerKey, sharedArtwork);

    requireColorAtCenter(provider.requestPixmap(emptyOwnerKey, nullptr, QSize(32, 32)), emptyOwnerArtwork);
    requireColorAtCenter(provider.requestPixmap(sharedOwnerKey, nullptr, QSize(32, 32)), sharedOwnerArtwork);

    // Null artwork and an actually empty key must not overwrite a valid registration.
    kdockw::TaskIconProvider::registerRawIcon(emptyOwnerKey, QIcon());
    kdockw::TaskIconProvider::registerRawIcon(QString(), coloredIcon(QColor(10, 10, 10), QRect(0, 0, 32, 32)));
    requireColorAtCenter(provider.requestPixmap(emptyOwnerKey, nullptr, QSize(32, 32)), emptyOwnerArtwork);
}

TEST_CASE("TaskIconProvider refreshes normalization after raw replacement", "[taskiconprovider][raw][normalization]")
{
    Q_UNUSED(guiApplication());

    kdockw::TaskIconProvider provider(true);
    const QString key = QStringLiteral("raw:test-normalization-revision-9c20");
    const QColor first(225, 45, 50);
    const QColor replacement(40, 90, 225);

    // Match the 256px analysis probe so QIcon's refusal to upscale small rasters
    // cannot make the measured padding depend on the fixture's resolution.
    kdockw::TaskIconProvider::registerRawIcon(key, coloredIcon(first, QRect(96, 96, 64, 64), 256));
    const QPixmap firstRendered = provider.requestPixmap(key, nullptr, QSize(32, 32));
    const QRect firstBounds = alphaBounds(firstRendered);
    requireColorAtCenter(firstRendered, first);
    REQUIRE(firstRendered.size() == QSize(32, 32));
    REQUIRE(firstBounds.width() < 20);
    REQUIRE(firstBounds.height() < 20);

    // The full-canvas replacement takes the breathing-room shrink path, while
    // stale metadata would still normalize it to the first icon's small body.
    kdockw::TaskIconProvider::registerRawIcon(key, coloredIcon(replacement, QRect(0, 0, 256, 256), 256));
    const QPixmap replacementRendered = provider.requestPixmap(key, nullptr, QSize(32, 32));
    const QRect replacementBounds = alphaBounds(replacementRendered);
    requireColorAtCenter(replacementRendered, replacement);
    REQUIRE(replacementRendered.size() == firstRendered.size());
    REQUIRE(replacementBounds.width() > firstBounds.width());
    REQUIRE(replacementBounds.height() > firstBounds.height());

    // A provider with no cached analysis is the geometry oracle; this allows
    // intentional margins without pinning their exact pixel dimensions.
    kdockw::TaskIconProvider freshProvider(true);
    const QPixmap freshReplacement = freshProvider.requestPixmap(key, nullptr, QSize(32, 32));
    requireColorAtCenter(freshReplacement, replacement);
    REQUIRE(replacementBounds == alphaBounds(freshReplacement));
}

TEST_CASE("TaskIconProvider preserves healthy named theme lookup", "[taskiconprovider][theme]")
{
    Q_UNUSED(guiApplication());

    QTemporaryDir themeDirectory;
    REQUIRE(themeDirectory.isValid());

    const QString themeName = QStringLiteral("kdockw-named-fixture-theme");
    const QString iconName = QStringLiteral("kdockw-named-fixture-icon");
    const QString iconDirectory = themeDirectory.path() + QLatin1Char('/') + themeName + QStringLiteral("/32x32");
    REQUIRE(QDir().mkpath(iconDirectory));

    const QString indexPath = themeDirectory.path() + QLatin1Char('/') + themeName + QStringLiteral("/index.theme");
    QFile indexFile(indexPath);
    REQUIRE(indexFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
    indexFile.write("[Icon Theme]\n"
                    "Name=KDockW Named Fixture\n"
                    "Directories=32x32\n"
                    "\n"
                    "[32x32]\n"
                    "Size=32\n"
                    "Type=Fixed\n");
    indexFile.close();

    const QString artworkPath = iconDirectory + QLatin1Char('/') + iconName + QStringLiteral(".png");
    QImage fixture(32, 32, QImage::Format_ARGB32_Premultiplied);
    fixture.fill(Qt::transparent);
    {
        QPainter painter(&fixture);
        painter.fillRect(QRect(2, 2, 28, 28), QColor(23, 180, 91));
        painter.fillRect(QRect(10, 10, 12, 12), QColor(245, 188, 32));
    }
    REQUIRE(fixture.save(artworkPath));

    QImage expected;
    REQUIRE(expected.load(artworkPath));
    expected = expected.convertToFormat(QImage::Format_ARGB32_Premultiplied);

    const QStringList previousSearchPaths = QIcon::themeSearchPaths();
    const QString previousThemeName = QIcon::themeName();
    const auto restoreTheme = qScopeGuard([&] {
        QIcon::setThemeSearchPaths(previousSearchPaths);
        QIcon::setThemeName(previousThemeName);
    });
    QIcon::setThemeSearchPaths(QStringList{themeDirectory.path()});
    QIcon::setThemeName(themeName);

    const QIcon directThemeIcon = QIcon::fromTheme(iconName);
    REQUIRE_FALSE(directThemeIcon.isNull());
    const QPixmap directPixmap = directThemeIcon.pixmap(QSize(32, 32), 1.0);
    REQUIRE_FALSE(directPixmap.isNull());
    REQUIRE(directPixmap.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied) == expected);

    kdockw::TaskIconProvider provider(false);
    const QPixmap rendered = provider.requestPixmap(iconName, nullptr, QSize(32, 32));
    REQUIRE_FALSE(rendered.isNull());
    REQUIRE(rendered.size() == QSize(32, 32));
    REQUIRE(rendered.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied) == expected);
}

TEST_CASE("TaskIconProvider resolves absolute desktop icon paths with encoded separators", "[taskiconprovider][absolute]")
{
    Q_UNUSED(guiApplication());

    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("icon path.png"));
    QImage image(24, 24, QImage::Format_ARGB32_Premultiplied);
    const QColor artwork(32, 160, 92);
    image.fill(artwork);
    REQUIRE(image.save(path, "PNG"));

    kdockw::TaskIconProvider provider(false);
    const QPixmap raw = provider.requestPixmap(path, nullptr, QSize(32, 32));
    requireColorAtCenter(raw, artwork);

    const QByteArray encoded = QUrl::toPercentEncoding(path);
    REQUIRE(encoded.contains('%'));
    const QPixmap decoded = provider.requestPixmap(QString::fromLatin1(encoded), nullptr, QSize(32, 32));
    requireColorAtCenter(decoded, artwork);
}

TEST_CASE("TaskIconProvider refuses synchronous QIcon rendering outside the GUI thread", "[taskiconprovider][threading]")
{
    Q_UNUSED(guiApplication());

    kdockw::TaskIconProvider provider(false);
    REQUIRE(provider.imageType() == QQmlImageProviderBase::Image);
    QPixmap offThread;
    std::thread worker([&] {
        offThread = provider.requestPixmap(QStringLiteral("utilities-terminal"), nullptr, QSize(32, 32));
    });
    worker.join();
    CHECK(offThread.isNull());
}

TEST_CASE("TaskIconProvider resolves raw icons through the GUI-thread queue", "[taskiconprovider][threading]")
{
    Q_UNUSED(guiApplication());

    kdockw::TaskIconProvider provider(false);
    const QString key = QStringLiteral("raw:threaded-gui-rendering-4a21");
    const QColor artwork(36, 142, 211);
    kdockw::TaskIconProvider::registerRawIcon(key, coloredIcon(artwork, QRect(0, 0, 48, 48), 48));

    QSize workerSize;
    QImage workerResult;
    std::thread worker([&] {
        workerResult = provider.requestImage(key + QStringLiteral("?v=0"), &workerSize, QSize(48, 48));
    });
    worker.join();

    REQUIRE(workerSize == QSize(48, 48));
    REQUIRE(workerResult.size() == QSize(48, 48));
    const QImage placeholder = workerResult.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    CHECK(qAlpha(placeholder.pixel(24, 24)) == 0);

    QSignalSpy ready(&provider, &kdockw::TaskIconProvider::iconReady);
    QElapsedTimer timer;
    timer.start();
    while (ready.isEmpty() && timer.elapsed() < 5000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
    REQUIRE_FALSE(ready.isEmpty());

    const QImage cached = provider.requestImage(key, nullptr, QSize(48, 48));
    REQUIRE(cached.size() == QSize(48, 48));
    const QColor actual = cached.pixelColor(24, 24);
    CHECK(actual.alpha() > 200);
    CHECK(actual.red() == artwork.red());
    CHECK(actual.green() == artwork.green());
    CHECK(actual.blue() == artwork.blue());

    QImage secondWorkerResult;
    std::thread secondWorker([&] {
        secondWorkerResult = provider.requestImage(key + QStringLiteral("?v=7"), nullptr, QSize(48, 48));
    });
    secondWorker.join();
    const QColor secondActual = secondWorkerResult.pixelColor(24, 24);
    CHECK(secondActual.alpha() > 200);
    CHECK(secondActual.rgb() == artwork.rgb());
}

TEST_CASE("TaskIconProvider serializes concurrent image requests", "[taskiconprovider][threading]")
{
    Q_UNUSED(guiApplication());

    kdockw::TaskIconProvider provider(false);
    const QString key = QStringLiteral("raw:threaded-concurrent-77bd");
    const QColor artwork(188, 72, 31);
    kdockw::TaskIconProvider::registerRawIcon(key, coloredIcon(artwork, QRect(0, 0, 48, 48), 48));

    QSignalSpy ready(&provider, &kdockw::TaskIconProvider::iconReady);
    std::vector<std::thread> workers;
    std::vector<QImage> results(8);
    for (int i = 0; i < 8; ++i) {
        workers.emplace_back([&, i] {
            const QSize size = (i % 2 == 0) ? QSize(32, 32) : QSize(48, 48);
            results[static_cast<size_t>(i)] = provider.requestImage(key, nullptr, size);
        });
    }
    for (auto &worker : workers) {
        worker.join();
    }

    QElapsedTimer timer;
    timer.start();
    while (ready.count() < 2 && timer.elapsed() < 5000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
    CHECK(ready.count() >= 2);

    for (const QSize &size : {QSize(32, 32), QSize(48, 48)}) {
        const QImage image = provider.requestImage(key, nullptr, size);
        REQUIRE(image.size() == size);
        const QColor color = image.pixelColor(size.width() / 2, size.height() / 2);
        CHECK(color.alpha() > 200);
        CHECK(color.rgb() == artwork.rgb());
    }
}

TEST_CASE("TaskIconProvider drops queued renders when destroyed", "[taskiconprovider][threading][shutdown]")
{
    Q_UNUSED(guiApplication());

    const QString key = QStringLiteral("raw:threaded-shutdown-92c4");
    auto provider = std::make_unique<kdockw::TaskIconProvider>(false);
    kdockw::TaskIconProvider::registerRawIcon(key, coloredIcon(QColor(90, 120, 150), QRect(0, 0, 32, 32)));
    std::thread worker([&] {
        provider->requestImage(key, nullptr, QSize(32, 32));
    });
    worker.join();
    provider.reset();
    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    SUCCEED("pending GUI render was cancelled with its provider");
}

TEST_CASE("TaskIconProvider handles concurrent SVG theme requests at several sizes", "[taskiconprovider][threading][svg]")
{
    Q_UNUSED(guiApplication());

    QTemporaryDir themeDirectory;
    REQUIRE(themeDirectory.isValid());
    const QString themeName = QStringLiteral("kdockw-svg-stress-theme");
    const QString iconName = QStringLiteral("kdockw-svg-stress-icon");
    const QString iconDirectory = themeDirectory.path() + QLatin1Char('/') + themeName + QStringLiteral("/48x48");
    REQUIRE(QDir().mkpath(iconDirectory));
    const QString indexPath = themeDirectory.path() + QLatin1Char('/') + themeName + QStringLiteral("/index.theme");
    QFile indexFile(indexPath);
    REQUIRE(indexFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
    indexFile.write("[Icon Theme]\n"
                    "Name=KDockW SVG Stress Fixture\n"
                    "Directories=48x48\n"
                    "\n"
                    "[48x48]\n"
                    "Size=48\n"
                    "Type=Scalable\n"
                    "MinSize=16\n"
                    "MaxSize=256\n");
    indexFile.close();
    const QString artworkPath = iconDirectory + QLatin1Char('/') + iconName + QStringLiteral(".svg");
    QFile artworkFile(artworkPath);
    REQUIRE(artworkFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
    artworkFile.write("<svg xmlns='http://www.w3.org/2000/svg' width='48' height='48'>"
                      "<rect width='48' height='48' fill='#2a9d8f'/></svg>\n");
    artworkFile.close();

    const QStringList previousSearchPaths = QIcon::themeSearchPaths();
    const QString previousThemeName = QIcon::themeName();
    const auto restoreTheme = qScopeGuard([&] {
        QIcon::setThemeSearchPaths(previousSearchPaths);
        QIcon::setThemeName(previousThemeName);
    });
    QIcon::setThemeSearchPaths(QStringList{themeDirectory.path()});
    QIcon::setThemeName(themeName);
    if (QIcon::fromTheme(iconName).isNull()) {
        SKIP("Qt SVG icon engine is unavailable in this test environment");
    }

    kdockw::TaskIconProvider provider(false);
    QSignalSpy ready(&provider, &kdockw::TaskIconProvider::iconReady);
    const QColor expected(42, 157, 143);
    const QList<QSize> sizes{QSize(32, 32), QSize(48, 48), QSize(96, 96)};
    std::vector<std::thread> workers;
    for (int i = 0; i < 12; ++i) {
        workers.emplace_back([&, i] {
            provider.requestImage(iconName + QStringLiteral("?v=0"), nullptr, sizes.at(i % sizes.size()));
        });
    }
    for (auto &worker : workers) {
        worker.join();
    }

    QElapsedTimer timer;
    timer.start();
    while (ready.count() < sizes.size() && timer.elapsed() < 5000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
    CHECK(ready.count() >= sizes.size());
    for (const QSize &size : sizes) {
        const QImage image = provider.requestImage(iconName, nullptr, size);
        REQUIRE(image.size() == size);
        const QColor actual = image.pixelColor(size.width() / 2, size.height() / 2);
        CHECK(actual.alpha() > 200);
        CHECK(actual.rgb() == expected.rgb());
    }
}

TEST_CASE("TaskIconProvider bounds and retries a burst of queued image requests", "[taskiconprovider][threading][queue]")
{
    Q_UNUSED(guiApplication());

    kdockw::TaskIconProvider provider(false);
    // The static raw-icon cache holds 256 entries, so stay below that limit and
    // multiply the request count with distinct requested sizes instead.
    constexpr int kIcons = 200;
    const QList<QSize> sizes{QSize(32, 32), QSize(48, 48), QSize(56, 56)};
    const int totalRequests = kIcons * static_cast<int>(sizes.size());

    QStringList keys;
    keys.reserve(kIcons);
    for (int i = 0; i < kIcons; ++i) {
        const QString key = QStringLiteral("raw:queue-bound-%1").arg(i);
        keys.append(key);
        kdockw::TaskIconProvider::registerRawIcon(
            key, coloredIcon(QColor(40 + i % 180, 100, 150), QRect(0, 0, 32, 32)));
    }

    QSignalSpy ready(&provider, &kdockw::TaskIconProvider::iconReady);
    std::thread burst([&] {
        for (const QString &key : keys) {
            for (const QSize &size : sizes) {
                provider.requestImage(key, nullptr, size);
            }
        }
    });
    burst.join();

    // A burst of 600 unique sources must not enqueue 600 GUI renders. The
    // provider caps its pending renders at 256 and answers the rest with a
    // placeholder that a later QML refresh replaces.
    const int firstBatch = drainUntilIdle(ready);
    CHECK(firstBatch == 256);
    CHECK(firstBatch < totalRequests);

    // Each iconReady() makes QML re-request every source. Cached rasters are
    // served without a render, and each pass queues at most the fixed capacity
    // until every icon is delivered. This must converge, not loop forever.
    int passes = 1;
    while (ready.count() < totalRequests && passes < 10) {
        const int beforePass = ready.count();
        std::thread refresh([&] {
            for (const QString &key : keys) {
                for (const QSize &size : sizes) {
                    provider.requestImage(key, nullptr, size);
                }
            }
        });
        refresh.join();
        const int delivered = drainUntilIdle(ready) - beforePass;
        CHECK(delivered <= 256);
        CHECK(delivered > 0);
        ++passes;
    }
    CHECK(ready.count() == totalRequests);
    CHECK(passes == 3);

    // With every source cached the provider quiesces: no further render and no
    // further iconReady churn, so QML cannot enter a refresh loop.
    const int settled = ready.count();
    QElapsedTimer idleWindow;
    idleWindow.start();
    while (idleWindow.elapsed() < 400) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
    CHECK(ready.count() == settled);
}

TEST_CASE("TaskIconProvider discards worker rasters across a cache generation", "[taskiconprovider][theme][invalidation]")
{
    Q_UNUSED(guiApplication());

    kdockw::TaskIconProvider provider(false);
    const QString key = QStringLiteral("raw:theme-generation-5e17");
    const QColor before(70, 130, 60);
    const QColor after(60, 70, 190);
    const QSize size(32, 32);

    kdockw::TaskIconProvider::registerRawIcon(key, coloredIcon(before, QRect(0, 0, 32, 32)));

    QSignalSpy ready(&provider, &kdockw::TaskIconProvider::iconReady);
    QImage workerImage;
    std::thread first([&] {
        workerImage = provider.requestImage(key, nullptr, size);
    });
    first.join();
    CHECK(workerImage.size() == size);
    CHECK(workerImage.pixelColor(16, 16).alpha() == 0);
    REQUIRE(waitForSignalCount(ready, 1));

    // The worker-side cache now serves the rendered raster.
    CHECK(provider.requestImage(key, nullptr, size).pixelColor(16, 16).rgb() == before.rgb());

    // This is the theme-change path DockView uses on KIconLoader::iconChanged:
    // clearCache() advances the generation, so a worker request cannot return
    // the stale raster even though the QML source key is unchanged.
    provider.clearCache();
    kdockw::TaskIconProvider::registerRawIcon(key, coloredIcon(after, QRect(0, 0, 32, 32)));

    QImage staleCandidate;
    std::thread second([&] {
        staleCandidate = provider.requestImage(key, nullptr, size);
    });
    second.join();
    CHECK(staleCandidate.size() == size);
    CHECK(staleCandidate.pixelColor(16, 16).alpha() == 0);

    REQUIRE(waitForSignalCount(ready, 2));
    const QColor refreshed = provider.requestImage(key, nullptr, size).pixelColor(16, 16);
    CHECK(refreshed.alpha() > 200);
    CHECK(refreshed.rgb() == after.rgb());
}
