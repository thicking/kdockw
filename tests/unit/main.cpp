// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#include <catch2/catch_session.hpp>

#include "app/application.h"
#include "kdockw.h"
#include "models/icondiag.h"
#include "platform/dockplatform.h"
#include "shell/dockview.h"
#include "style/backgroundstyle.h"

#include <KAboutData>
#include <KLocalizedString>
#include <KLocalizedQmlContext>

#include <QApplication>
#include <QByteArray>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDir>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QProcess>
#include <QFileInfo>
#include <QString>
#include <QTemporaryDir>
#include <QUrl>
#include <memory>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <unistd.h>

namespace
{

class TestDockPlatform final : public kdockw::DockPlatform
{
public:
    void setupWindow(QWindow *) override { }
    void setScreen(QScreen *) override { }
    void setEdge(Edge edge) override { m_edge = edge; }
    void setExclusiveZone(int) override { }
    void setMargin(int) override { }
    [[nodiscard]] int margin() const override { return 0; }
    void setVisibilityMode(VisibilityMode) override { }
    void setSize(const QSize &) override { }
    void setInputRegion(const QRegion &) override { }
    [[nodiscard]] Edge edge() const override { return m_edge; }
    void setKeyboardInteractivity(bool) override { }

private:
    Edge m_edge = Edge::Bottom;
};

} // namespace

namespace
{

bool isMprisTestInvocation(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        const QString argument = QString::fromLocal8Bit(argv[i]);
        if (argument.contains(QStringLiteral("MPRIS"), Qt::CaseInsensitive)
                || argument.contains(QStringLiteral("[mpris-integration]"))) {
            return true;
        }
    }
    return false;
}

void reexecUnderPrivateDbus(int argc, char *argv[])
{
    if (qEnvironmentVariableIsSet("KDOCKW_TEST_PRIVATE_DBUS")) {
        return;
    }
    const QString executable = QFileInfo(QStringLiteral("/proc/self/exe")).canonicalFilePath();
    if (executable.isEmpty()) {
        return;
    }
    qputenv("KDOCKW_TEST_PRIVATE_DBUS", QByteArrayLiteral("1"));
    std::vector<QByteArray> arguments;
    arguments.emplace_back(QByteArrayLiteral("dbus-run-session"));
    arguments.emplace_back(QByteArrayLiteral("--"));
    arguments.emplace_back(executable.toLocal8Bit());
    for (int i = 1; i < argc; ++i) {
        arguments.emplace_back(QByteArray(argv[i]));
    }
    std::vector<char *> raw;
    raw.reserve(arguments.size() + 1);
    for (QByteArray &argument : arguments) {
        raw.push_back(argument.data());
    }
    raw.push_back(nullptr);
    execvp(raw.front(), raw.data());
    std::perror("kdockw unit tests: cannot start dbus-run-session");
    std::_Exit(127);
}

} // namespace

