// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#include "application.h"

#include "config/applicationconfig.h"
#include "kdockw.h"
#include "models/dockactions.h"
#include "models/dockentry.h"
#include "models/dockmodel.h"
#include "models/downloadsstackmodel.h"
#include "models/mediaartworkitem.h"
#include "models/folderstackmodel.h"
#include "models/launcherentrytracker.h"
#include "models/notificationtracker.h"
#include "models/plasmafavoritesreader.h"
#include "models/taskiconprovider.h"
#include "platform/gpuseselection.h"
#include "style/plasmadtheme.h"
#include "update/releaseupdatechecker.h"
#include "scenegraph/clippedpipewiresourceitem.h"
#include "shell/dockshell.h"
#include "shell/dockview.h"
#include "shell/dockvisibilitycontroller.h"
#include "shell/multidockmanager.h"
#include "utils/springzoomcontroller.h"
#include "utils/launcherresizecontroller.h"
#include "shell/outputordermonitor.h"

#include <KAboutData>
#include <KActionCollection>
#include <KConfigGroup>
#include <KCrash>
#include <KDBusService>
#include <KGlobalAccel>
#include <KLocalizedString>
#include <KSharedConfig>
#include <KNotification>

#include <QAction>
#include <QEvent>
#include <QFileInfo>
#include <QIcon>
#include <QLoggingCategory>
#include <QLocale>
#include <QQuickStyle>
#include <QTimer>
#include <QtQml>

#include <algorithm>
#include <clocale>

Q_LOGGING_CATEGORY(lcApp, "kdockw.app")

// Static library resources must be explicitly initialized.
// Must be called from global namespace, not inside kdockw namespace.
static void initResources()
{
    Q_INIT_RESOURCE(qml);
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    Q_INIT_RESOURCE(diagnostic);
#endif
}

