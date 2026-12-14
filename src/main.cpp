// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#include "app/application.h"
#include "config/applicationconfig.h"
#include "models/icondiag.h"
#include "platform/gpuseselection.h"

#include <KAboutData>
#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QStringList>

#ifdef KDOCKW_DIAGNOSTIC_BUILD
#include <sys/prctl.h>
#endif

int main(int argc, char *argv[])
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    // Allow a same-UID, explicitly requested GDB sampler to attach to this
    // isolated diagnostic process. Never enabled in production builds.
    if (qEnvironmentVariable("KDOCKW_GDB_ATTACH") == QLatin1String("1")) {
        (void)::prctl(PR_SET_PTRACER, PR_SET_PTRACER_ANY, 0, 0, 0);
    }
#endif
    KLocalizedString::setApplicationDomain(QByteArrayLiteral("kdockw"));

    // QApplication cannot be created before headless --help/--version checks.
    // Keep this parser metadata untranslated until the real application exists.
    KAboutData aboutData = kdockw::Application::makeAboutData(false);
    // QCommandLineParser builds --version's output and its error prefix from
    // these; set them directly because no QApplication exists yet
    // (Application::run() installs the KAboutData itself).
    QCoreApplication::setApplicationName(aboutData.componentName());
    QCoreApplication::setApplicationVersion(aboutData.version());
    QCommandLineParser parser;
    // setupCommandLine adds --help, --author, --license and --desktopfile, but
    // the version option only once an instance exists.
    const QCommandLineOption versionOption = parser.addVersionOption();
    const QCommandLineOption gpuPreferenceOption(
        {QStringLiteral("gpu-preference"), QStringLiteral("gpu")},
        QStringLiteral("Graphics processor to render the dock: automatic (default), integrated, discrete or system. Applies to this launch only."),
        QStringLiteral("mode"));
    parser.addOption(gpuPreferenceOption);
    aboutData.setupCommandLine(&parser);

    // Pass 1, before QApplication: its constructor aborts without a display,
    // yet --help/--version/--author/--license must work headless (package
    // smoke checks) and before KDBusService hands the call to a running
    // instance. Tolerant: Qt's own options are still in argv here, and are
    // read as words so that e.g. -reverse is not taken for -v.
    QStringList arguments;
    arguments.reserve(argc);
    for (int i = 0; i < argc; ++i) {
        arguments.append(QString::fromLocal8Bit(argv[i]));
    }
    parser.setSingleDashWordOptionMode(QCommandLineParser::ParseAsLongOptions);
    (void)parser.parse(arguments); // unknown options are reported by pass 2
    if (parser.isSet(QStringLiteral("help"))) {
        parser.showHelp();
    }
    if (parser.isSet(versionOption)) {
        parser.showVersion();
    }
    // --author/--license print and exit. Only these: processCommandLine also
    // applies --desktopfile through setApplicationData, which needs the
    // instance and is left to pass 2.
    if (parser.isSet(QStringLiteral("author")) || parser.isSet(QStringLiteral("license"))) {
        aboutData.processCommandLine(&parser);
    }

    // Choose the GPU before QApplication exists. Qt, Mesa and the NVIDIA
    // driver read the selected device while the platform plugin and graphics
    // context are initialized, so this cannot move into Application::run().
    // A missing GPU or unreadable sysfs only leaves the system choice intact.
    kdockw::GpuPreference gpuPreference = kdockw::GpuPreference::Automatic;
    if (parser.isSet(gpuPreferenceOption)) {
        const auto parsed = kdockw::gpuPreferenceFromKey(parser.value(gpuPreferenceOption));
        if (parsed) {
            gpuPreference = *parsed;
        } else {
            qWarning("Unknown --gpu-preference value '%s'; using the configured preference",
                     qPrintable(parser.value(gpuPreferenceOption)));
        }
    } else if (!qEnvironmentVariable("KDOCKW_GPU_PREFERENCE").isEmpty()) {
        if (const auto parsed = kdockw::gpuPreferenceFromKey(qEnvironmentVariable("KDOCKW_GPU_PREFERENCE"))) {
            gpuPreference = *parsed;
        }
    } else {
        const KConfigGroup graphics(kdockw::applicationConfig(), QStringLiteral("Graphics"));
        gpuPreference = kdockw::gpuPreferenceFromInt(graphics.readEntry(QStringLiteral("GpuPreference"), 0));
    }
    const kdockw::GraphicsTopology gpuTopology = kdockw::detectGraphicsTopology();
    const kdockw::GpuLaunchPlan gpuPlan = kdockw::planGpuSelection(gpuPreference, gpuTopology);
    kdockw::applyStartupGpuSelection(gpuPlan, gpuTopology);
    qInfo("Graphics preference: requested=%s effective=%s device=%s reason=%s",
          qPrintable(kdockw::gpuPreferenceKey(gpuPlan.requested)),
          qPrintable(kdockw::gpuPreferenceKey(gpuPlan.effective)),
          qPrintable(gpuPlan.deviceCardName.isEmpty() ? QStringLiteral("system") : gpuPlan.deviceCardName + QLatin1Char(' ') + gpuPlan.deviceName),
          qPrintable(gpuPlan.reason));

    kdockw::Application app(argc, argv);
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    // A launcher-owned diagnostic session must never fall back to the
    // production kdockwrc when its explicit absolute config path is missing.
    if (qEnvironmentVariable("KDOCKW_DIAGNOSTIC_SESSION") == QLatin1String("1")
        && kdockw::diagnosticConfigPath().isEmpty()) {
        qCritical("Diagnostic session requires an absolute KDOCKW_DIAGNOSTIC_CONFIG path");
        return 1;
    }