int main(int argc, char *argv[])
{
    if (isMprisTestInvocation(argc, argv)) {
        reexecUnderPrivateDbus(argc, argv);
    }
    if (argc == 2 && QString::fromLocal8Bit(argv[1]) == QLatin1String("--verify-icon-diagnostic-environment")) {
        QCoreApplication app(argc, argv);
        kdockw::IconDiagnostics::prepareProcessEnvironment();
        const kdockw::IconDiagnostics diagnostics;
        const QStringList names{
            QStringLiteral("KDOCKW_ICON_DEBUG"),
            QStringLiteral("KDOCKW_ICON_TEST_BADGE_OVERLAY"),
            QStringLiteral("KDOCKW_ICON_TEST_BADGE_METRICS"),
            QStringLiteral("KDOCKW_ICON_TEST_BADGE_TEXT_NATIVE"),
            QStringLiteral("KDOCKW_PREVIEW_CLIP_TEST"),
            QStringLiteral("KDOCKW_PREVIEW_SOURCE_TEST"),
            QStringLiteral("KDOCKW_PREVIEW_SG_TRACE"),
            QStringLiteral("KDOCKW_PREVIEW_METRICS"),
            QStringLiteral("KDOCKW_PREVIEW_FILTER_TEST"),
        };
        for (const QString &name : names) {
            if (qEnvironmentVariableIsSet(name.toLocal8Bit().constData())) {
                return 1;
            }
        }
        const bool expectedClipMode =
#ifdef KDOCKW_DIAGNOSTIC_BUILD
            diagnostics.previewClipMode() == QLatin1String("rounded");
        const bool expectedSourceMode = diagnostics.previewSourceMode() == QLatin1String("image");
        const bool expectedSceneGraphTrace = diagnostics.previewSceneGraphTrace();
        const bool expectedCaptureMetrics = diagnostics.previewCaptureMetrics();
#else
            diagnostics.previewClipMode().isEmpty();
        const bool expectedSourceMode = diagnostics.previewSourceMode().isEmpty();
        const bool expectedSceneGraphTrace = !diagnostics.previewSceneGraphTrace();
        const bool expectedCaptureMetrics = !diagnostics.previewCaptureMetrics();
#endif
        return diagnostics.debugEnabled() && diagnostics.testBadgeOverlay() &&
                       diagnostics.testBadgeMetrics() &&
                       diagnostics.testBadgeTextNative() &&
                       !diagnostics.testBadgeTextQt() && expectedClipMode &&
                       expectedSourceMode && expectedSceneGraphTrace &&
                       expectedCaptureMetrics
            ? 0
            : 2;
    }

    if (argc == 3 && QString::fromLocal8Bit(argv[1]) == QLatin1String("--verify-panel-inherit-color")) {
        QGuiApplication app(argc, argv);
        const QColor expected = QColor::fromString(QString::fromLocal8Bit(argv[2]));
        KDockWSettings settings;
        settings.setBackgroundStyle(static_cast<int>(kdockw::BackgroundStyleType::PanelInherit));
        settings.setBackgroundOpacity(1.0);
        kdockw::DockView view(std::make_unique<TestDockPlatform>(), &settings);
        return view.popupBackgroundColor().rgb() == expected.rgb() ? 0 : 1;
    }

    if (argc == 3 && QString::fromLocal8Bit(argv[1]) == QLatin1String("--verify-preview-capture-mode")) {
        QCoreApplication app(argc, argv);
        KDockWSettings settings;
        settings.load();
        const QString expectedMode = QString::fromLocal8Bit(argv[2]);
        const bool expectedCpuOnly = expectedMode == QLatin1String("cpu-only");
        return settings.cpuOnlyPreviewCapture() == expectedCpuOnly ? 0 : 1;
    }

    if (argc == 3 && QString::fromLocal8Bit(argv[1]) == QLatin1String("--verify-language-preference")) {
        KLocalizedString::setApplicationDomain(QByteArrayLiteral("kdockw"));
        QCoreApplication app(argc, argv);
        KLocalizedString::setApplicationDomain(QByteArrayLiteral("kdockw"));
        if (QDir(QStringLiteral(KDOCKW_TEST_LOCALE_DIR)).exists()) {
            KLocalizedString::addDomainLocaleDir(QByteArrayLiteral("kdockw"), QStringLiteral(KDOCKW_TEST_LOCALE_DIR));
        }
        KDockWSettings settings;
        settings.load();
        const QString expectedLanguage = QString::fromLocal8Bit(argv[2]);
        if (settings.language() != expectedLanguage) {
            return 1;
        }
        kdockw::Application::applyLanguagePreference(settings.language());

        const bool russian = expectedLanguage == QLatin1String("ru")
            || (expectedLanguage == QLatin1String("system") && QLocale::system().language() == QLocale::Russian);
        const KAboutData aboutData = kdockw::Application::makeAboutData();
        if (aboutData.shortDescription() != (russian ? QStringLiteral("Док-панель KDE для Wayland") : QStringLiteral("KDE Dock for Wayland"))) {
            return 5;
        }

        QQmlEngine engine;
        KLocalization::setupLocalizedContext(&engine);
        QQmlComponent component(&engine);
        component.setData(QByteArrayLiteral("import QtQml\nQtObject { property string general: i18n(\"General\") }"), QUrl());
        if (!component.isReady()) {
            return 2;
        }
        const std::unique_ptr<QObject> object(component.create());
        if (!object) {
            return 3;
        }
        const QString expectedLabel = russian ? QStringLiteral("Общие") : QStringLiteral("General");
        return object->property("general").toString() == expectedLabel ? 0 : 4;
    }

    bool sycocaDesktopActionsCase = false;
    bool germanDesktopActionCase = false;
    for (int i = 1; i < argc; ++i) {
        const QString argument = QString::fromLocal8Bit(argv[i]);
        sycocaDesktopActionsCase |= argument.contains(QStringLiteral("Desktop actions resolve installed and user-local applications"));
        germanDesktopActionCase |= argument.contains(QStringLiteral("localized action names"));
    }

    // KService/KStandardPaths resolve their XDG roots while the application
    // is initialized. The sycoca test writes desktop entries at runtime, so
    // give that process its own roots before QApplication exists instead of
    // changing XDG paths inside the already initialized test case.
    std::unique_ptr<QTemporaryDir> sycocaDesktopActionsRoot;
    if (sycocaDesktopActionsCase) {
        sycocaDesktopActionsRoot = std::make_unique<QTemporaryDir>();
        if (!sycocaDesktopActionsRoot->isValid()) {
            return 2;
        }
        const QString root = sycocaDesktopActionsRoot->path();
        const QString dataHome = root + QStringLiteral("/data-home");
        const QString dataDir = root + QStringLiteral("/data-dir");
        if (!QDir().mkpath(root + QStringLiteral("/cache")) || !QDir().mkpath(root + QStringLiteral("/config"))) {
            return 2;
        }
        qputenv("KDOCKW_TEST_DESKTOP_ACTIONS_ROOT", root.toLocal8Bit());
        qputenv("XDG_CONFIG_HOME", (root + QStringLiteral("/config")).toLocal8Bit());
        qputenv("XDG_CACHE_HOME", (root + QStringLiteral("/cache")).toLocal8Bit());
        qputenv("XDG_DATA_HOME", dataHome.toLocal8Bit());
        qputenv("XDG_DATA_DIRS", dataDir.toLocal8Bit());
    } else {
        qputenv("XDG_CONFIG_HOME", QByteArrayLiteral(KDOCKW_TEST_CATALOG_CONFIG_HOME));
        qputenv("XDG_CACHE_HOME", QByteArrayLiteral(KDOCKW_TEST_CATALOG_CACHE_HOME));
        qputenv("XDG_DATA_HOME", QByteArrayLiteral(KDOCKW_TEST_CATALOG_DATA_HOME));
        qputenv("XDG_DATA_DIRS", QByteArrayLiteral(KDOCKW_TEST_CATALOG_DATA_DIRS));
    }
    KLocalizedString::setApplicationDomain(QByteArrayLiteral("kdockw"));
    // Catch2 discovery launches each case as its own process. Set locale before
    // QApplication caches QLocale so the desktop-action locale test is stable.
    qputenv("LANGUAGE", germanDesktopActionCase ? QByteArrayLiteral("de") : QByteArrayLiteral("C"));
    qputenv("LC_ALL", germanDesktopActionCase ? QByteArrayLiteral("de_DE.UTF-8") : QByteArrayLiteral("C"));
    qputenv("LANG", germanDesktopActionCase ? QByteArrayLiteral("de_DE.UTF-8") : QByteArrayLiteral("C"));

    // Catch2's CMake discovery runs this executable during the build, before
    // CTest can apply the per-test QT_QPA_PLATFORM property. Keep that
    // discovery headless on CI machines without a display server.
    qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("offscreen"));

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("kdockw-unit-tests"));
    KLocalizedString::setApplicationDomain(QByteArrayLiteral("kdockw"));
    if (QDir(QStringLiteral(KDOCKW_TEST_LOCALE_DIR)).exists()) {
        KLocalizedString::addDomainLocaleDir(QByteArrayLiteral("kdockw"), QStringLiteral(KDOCKW_TEST_LOCALE_DIR));
    }
    const int result = Catch::Session().run(argc, argv);
    if (qEnvironmentVariableIsSet("KDOCKW_TEST_PRIVATE_DBUS")) {
        // A failed MPRIS test leaves async property calls and the shared
        // session-bus connection alive while Catch2 returns. Close that
        // connection before QApplication/QtDBus teardown; otherwise Qt's
        // DBus worker can race the application destructor (observed as a
        // SIGSEGV after a failed REQUIRE). The private bus itself is owned by
        // dbus-run-session and is removed when this process exits.
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QDBusConnection::disconnectFromBus(QStringLiteral("qt_default_session_bus"));
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    return result;
}