namespace kdockw
{

Application::Application(int &argc, char **argv)
    : QApplication(argc, argv)
{
}

Application::~Application()
{
    TaskIconProvider::clearRawIcons();
}

KAboutData Application::makeAboutData(bool localized)
{
    const QString displayName = localized ? i18n("KDockW") : QStringLiteral("KDockW");
    const QString description = localized ? i18n("KDE Dock for Wayland") : QStringLiteral("KDE Dock for Wayland");
    const QString copyright = localized ? i18n("(C) 2026 Krema contributors and KDockW contributors. Based on Krema, originally created by Byeonghoon Yoo.")
                                         : QStringLiteral("(C) 2026 Krema contributors and KDockW contributors. Based on Krema, originally created by Byeonghoon Yoo.");
    KAboutData aboutData(QStringLiteral("kdockw"), displayName, QStringLiteral(KDOCKW_VERSION_STRING), description, KAboutLicense::GPL_V3, copyright);
    aboutData.setLicense(KAboutLicense::GPL_V3, KAboutLicense::OrLaterVersions);
    const QString maintainer = localized ? i18n("thicking") : QStringLiteral("thicking");
    const QString maintainerTask = localized ? i18nc("@info:credit", "Developer and maintainer; author of KDockW's independent direction")
                                             : QStringLiteral("Developer and maintainer; author of KDockW's independent direction");
    aboutData.addAuthor(maintainer, maintainerTask, {}, QStringLiteral("https://github.com/thicking"));

    const QString originalAuthor = localized ? i18n("Byeonghoon Yoo") : QStringLiteral("Byeonghoon Yoo");
    const QString originalAuthorTask = localized ? i18nc("@info:credit", "Original author of Krema, the project KDockW is based on")
                                                 : QStringLiteral("Original author of Krema, the project KDockW is based on");
    aboutData.addAuthor(originalAuthor, originalAuthorTask, QStringLiteral("bhyoo@bhyoo.com"), QStringLiteral("https://github.com/isac322/krema"));
    aboutData.setOrganizationDomain(QByteArrayLiteral("thicking.com"));
    aboutData.setHomepage(QStringLiteral("https://github.com/thicking/kdockw"));
    aboutData.setBugAddress(QByteArrayLiteral("https://github.com/thicking/kdockw/issues"));
    aboutData.setDesktopFileName(QStringLiteral("com.thicking.kdockw"));
    aboutData.setProgramLogo(QIcon::fromTheme(QStringLiteral("com.thicking.kdockw")));
    return aboutData;
}

void Application::applyLanguagePreference(const QString &language)
{
    if (language == QLatin1String("ru")) {
        KLocalizedString::setLanguages({QStringLiteral("ru")});
        if (!std::setlocale(LC_MESSAGES, "ru_RU.UTF-8")) {
            qCWarning(lcApp) << "Russian locale ru_RU.UTF-8 is unavailable; KI18n will use its English source strings where needed";
        }
        QLocale::setDefault(QLocale(QLocale::Russian, QLocale::Russia));
    } else if (language == QLatin1String("en")) {
        KLocalizedString::setLanguages({QStringLiteral("en")});
        if (!std::setlocale(LC_MESSAGES, "en_US.UTF-8")) {
            std::setlocale(LC_MESSAGES, "C.UTF-8");
        }
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    } else {
        KLocalizedString::clearLanguages();
        std::setlocale(LC_MESSAGES, "");
        QLocale::setDefault(QLocale::system());
    }

    // KLocalizedQmlContext watches this application event and queues
    // QQmlEngine::retranslate() after KI18n has processed the new language.
    // Keep retranslation asynchronous: calling it here would run inside the
    // settings control's change handler, before the QML event has unwound.
    QEvent event(QEvent::LanguageChange);
    QCoreApplication::sendEvent(QCoreApplication::instance(), &event);
}

void Application::connectSettingsAutoSave(KDockWSettings *settings, QObject *context)
{
    constexpr int shadowSaveDebounceMs = 180;
    auto *shadowSaveTimer = new QTimer(context);
    shadowSaveTimer->setSingleShot(true);
    auto saveSettings = [settings, shadowSaveTimer]() {
        shadowSaveTimer->stop();
        settings->save();
    };
    // Shadow sliders update the live in-memory settings on every input sample,
    // but writing the complete KConfig file for each sample blocks the GUI
    // thread. Coalesce the continuous shadow controls and flush on shutdown.
    connect(shadowSaveTimer, &QTimer::timeout, context, saveSettings);
    const auto scheduleShadowSave = [shadowSaveTimer]() {
        shadowSaveTimer->start(shadowSaveDebounceMs);
    };
    if (auto *application = QCoreApplication::instance()) {
        connect(application, &QCoreApplication::aboutToQuit, context, [settings, shadowSaveTimer]() {
            if (shadowSaveTimer->isActive()) {
                shadowSaveTimer->stop();
                settings->save();
            }
        });
    }
    connect(settings, &KDockWSettings::IconSizeChanged, context, saveSettings);
    connect(settings, &KDockWSettings::CheckForUpdatesAutomaticallyChanged, context, saveSettings);
    connect(settings, &KDockWSettings::UpdateChannelChanged, context, saveSettings);
    connect(settings, &KDockWSettings::NotifyAboutUpdatesChanged, context, saveSettings);
    connect(settings, &KDockWSettings::IconSpacingChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ContentPaddingLeftChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ContentPaddingRightChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ContentPaddingTopChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ContentPaddingBottomChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ContentAlignmentChanged, context, saveSettings);
    connect(settings, &KDockWSettings::IconOpacityChanged, context, saveSettings);
    connect(settings, &KDockWSettings::IconOpacityActiveChanged, context, saveSettings);
    connect(settings, &KDockWSettings::IconOpacityInactiveChanged, context, saveSettings);
    connect(settings, &KDockWSettings::IconOpacityMinimizedChanged, context, saveSettings);
    connect(settings, &KDockWSettings::MaxZoomFactorChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ZoomStyleChanged, context, saveSettings);
    connect(settings, &KDockWSettings::MagnificationModeChanged, context, saveSettings);
    connect(settings, &KDockWSettings::SpringStiffnessChanged, context, saveSettings);
    connect(settings, &KDockWSettings::SpringDampingChanged, context, saveSettings);
    connect(settings, &KDockWSettings::SpringSpeedChanged, context, saveSettings);
    connect(settings, &KDockWSettings::DockShowHideAnimationEnabledChanged, context, saveSettings);
    connect(settings, &KDockWSettings::DockShowHideAnimationDurationChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ZoomAnimationPresetChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ZoomInDurationChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ZoomOutDurationChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ZoomInEasingChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ZoomOutEasingChanged, context, saveSettings);
    connect(settings, &KDockWSettings::CornerRadiusChanged, context, saveSettings);
    connect(settings, &KDockWSettings::FloatingChanged, context, saveSettings);
    connect(settings, &KDockWSettings::FloatingMarginChanged, context, saveSettings);
    connect(settings, &KDockWSettings::WindowGapChanged, context, saveSettings);
    connect(settings, &KDockWSettings::BackgroundOpacityChanged, context, saveSettings);
    connect(settings, &KDockWSettings::BackgroundStyleChanged, context, saveSettings);
    connect(settings, &KDockWSettings::TintColorChanged, context, saveSettings);
    connect(settings, &KDockWSettings::AcrylicUseCustomColorChanged, context, saveSettings);
    connect(settings, &KDockWSettings::AcrylicTintColorChanged, context, saveSettings);
    connect(settings, &KDockWSettings::PopupBackgroundOpacityChanged, context, saveSettings);
    connect(settings, &KDockWSettings::PopupBlurEnabledChanged, context, saveSettings);
    connect(settings, &KDockWSettings::VisibilityModeChanged, context, saveSettings);
    connect(settings, &KDockWSettings::EdgeChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ShowDelayChanged, context, saveSettings);
    connect(settings, &KDockWSettings::HideDelayChanged, context, saveSettings);
    connect(settings, &KDockWSettings::PreviewEnabledChanged, context, saveSettings);
    connect(settings, &KDockWSettings::CpuOnlyPreviewCaptureChanged, context, saveSettings);
    connect(settings, &KDockWSettings::SingleWindowClickActionChanged, context, saveSettings);
    connect(settings, &KDockWSettings::PreviewThumbnailSizeChanged, context, saveSettings);
    connect(settings, &KDockWSettings::PreviewMaximumHeightChanged, context, saveSettings);
    connect(settings, &KDockWSettings::PreviewCardPaddingChanged, context, saveSettings);
    connect(settings, &KDockWSettings::PreviewDockGapChanged, context, saveSettings);
    connect(settings, &KDockWSettings::PreviewHoverDelayChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ActivateWindowOnExternalDragChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ExternalDragActivationDelayChanged, context, saveSettings);
    connect(settings, &KDockWSettings::PreviewHideDelayChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ShadowEnabledChanged, context, saveSettings);
    connect(settings, &KDockWSettings::GroupedWindowClickActionChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ShadowLightXChanged, context, scheduleShadowSave);
    connect(settings, &KDockWSettings::ShadowLightYChanged, context, scheduleShadowSave);
    connect(settings, &KDockWSettings::ShadowDirectionAngleChanged, context, scheduleShadowSave);
    connect(settings, &KDockWSettings::ShadowLightZChanged, context, scheduleShadowSave);
    connect(settings, &KDockWSettings::ShadowLightRadiusChanged, context, scheduleShadowSave);
    connect(settings, &KDockWSettings::ShadowColorChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ShadowIntensityChanged, context, scheduleShadowSave);
    connect(settings, &KDockWSettings::ShadowElevationChanged, context, scheduleShadowSave);
    connect(settings, &KDockWSettings::IconNormalizationChanged, context, saveSettings);
    connect(settings, &KDockWSettings::AttentionAnimationChanged, context, saveSettings);
    connect(settings, &KDockWSettings::AttentionAnimationEnabledChanged, context, saveSettings);
    connect(settings, &KDockWSettings::AttentionAnimationIntensityChanged, context, saveSettings);
    connect(settings, &KDockWSettings::LaunchBounceEnabledChanged, context, saveSettings);
    connect(settings, &KDockWSettings::LaunchBounceIntensityChanged, context, saveSettings);
    connect(settings, &KDockWSettings::LaunchBounceSpeedChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ClickBounceEnabledChanged, context, saveSettings);
    connect(settings, &KDockWSettings::VirtualDesktopModeChanged, context, saveSettings);
    connect(settings, &KDockWSettings::OtherDesktopOpacityChanged, context, saveSettings);
    connect(settings, &KDockWSettings::MonitorModeChanged, context, saveSettings);
    connect(settings, &KDockWSettings::SelectedOutputsChanged, context, saveSettings);
    connect(settings, &KDockWSettings::FollowActiveTriggerChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ScreenTransitionChanged, context, saveSettings);
    connect(settings, &KDockWSettings::IconScaleChanged, context, saveSettings);
    connect(settings, &KDockWSettings::AttentionAnimationDurationChanged, context, saveSettings);
    connect(settings, &KDockWSettings::BadgeDisplayModeChanged, context, saveSettings);
    connect(settings, &KDockWSettings::BadgeBackgroundColorChanged, context, saveSettings);
    connect(settings, &KDockWSettings::BadgeTextColorChanged, context, saveSettings);
    connect(settings, &KDockWSettings::BadgeFontWeightChanged, context, saveSettings);
    connect(settings, &KDockWSettings::BadgeTextSizePercentChanged, context, saveSettings);
    connect(settings, &KDockWSettings::RunningIndicatorStyleChanged, context, saveSettings);
    connect(settings, &KDockWSettings::RunningIndicatorPositionChanged, context, saveSettings);
    connect(settings, &KDockWSettings::RunningIndicatorSizeChanged, context, saveSettings);
    connect(settings, &KDockWSettings::RunningIndicatorColorModeChanged, context, saveSettings);
    connect(settings, &KDockWSettings::RunningIndicatorColorChanged, context, saveSettings);
    connect(settings, &KDockWSettings::UseSystemColorChanged, context, saveSettings);
    connect(settings, &KDockWSettings::UseAccentColorChanged, context, saveSettings);
    connect(settings, &KDockWSettings::DodgeActiveOnlyChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ReserveScreenSpaceChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ReservationStrategyChanged, context, saveSettings);
    connect(settings, &KDockWSettings::SeparateLaunchersChanged, context, saveSettings);
    connect(settings, &KDockWSettings::TaskZoneSeparatorVisibleChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ApplicationLauncherStyleChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ApplicationLauncherCompactCloseButtonChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ApplicationLauncherShowPageCounterChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ApplicationLauncherLaunchpadWidthChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ApplicationLauncherLaunchpadHeightChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ApplicationLauncherStartWidthChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ApplicationLauncherStartHeightChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ApplicationLauncherHierarchicalWidthChanged, context, saveSettings);
    connect(settings, &KDockWSettings::ApplicationLauncherHierarchicalHeightChanged, context, saveSettings);
    connect(settings, &KDockWSettings::MediaPlayerEnabledChanged, context, saveSettings);
    connect(settings, &KDockWSettings::MediaPlayerDisplayModeChanged, context, saveSettings);
    connect(settings, &KDockWSettings::MediaPlayerExpandedWidthChanged, context, saveSettings);
    connect(settings, &KDockWSettings::MediaPlayerUseArtworkChanged, context, saveSettings);
    connect(settings, &KDockWSettings::MediaPlayerAutoVisibilityChanged, context, saveSettings);
    connect(settings, &KDockWSettings::MediaPlayerShowPausedChanged, context, saveSettings);
    connect(settings, &KDockWSettings::MediaPlayerStoppedHideDelayChanged, context, saveSettings);
    connect(settings, &KDockWSettings::MediaPlayerHoverPopupChanged, context, saveSettings);
    connect(settings, &KDockWSettings::MediaPlayerHoverDelayChanged, context, saveSettings);
    connect(settings, &KDockWSettings::MediaPlayerShowVolumeChanged, context, saveSettings);
    connect(settings, &KDockWSettings::MediaPlayerVolumeModeChanged, context, saveSettings);
    connect(settings, &KDockWSettings::MediaPlayerShowSourceChanged, context, saveSettings);
    connect(settings, &KDockWSettings::DownloadsStackWidgetConfiguredChanged, context, saveSettings);
    connect(settings, &KDockWSettings::DownloadsStackModeChanged, context, saveSettings);
    connect(settings, &KDockWSettings::DownloadsStackIconStyleChanged, context, saveSettings);
    connect(settings, &KDockWSettings::DownloadsStackCurvedStyleChanged, context, saveSettings);
    connect(settings, &KDockWSettings::DownloadsStackCurvedDirectionChanged, context, saveSettings);
    connect(settings, &KDockWSettings::DownloadsStackLabelPositionChanged, context, saveSettings);
    connect(settings, &KDockWSettings::DownloadsStackCustomIconNameChanged, context, saveSettings);
    connect(settings, &KDockWSettings::DownloadsStackCustomIconPathChanged, context, saveSettings);
    connect(settings, &KDockWSettings::DownloadsStackSortModeChanged, context, saveSettings);
    connect(settings, &KDockWSettings::DownloadsStackShowProgressChanged, context, saveSettings);
    connect(settings, &KDockWSettings::DownloadsStackCompletionAnimationChanged, context, saveSettings);
    connect(settings, &KDockWSettings::StartPinnedApplicationsChanged, context, saveSettings);
    connect(settings, &KDockWSettings::LaunchpadFoldersChanged, context, saveSettings);
    connect(settings, &KDockWSettings::LaunchpadItemOrderChanged, context, saveSettings);
    connect(settings, &KDockWSettings::StartFavoritesImportAttemptedChanged, context, saveSettings);
    connect(settings, &KDockWSettings::StartFavoritesImportStatusChanged, context, saveSettings);
    connect(settings, &KDockWSettings::GpuPreferenceChanged, context, saveSettings);
    connect(settings, &KDockWSettings::LanguageChanged, context, [settings, saveSettings]() {
        Application::applyLanguagePreference(settings->language());
        saveSettings();
    });
}

void Application::migrateLegacySettings(KDockWSettings *settings)
{
    // Keep the v0.4.x launcher list intact while seeding the typed, ordered
    // entry format. The dock still reads PinnedLaunchers until the mixed model
    // is integrated, so this migration cannot change the current rendering.
    const bool hadExistingConfig = QFileInfo(settings->config()->name()).isFile();
    KConfigGroup group = settings->config()->group(QStringLiteral("General"));
    KConfigGroup mediaPlayerGroup = settings->config()->group(QStringLiteral("MediaPlayer"));
    bool migratedDockEntries = false;
    bool migratedVolumeMode = false;
    if (!group.hasKey(QStringLiteral("DockEntries"))) {
        settings->setDockEntries(DockEntriesCodec::encode(DockEntriesCodec::fromLegacyLaunchers(settings->pinnedLaunchers())));
        migratedDockEntries = true;
    }

    // v0.7.0 only controlled the selected player through MPRIS. Preserve that
    // behavior for an existing config; a fresh installation gets the new
    // Automatic mode declared by the KConfigXT default.
    if (!mediaPlayerGroup.hasKey(QStringLiteral("MediaPlayerVolumeMode"))) {
        settings->setMediaPlayerVolumeMode(hadExistingConfig ? 1 : 0);
        migratedVolumeMode = true;
    }

    // KDockW 0.10 stored a single ZoomAnimationDuration (only when changed from
    // its 100 ms default) applied with an ease-out curve to both directions.
    // Map it to the Custom preset with the same duration and easing, so the
    // upgraded dock keeps exactly the old feel, and drop the obsolete key.
    const QString legacyKey = QStringLiteral("ZoomAnimationDuration");
    if (!group.hasKey(legacyKey)) {
        if (migratedDockEntries || migratedVolumeMode) {
            settings->save();
        }
        return;
    }

    if (!group.hasKey(QStringLiteral("ZoomAnimationPreset"))) {
        constexpr int customPreset = 4;
        constexpr int easeOut = 2;
        const int duration = std::clamp(group.readEntry(legacyKey, 100), 0, 1000);
        settings->setZoomAnimationPreset(customPreset);
        settings->setZoomInDuration(duration);
        settings->setZoomOutDuration(duration);
        settings->setZoomInEasing(easeOut);
        settings->setZoomOutEasing(easeOut);
    }

    group.deleteEntry(legacyKey);
    settings->save();
}

int Application::run(const KAboutData &aboutData)
{
    // Ensure Qt Quick Controls use the KDE Plasma style (needed for Kirigami theming)
    if (QQuickStyle::name().isEmpty()) {
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
    }

    // Initialize KDE crash handler (must be called early)
    KCrash::initialize();

    // Set up KDE application metadata (required for KGlobalAccel, D-Bus, etc.);
    // also sets the desktop file name.
    KAboutData::setApplicationData(aboutData);
    setWindowIcon(QIcon::fromTheme(QStringLiteral("com.thicking.kdockw")));

    // Enforce single instance via D-Bus (exits if another instance is already running)
    KDBusService service(KDBusService::Unique);
    connect(&service, &KDBusService::activateRequested, this, [](const QStringList &args, const QString &) {
        qCInfo(lcApp) << "Another instance attempted to start, ignoring. args:" << args;
    });

    // Initialize Qt resources from static library
    initResources();

    // Opt into the layer-shell platform plugin. Equivalent to the deprecated
    // LayerShellQt::Shell::useLayerShell() (it only sets this variable); must
    // happen before the first QWindow is created.
    const bool hadShellIntegration = qEnvironmentVariableIsSet("QT_WAYLAND_SHELL_INTEGRATION");
    const QByteArray previousShellIntegration = qgetenv("QT_WAYLAND_SHELL_INTEGRATION");
    qputenv("QT_WAYLAND_SHELL_INTEGRATION", "layer-shell");

    // Load settings from KConfig (~/.config/kdockwrc)
    m_settings = std::make_unique<KDockWSettings>();
    m_settings->setSharedConfig(applicationConfig());
    m_settings->load();
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    // Keep the user's launcher/window associations in a fresh diagnostic
    // config without redirecting Plasma's XDG paths. The production config is
    // read-only here; all subsequent writes go to the diagnostic file.
    if (!diagnosticConfigPath().isEmpty()) {
        KConfigGroup diagnosticGeneral(m_settings->config(), QStringLiteral("General"));
        if (!diagnosticGeneral.hasKey(QStringLiteral("PinnedLaunchers"))) {
            const KConfigGroup userGeneral(KSharedConfig::openConfig(QStringLiteral("kdockwrc")), QStringLiteral("General"));
            if (userGeneral.hasKey(QStringLiteral("PinnedLaunchers"))) {
                m_settings->setPinnedLaunchers(userGeneral.readEntry(QStringLiteral("PinnedLaunchers"), QStringList{}));
                m_settings->save();
            }
        }
    }
#endif
    applyLanguagePreference(m_settings->language());
    migrateLegacySettings(m_settings.get());

    const bool diagnosticReleaseMock = diagnosticReleaseMockModeEnabled();
    const QUrl releaseApiEndpoint = diagnosticReleaseMock ? diagnosticReleaseMockApiUrl() : ReleaseUpdateChecker::releasesApiUrl();
    m_releaseUpdateChecker = std::make_unique<ReleaseUpdateChecker>(m_settings.get(),
                                                                    QStringLiteral(KDOCKW_VERSION_STRING),
                                                                    releaseApiEndpoint,
                                                                    this,
                                                                    15000,
                                                                    diagnosticReleaseMock,
                                                                    diagnosticReleaseOpenLogPath());
    connect(m_releaseUpdateChecker.get(), &ReleaseUpdateChecker::newReleaseAvailable, this, [this](const QString &version, const QUrl &url) {
        if (url != canonicalReleaseUrl(version)) {
            return;
        }
        auto *notification = new KNotification(QStringLiteral("release-update"), KNotification::CloseOnTimeout, this);
        if (isPublicPrereleaseVersion(version)) {
            notification->setTitle(i18n("KDockW %1 is available", releaseDisplayVersion(version)));
            notification->setText(i18n("Pre-release version. Installed version %1. Open the release page?",
                                       m_releaseUpdateChecker->installedVersion()));
        } else {
            notification->setTitle(i18n("New KDockW version %1 is available", version));
            notification->setText(i18n("Installed version %1. Open the release page?", m_releaseUpdateChecker->installedVersion()));
        }
        notification->setIconName(QStringLiteral("com.thicking.kdockw"));
        if (auto *action = notification->addDefaultAction(i18n("Open release"))) {
            connect(action, &KNotificationAction::activated, this, [this, url, version] {
                m_releaseUpdateChecker->openReleasePageForVersion(version, url);
            });
        }
        notification->sendEvent();
    });

    // Create data model
    m_dockModel = std::make_unique<DockModel>(nullptr, m_settings.get());
    m_dockModel->setPinnedLaunchers(m_settings->pinnedLaunchers());
    m_dockModel->loadDockEntries(m_settings->dockEntries());
    if (!m_settings->mediaPlayerWidgetConfigured()) {
        if (m_settings->mediaPlayerEnabled() && !m_dockModel->dockEntriesModel()->hasMediaPlayer()) {
            m_dockModel->dockEntriesModel()->appendMediaPlayer(QStringLiteral("end"));
        }
        m_settings->setMediaPlayerWidgetConfigured(true);
        m_settings->setDockEntries(m_dockModel->dockEntries());
        m_settings->save();
    }
    if (!m_settings->downloadsStackWidgetConfigured()) {
        if (!m_dockModel->dockEntriesModel()->hasDownloadsStack()) {
            m_dockModel->dockEntriesModel()->appendDownloadsStack(QStringLiteral("end"));
        }
        m_settings->setDownloadsStackWidgetConfigured(true);
        m_settings->setDockEntries(m_dockModel->dockEntries());
        m_settings->save();
    }
    m_dockModel->setSeparateLaunchers(m_settings->separateLaunchers());
    m_dockModel->setMediaPlayerEnabled(m_settings->mediaPlayerEnabled());
    m_dockModel->dockPresentationModel()->setMediaPlayerDisplayMode(m_settings->mediaPlayerDisplayMode());
    m_dockModel->dockPresentationModel()->setMediaPlayerExpandedWidth(m_settings->mediaPlayerExpandedWidth());

    // Create notification trackers (before QML loading)
    m_notificationTracker = std::make_unique<NotificationTracker>();
    m_launcherEntryTracker = std::make_unique<LauncherEntryTracker>();
    m_downloadsStackModel = std::make_unique<DownloadsStackModel>(m_launcherEntryTracker.get());
    m_downloadsStackModel->setSortMode(m_settings->downloadsStackSortMode());

    // Graphics selection is decided in main() before QApplication; this
    // object exposes the decision and the active renderer to the settings UI.
    m_graphicsSelection = std::make_unique<GraphicsSelection>();
    auto *graphicsSelection = m_graphicsSelection.get();
    qmlRegisterSingletonType<GraphicsSelection>("com.thicking.kdockw", 1, 0, "DockGraphics",
                                                [graphicsSelection](QQmlEngine *, QJSEngine *) -> QObject * {
                                                    QQmlEngine::setObjectOwnership(graphicsSelection, QQmlEngine::CppOwnership);
                                                    return graphicsSelection;
                                                });

    // Register global QML singletons (must be before any QML loading)
    // Use qmlRegisterSingletonType (not qmlRegisterSingletonInstance) so multiple
    // QML engines (dock + settings window) can access the same C++ objects.
    m_plasmaTheme = std::make_unique<PlasmaDesktopTheme>();
    auto *plasmaTheme = m_plasmaTheme.get();
    qmlRegisterSingletonType<PlasmaDesktopTheme>("com.thicking.kdockw", 1, 0, "DockTheme", [plasmaTheme](QQmlEngine *, QJSEngine *) -> QObject * {
        QQmlEngine::setObjectOwnership(plasmaTheme, QQmlEngine::CppOwnership);
        return plasmaTheme;
    });
    auto *model = m_dockModel.get();
    qmlRegisterSingletonType<DockModel>("com.thicking.kdockw", 1, 0, "DockModel", [model](QQmlEngine *, QJSEngine *) -> QObject * {
        QQmlEngine::setObjectOwnership(model, QQmlEngine::CppOwnership);
        return model;
    });
    auto *settings = m_settings.get();
    qmlRegisterSingletonType<KDockWSettings>("com.thicking.kdockw", 1, 0, "DockSettings", [settings](QQmlEngine *, QJSEngine *) -> QObject * {
        QQmlEngine::setObjectOwnership(settings, QQmlEngine::CppOwnership);
        return settings;
    });
    auto *updateChecker = m_releaseUpdateChecker.get();
    qmlRegisterSingletonType<ReleaseUpdateChecker>("com.thicking.kdockw", 1, 0, "UpdateChecker", [updateChecker](QQmlEngine *, QJSEngine *) -> QObject * {
        QQmlEngine::setObjectOwnership(updateChecker, QQmlEngine::CppOwnership);
        return updateChecker;
    });
    auto *tracker = m_notificationTracker.get();
    qmlRegisterSingletonType<NotificationTracker>("com.thicking.kdockw", 1, 0, "NotificationTracker", [tracker](QQmlEngine *, QJSEngine *) -> QObject * {
        QQmlEngine::setObjectOwnership(tracker, QQmlEngine::CppOwnership);
        return tracker;
    });
    auto *launcherEntries = m_launcherEntryTracker.get();
    qmlRegisterSingletonType<LauncherEntryTracker>("com.thicking.kdockw", 1, 0, "LauncherEntryTracker", [launcherEntries](QQmlEngine *, QJSEngine *) -> QObject * {
        QQmlEngine::setObjectOwnership(launcherEntries, QQmlEngine::CppOwnership);
        return launcherEntries;
    });
    auto *downloadsStack = m_downloadsStackModel.get();
    qmlRegisterSingletonType<DownloadsStackModel>("com.thicking.kdockw", 1, 0, "DownloadsStack",
                                                  [downloadsStack](QQmlEngine *, QJSEngine *) -> QObject * {
        QQmlEngine::setObjectOwnership(downloadsStack, QQmlEngine::CppOwnership);
        return downloadsStack;
    });
    qmlRegisterType<ClippedPipeWireSourceItem>("com.thicking.kdockw", 1, 0, "ClippedPipeWireSourceItem");
    qmlRegisterType<SpringZoomController>("com.thicking.kdockw", 1, 0, "SpringZoomController");
    qmlRegisterType<LauncherResizeController>("com.thicking.kdockw", 1, 0, "LauncherResizeController");
    qmlRegisterType<FolderStackModel>("com.thicking.kdockw", 1, 0, "FolderStackModel");
    qmlRegisterType<PlasmaFavoritesReader>("com.thicking.kdockw", 1, 0, "PlasmaFavoritesReader");
    qmlRegisterType<MediaArtworkItem>("com.thicking.kdockw", 1, 0, "MediaArtworkItem");

    // Create and initialize the multi-dock manager (creates DockShell(s) based on monitor mode).
    // Placement uses the Plasma primary output (kde_output_order_v1); wait for
    // KWin's first order list when the protocol is present so the dock does not
    // briefly land on the wrong (first-announced) output before moving.
    m_dockManager = std::make_unique<MultiDockManager>(m_settings.get(), m_dockModel.get(), m_notificationTracker.get(), this);
    auto *outputOrder = OutputOrderMonitor::instance();
    // DockView reads its diagnostic flags in initialize(). Keep the internal
    // KDOCKW_* environment alive until the dock manager has actually been
    // created, including the deferred output-order path.
    const auto initializeDockManager = [this] {
        m_dockManager->initialize();
#ifdef KDOCKW_DIAGNOSTIC_BUILD
        // A QA session can open a settings page without pointer input; the
        // variable is read before the internal diagnostic environment is
        // cleared.
        if (const QString page = qEnvironmentVariable("KDOCKW_DIAGNOSTIC_OPEN_SETTINGS"); !page.isEmpty()) {
            m_dockManager->openDiagnosticSettingsPage(page);
        }
#endif
        clearDiagnosticLaunchEnvironment();
    };
    if (outputOrder->orderReady()) {
        initializeDockManager();
    } else {
        connect(outputOrder, &OutputOrderMonitor::orderReadyChanged, this, initializeDockManager);
    }

    // Apply initial virtual desktop display mode
    m_dockModel->setVirtualDesktopMode(m_settings->virtualDesktopMode());

    // Auto-save pinned launchers when they change on any shell
    connect(m_dockManager.get(), &MultiDockManager::pinnedLaunchersChanged, this, [this]() {
        m_settings->setPinnedLaunchers(m_dockModel->pinnedLaunchers());
        m_settings->save();
    });

    connect(m_dockModel.get(), &DockModel::dockEntriesChanged, this, [this]() {
        m_settings->setDockEntries(m_dockModel->dockEntries());
        m_settings->save();
    });

    // Auto-save on any setting change
    auto *s = m_settings.get();
    connectSettingsAutoSave(s, this);

    // Virtual desktop mode change
    connect(s, &KDockWSettings::VirtualDesktopModeChanged, this, [this]() {
        m_dockModel->setVirtualDesktopMode(m_settings->virtualDesktopMode());
    });

    // Keep task partitioning in sync with the live settings page.
    connect(s, &KDockWSettings::SeparateLaunchersChanged, this, [this]() {
        m_dockModel->setSeparateLaunchers(m_settings->separateLaunchers());
    });
    connect(s, &KDockWSettings::MediaPlayerDisplayModeChanged, this, [this]() {
        m_dockModel->dockPresentationModel()->setMediaPlayerDisplayMode(m_settings->mediaPlayerDisplayMode());
    });
    connect(s, &KDockWSettings::MediaPlayerVolumeModeChanged, this, [this]() {
        m_dockModel->mediaPlayerController()->setVolumeControlMode(m_settings->mediaPlayerVolumeMode());
    });
    connect(s, &KDockWSettings::MediaPlayerExpandedWidthChanged, this, [this]() {
        m_dockModel->dockPresentationModel()->setMediaPlayerExpandedWidth(m_settings->mediaPlayerExpandedWidth());
    });
    connect(s, &KDockWSettings::MediaPlayerEnabledChanged, this, [this]() {
        if (m_settings->mediaPlayerEnabled() && !m_dockModel->dockEntriesModel()->hasMediaPlayer()) {
            m_dockModel->dockEntriesModel()->appendMediaPlayer(QStringLiteral("center"));
        }
        m_dockModel->setMediaPlayerEnabled(m_settings->mediaPlayerEnabled());
    });
    const auto updateMediaVisibilityPolicy = [this] {
        m_dockModel->mediaPlayerController()->setVisibilityPolicy(
            m_settings->mediaPlayerAutoVisibility(), m_settings->mediaPlayerShowPaused(),
            m_settings->mediaPlayerStoppedHideDelay() * 1000);
    };
    connect(s, &KDockWSettings::MediaPlayerAutoVisibilityChanged, this, updateMediaVisibilityPolicy);
    connect(s, &KDockWSettings::MediaPlayerShowPausedChanged, this, updateMediaVisibilityPolicy);
    connect(s, &KDockWSettings::MediaPlayerStoppedHideDelayChanged, this, updateMediaVisibilityPolicy);
    connect(s, &KDockWSettings::DownloadsStackSortModeChanged, this, [this] {
        m_downloadsStackModel->setSortMode(m_settings->downloadsStackSortMode());
    });

    // Monitor mode change
    connect(s, &KDockWSettings::MonitorModeChanged, this, [this]() {
        m_dockManager->setMonitorMode(static_cast<MultiDockManager::MonitorMode>(m_settings->monitorMode()));
    });

    // The dock window is now created with layer-shell.
    // Restore the original environment before child processes (launched apps)
    // can inherit it.
    if (hadShellIntegration) {
        qputenv("QT_WAYLAND_SHELL_INTEGRATION", previousShellIntegration);
    } else {
        qunsetenv("QT_WAYLAND_SHELL_INTEGRATION");
    }

    // Register global shortcuts (KGlobalAccel)
    registerGlobalShortcuts();
    connect(s, &KDockWSettings::LanguageChanged, this, [this]() {
        retranslateGlobalShortcuts();
        KAboutData::setApplicationData(makeAboutData());
    });

    m_releaseUpdateChecker->checkAutomaticallyIfDue();
    return exec();
}

void Application::registerGlobalShortcuts()
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    // Keep diagnostic global shortcuts in their own component group so a
    // manual test cannot overwrite the installed release's user shortcuts.
    const QString shortcutComponent = diagnosticConfigPath().isEmpty()
        ? QStringLiteral("kdockw")
        : QStringLiteral("kdockw-diagnostic");
#else
    const QString shortcutComponent = QStringLiteral("kdockw");
#endif
    m_actionCollection = new KActionCollection(this, shortcutComponent);
    auto *kga = KGlobalAccel::self();