#endif
    // Let KI18n hook the Q*Application instance for runtime language-change
    // notifications; the earlier call also supports headless metadata setup.
    KLocalizedString::setApplicationDomain(QByteArrayLiteral("kdockw"));
    // Now KI18n has a Q*Application instance and can load catalogs reliably.
    // Prefer a build-tree catalog for an uninstalled candidate. Installed
    // binaries explicitly add their own prefix's catalog directory so a stale
    // /usr/local catalog cannot shadow a newer packaged /usr catalog.
    const QDir appDir(QCoreApplication::applicationDirPath());
    const QString buildLocaleDir = appDir.filePath(QStringLiteral("../src/locale"));
    if (QDir(buildLocaleDir).exists()) {
        KLocalizedString::addDomainLocaleDir(QByteArrayLiteral("kdockw"), buildLocaleDir);
    } else {
        const QString installedLocaleDir = appDir.filePath(QStringLiteral(KDOCKW_INSTALL_LOCALE_RELATIVE_PATH));
        if (QDir(installedLocaleDir).exists()) {
            KLocalizedString::addDomainLocaleDir(QByteArrayLiteral("kdockw"), installedLocaleDir);
        }
    }
    const KConfigGroup general(kdockw::applicationConfig(), QStringLiteral("General"));
    kdockw::Application::applyLanguagePreference(general.readEntry(QStringLiteral("Language"), QStringLiteral("system")));
    (void)kdockw::diagnosticConfigPath();
    (void)kdockw::diagnosticTaskLoggingEnabled();
    (void)kdockw::diagnosticReleaseMockModeEnabled();
    (void)kdockw::diagnosticReleaseMockApiUrl();
    (void)kdockw::diagnosticReleaseOpenLogPath();
    (void)kdockw::diagnosticPlasmaConfigHome();
    (void)kdockw::diagnosticDownloadsDirectory();
    (void)kdockw::diagnosticUpdateIntervalSeconds();
    (void)kdockw::diagnosticUpdateRetrySeconds();
    kdockw::IconDiagnostics::prepareProcessEnvironment();
    aboutData = kdockw::Application::makeAboutData();
    // Pass 2: QApplication has removed its own options; anything left that
    // the parser does not know is an error.
    parser.setSingleDashWordOptionMode(QCommandLineParser::ParseAsCompactedShortOptions);
    parser.process(app);
    aboutData.processCommandLine(&parser); // applies --desktopfile to aboutData
    return app.run(aboutData);
}
