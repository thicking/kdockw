// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#include "trashstate.h"

#include <KConfig>
#include <KConfigGroup>
#include <KDirWatch>
#include <KIO/DeleteOrTrashJob>
#include <KIO/JobUiDelegateFactory>
#include <KIO/OpenUrlJob>
#include <KLocalizedString>
#include <KNotification>

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#include <algorithm>

namespace kdockw
{

namespace
{
const QUrl kTrashUrl(QStringLiteral("trash:/"));

QString trashrcPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/trashrc");
}

bool isUnderDirectory(const QString &path, const QString &directory)
{
    const QString canonicalDirectory = QFileInfo(directory).canonicalFilePath();
    if (canonicalDirectory.isEmpty()) {
        return false;
    }
    const QString canonicalParent = QFileInfo(path).absoluteDir().canonicalPath();
    return canonicalParent == canonicalDirectory
        || canonicalParent.startsWith(canonicalDirectory + QLatin1Char('/'));
}

bool isInstalledDesktopEntry(const QFileInfo &info)
{
    if (info.suffix().compare(QLatin1String("desktop"), Qt::CaseInsensitive) != 0) {
        return false;
    }
    const QStringList applicationDirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    return std::any_of(applicationDirs.cbegin(), applicationDirs.cend(), [&info](const QString &directory) {
        return isUnderDirectory(info.absoluteFilePath(), directory);
    });
}

bool isInsideHomeTrash(const QString &path)
{
    const QString trashDirectory = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/Trash");
    const QString canonicalTrash = QFileInfo(trashDirectory).canonicalFilePath();
    if (canonicalTrash.isEmpty()) {
        return false;
    }
    const QString canonicalPath = QFileInfo(path).canonicalFilePath();
    return canonicalPath == canonicalTrash || canonicalPath.startsWith(canonicalTrash + QLatin1Char('/'));
}

bool isTrashableUrl(const QUrl &url)
{
    if (!url.isValid() || !url.isLocalFile()) {
        return false;
    }
    const QString host = url.host();
    if (!host.isEmpty() && host.compare(QLatin1String("localhost"), Qt::CaseInsensitive) != 0) {
        return false;
    }
    const QString path = url.toLocalFile();
    if (path.isEmpty()) {
        return false;
    }
    const QFileInfo info(path);
    // A broken symlink is still a local filesystem object that KIO can move.
    if (!info.exists() && !info.isSymLink()) {
        return false;
    }
    // Application-menu entries and installed .desktop files are not user
    // documents; a dock drop must not uninstall an application by accident.
    if (isInstalledDesktopEntry(info)) {
        return false;
    }
    // Never offer the trash directory itself as a trash source.
    if (isInsideHomeTrash(path)) {
        return false;
    }
    return true;
}
} // namespace

TrashState::TrashState(QObject *parent)
    : QObject(parent)
    , m_watch(new KDirWatch(this))
{
    // trashrc may not exist until something is trashed for the first time;
    // KDirWatch reports its creation as well as later rewrites.
    m_watch->addFile(trashrcPath());
    connect(m_watch, &KDirWatch::dirty, this, &TrashState::refresh);
    connect(m_watch, &KDirWatch::created, this, &TrashState::refresh);
    connect(m_watch, &KDirWatch::deleted, this, &TrashState::refresh);
    refresh();
}

bool TrashState::isEmpty() const
{
    return m_empty;
}

void TrashState::refresh()
{
    const KConfig config(QStringLiteral("trashrc"), KConfig::SimpleConfig);
    const bool empty = config.group(QStringLiteral("Status")).readEntry("Empty", true);
    if (empty == m_empty) {
        return;
    }
    m_empty = empty;
    Q_EMIT emptyChanged();
}

void TrashState::open()
{
    auto *job = new KIO::OpenUrlJob(kTrashUrl, this);
    job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, nullptr));
    job->start();
}

bool TrashState::canTrashUrls(const QList<QUrl> &urls)
{
    return !urls.isEmpty() && std::all_of(urls.cbegin(), urls.cend(), isTrashableUrl);
}

bool TrashState::moveToTrash(const QList<QUrl> &urls)
{
    if (!canTrashUrls(urls)) {
        return false;
    }

    QList<QUrl> sources;
    sources.reserve(urls.size());
    for (const QUrl &url : urls) {
        // Normalize file://localhost and encoded paths before handing them to
        // KIO. Only local files reach this point.
        sources.append(QUrl::fromLocalFile(url.toLocalFile()));
    }

    // Asks only if the user enabled trash confirmation; records the move for
    // Undo. The default KIO handler owns confirmation and error dialogs.
    auto *job = new KIO::DeleteOrTrashJob(sources, KIO::AskUserActionInterface::Trash, KIO::AskUserActionInterface::DefaultConfirmation, this);
    connect(job, &KJob::result, this, [this]() {
        refresh();
    });
    job->start();
    return true;
}

void TrashState::emptyTrash()
{
    // A second confirmation while the first job is waiting for the user or the
    // worker would start a duplicate empty operation.
    if (m_emptyJob) {
        return;
    }

    auto *job = new KIO::DeleteOrTrashJob({}, KIO::AskUserActionInterface::EmptyTrash, KIO::AskUserActionInterface::DefaultConfirmation, this);
    m_emptyJob = job;
    connect(job, &KJob::result, this, [this, job]() {
        if (m_emptyJob == job) {
            m_emptyJob.clear();
        }
        refresh();
        if (job->error() != KJob::NoError) {
            // Cancellation and errors are handled by KIO's standard UI. Do not
            // claim success or duplicate the error with our own notification.
            return;
        }
        // Plasma's standard "Trash: emptied" event, as Dolphin sends it.
        KNotification::event(QStringLiteral("Trash: emptied"),
                             i18n("Trash Emptied"),
                             i18n("The Trash was emptied."),
                             QStringLiteral("user-trash"),
                             KNotification::DefaultEvent);
    });
    job->start();
}

} // namespace kdockw