    // Toggle dock visibility: Meta+`
    auto *toggleAction = m_actionCollection->addAction(QStringLiteral("toggle-dock"));
    m_globalShortcutActions.append(toggleAction);
    toggleAction->setText(i18nc("@action global shortcut", "Toggle Dock"));
    kga->setDefaultShortcut(toggleAction, {QKeySequence(Qt::META | Qt::Key_QuoteLeft)});
    kga->setShortcut(toggleAction, {QKeySequence(Qt::META | Qt::Key_QuoteLeft)});
    connect(toggleAction, &QAction::triggered, this, [this]() {
        if (auto *shell = m_dockManager->activeShell()) {
            shell->view()->visibilityController()->toggleVisibility();
        }
    });

    // Focus dock for keyboard navigation: Meta+Alt+D (like Plasma's "Move keyboard
    // focus between panels", Meta+Alt+P). No stock Plasma 6 component claims it;
    // the former default Meta+F5 is KWin's "Move Mouse to Focus", which always wins
    // the key and makes kglobalacceld < 6.7 drop it from this action entirely.
    // In multi-monitor mode, focuses the dock on the screen containing the cursor;
    // in Follow Active mode, the dock on the active screen.
    auto *focusDockAction = m_actionCollection->addAction(QStringLiteral("focus-dock"));
    m_globalShortcutActions.append(focusDockAction);
    focusDockAction->setText(i18nc("@action global shortcut", "Focus Dock"));
    const QList<QKeySequence> focusDockShortcut{QKeySequence(Qt::META | Qt::ALT | Qt::Key_D)};
    kga->setDefaultShortcut(focusDockAction, focusDockShortcut);
    kga->setShortcut(focusDockAction, focusDockShortcut);
    // Autoloading keeps the stored shortcut. Move users still on the old default
    // (which never reaches kdockw on stock KWin) to the new one.
    if (kga->shortcut(focusDockAction) == QList<QKeySequence>{QKeySequence(Qt::META | Qt::Key_F5)}) {
        kga->setShortcut(focusDockAction, focusDockShortcut, KGlobalAccel::NoAutoloading);
    }
    connect(focusDockAction, &QAction::triggered, this, [this]() {
        if (auto *shell = m_dockManager->shellAtCursor()) {
            shell->focusDock();
        }
    });

