// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#pragma once

#include <QApplication>
#include <QList>

#include <memory>

class KAboutData;
class KActionCollection;
class KDockWSettings;
class QAction;

namespace kdockw
{

class DockModel;
class DownloadsStackModel;
class GraphicsSelection;
class LauncherEntryTracker;
class MultiDockManager;
class NotificationTracker;
class PlasmaDesktopTheme;
class ReleaseUpdateChecker;

class Application : public QApplication
{
    Q_OBJECT

public:
    Application(int &argc, char **argv);
    ~Application() override;

    /// Starts the dock with @p aboutData, the metadata main() built with
    /// makeAboutData() and updated from the command line (--desktopfile).
    int run(const KAboutData &aboutData);

    /// The application metadata, defined once; usable before a QApplication
    /// exists.
    static KAboutData makeAboutData(bool localized = true);

    /// Apply a persisted interface language preference. An empty or unknown
    /// value restores KI18n's system-locale selection.
    static void applyLanguagePreference(const QString &language);

    /// Saves @p settings to disk whenever one of its user-facing entries
    /// changes. PinnedLaunchers is saved by its own handler in run().
    static void connectSettingsAutoSave(KDockWSettings *settings, QObject *context);

    /// Migrates settings written by older KDockW releases. A legacy
    /// ZoomAnimationDuration key becomes the Custom zoom animation preset with
    /// that duration and an ease-out curve in both directions (unless a preset
    /// is already stored). It also preserves v0.7.0's Player Only volume mode
    /// for existing configs while leaving Automatic as the fresh-install
    /// default. Legacy keys are removed and migrations are saved. Call after
    /// load().
    static void migrateLegacySettings(KDockWSettings *settings);

private:
    void registerGlobalShortcuts();
    void retranslateGlobalShortcuts();

    std::unique_ptr<KDockWSettings> m_settings;
    std::unique_ptr<DockModel> m_dockModel;
    std::unique_ptr<NotificationTracker> m_notificationTracker;
    std::unique_ptr<PlasmaDesktopTheme> m_plasmaTheme;
    std::unique_ptr<ReleaseUpdateChecker> m_releaseUpdateChecker;
    std::unique_ptr<GraphicsSelection> m_graphicsSelection;
    std::unique_ptr<LauncherEntryTracker> m_launcherEntryTracker;
    std::unique_ptr<DownloadsStackModel> m_downloadsStackModel;
    std::unique_ptr<MultiDockManager> m_dockManager;
    KActionCollection *m_actionCollection = nullptr;
    QList<QAction *> m_globalShortcutActions;
};

} // namespace kdockw