    // Meta+1..9: Activate N-th app (targets primary dock)
    for (int i = 1; i <= 9; ++i) {
        auto *activateAction = m_actionCollection->addAction(QStringLiteral("activate-entry-%1").arg(i));
        m_globalShortcutActions.append(activateAction);
        activateAction->setText(i18nc("@action global shortcut", "Activate Entry %1", i));
        const auto seq = QKeySequence(Qt::META | static_cast<Qt::Key>(Qt::Key_1 + i - 1));
        kga->setDefaultShortcut(activateAction, {seq});
        kga->setShortcut(activateAction, {seq});
        connect(activateAction, &QAction::triggered, this, [this, i]() {
            if (auto *shell = m_dockManager->activeShell()) {
                shell->actions()->activate(i - 1);
            }
        });
    }

    // Meta+Shift+1..9: New instance of N-th app (targets primary dock)
    for (int i = 1; i <= 9; ++i) {
        auto *newInstanceAction = m_actionCollection->addAction(QStringLiteral("new-instance-entry-%1").arg(i));
        m_globalShortcutActions.append(newInstanceAction);
        newInstanceAction->setText(i18nc("@action global shortcut", "New Instance of Entry %1", i));
        const auto seq = QKeySequence(Qt::META | Qt::SHIFT | static_cast<Qt::Key>(Qt::Key_1 + i - 1));
        kga->setDefaultShortcut(newInstanceAction, {seq});
        kga->setShortcut(newInstanceAction, {seq});
        connect(newInstanceAction, &QAction::triggered, this, [this, i]() {
            if (auto *shell = m_dockManager->activeShell()) {
                shell->actions()->newInstance(i - 1);
            }
        });
    }

    qCDebug(lcApp) << "Global shortcuts registered";
}

void Application::retranslateGlobalShortcuts()
{
    if (m_globalShortcutActions.size() != 20) {
        return;
    }
    m_globalShortcutActions[0]->setText(i18nc("@action global shortcut", "Toggle Dock"));
    m_globalShortcutActions[1]->setText(i18nc("@action global shortcut", "Focus Dock"));
    for (int i = 1; i <= 9; ++i) {
        m_globalShortcutActions[i + 1]->setText(i18nc("@action global shortcut", "Activate Entry %1", i));
        m_globalShortcutActions[i + 10]->setText(i18nc("@action global shortcut", "New Instance of Entry %1", i));
    }
}

} // namespace kdockw
