// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#include "trashstate.h"

#include <KConfig>
#include <KConfigGroup>
#include <KDirWatch>
#include <KIO/DeleteOrTrashJob>
#include <KIO/Global>
#include <KIO/JobUiDelegateFactory>
#include <KIO/OpenUrlJob>
#include <KLocalizedString>
#include <KGuiItem>
#include <KMessageBox>
#include <KStandardGuiItem>
#include <KNotification>

#include <QDir>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QMetaObject>
#include <QStandardPaths>

#include <algorithm>
#include <utility>

Q_LOGGING_CATEGORY(lcTrash, "kdockw.trash")

namespace kdockw
{

namespace
{
const QUrl kTrashUrl(QStringLiteral("trash:/"));

QString trashrcPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/trashrc");
}

QUrl normalizeLocalUrl(const QUrl &url)
{
    QUrl normalized = url;
    if (normalized.scheme().compare(QLatin1String("file"), Qt::CaseInsensitive) == 0
        && normalized.host().compare(QLatin1String("localhost"), Qt::CaseInsensitive) == 0) {
        // Qt 6.10 decodes file://localhost/path as //localhost/path. Clear the
        // authority before QUrl::toLocalFile() so the local path stays /path.
        normalized.setHost(QString());
        normalized.setAuthority(QString());
    }
    return normalized;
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
    const QFileInfo info(path);
    const QString canonicalPath = info.canonicalFilePath();
    const QString canonicalParent = info.absoluteDir().canonicalPath();
    return canonicalPath == canonicalTrash
        || canonicalParent == canonicalTrash
        || canonicalParent.startsWith(canonicalTrash + QLatin1Char('/'));
}

bool isTrashableUrl(const QUrl &url)
{
    const QUrl normalized = normalizeLocalUrl(url);
    if (!normalized.isValid() || !normalized.isLocalFile() || !normalized.host().isEmpty()) {
        return false;
    }
    const QString path = normalized.toLocalFile();
    if (path.isEmpty() || !QDir::isAbsolutePath(path)) {
        // A relative file: URL would be resolved against the KIO worker's
        // working directory, not the dock's; reject it instead of risking a
        // different file than the one validated here.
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
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    const QString fixtureRoot = qEnvironmentVariable("KDOCKW_DIAGNOSTIC_TRASH_FIXTURE_ROOT");
    const QString storeRoot = qEnvironmentVariable("KDOCKW_DIAGNOSTIC_TRASH_STORE");
    const bool diagnosticRequested = qEnvironmentVariable("KDOCKW_DIAGNOSTIC_TRASH") == QLatin1String("1")
        || qEnvironmentVariable("KDOCKW_DIAGNOSTIC_SESSION") == QLatin1String("1")
        || !fixtureRoot.isEmpty() || !storeRoot.isEmpty();
    if (diagnosticRequested) {
        m_diagnosticBackend = std::make_unique<DiagnosticTrashBackend>(fixtureRoot, storeRoot);
        m_empty = m_diagnosticBackend->isEmpty();
        if (m_diagnosticBackend->isReady()) {
            qCInfo(lcTrash) << "Diagnostic Trash backend active; fixture root:"
                            << fixtureRoot << "store:" << storeRoot;
        } else {
            qCWarning(lcTrash) << "Diagnostic Trash backend unavailable; production Trash is disabled:"
                               << m_diagnosticBackend->errorString();
        }
        return;
    }
#endif
    setupProductionWatch();
}

void TrashState::setupProductionWatch()
{
    m_watch = new KDirWatch(this);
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
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    if (m_diagnosticBackend) {
        return m_diagnosticBackend->isEmpty();
    }
#endif
    return m_empty;
}

bool TrashState::diagnosticBackendActive() const
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    return m_diagnosticBackend != nullptr;
#else
    return false;
#endif
}

bool TrashState::diagnosticBackendReady() const
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    return m_diagnosticBackend != nullptr && m_diagnosticBackend->isReady();
#else
    return false;
#endif
}

void TrashState::setErrorPresenterForTesting(ErrorPresenter presenter)
{
    m_errorPresenter = std::move(presenter);
}

void TrashState::setConfirmationPresenterForTesting(ConfirmationPresenter presenter)
{
    m_confirmationPresenter = std::move(presenter);
}

bool TrashState::confirmDiagnosticTrashEmpty()
{
    if (m_emptyConfirmationOpen || m_errorNoticeOpen) {
        return false;
    }
    m_emptyConfirmationOpen = true;
    bool confirmed = false;
    if (m_confirmationPresenter) {
        confirmed = m_confirmationPresenter();
    } else {
        confirmed = KMessageBox::warningContinueCancel(
                        nullptr,
                        i18n("Empty the diagnostic Trash? Only the test items in the diagnostic store will be removed."),
                        i18n("Trash"),
                        KGuiItem(i18n("Empty Trash")),
                        KStandardGuiItem::cancel())
            == KMessageBox::Continue;
    }
    m_emptyConfirmationOpen = false;
    return confirmed;
}

void TrashState::queueTrashError(const QString &message)
{
    if (message.isEmpty()) {
        return;
    }
    QMetaObject::invokeMethod(
        this,
        [this, self = QPointer<TrashState>(this), message] {
            if (!self) {
                return;
            }
            m_errorNoticeOpen = true;
            if (m_errorPresenter) {
                m_errorPresenter(message);
            } else {
                KMessageBox::error(nullptr, message, i18n("Trash"));
            }
            if (self) {
                m_errorNoticeOpen = false;
            }
        },
        Qt::QueuedConnection);
}

void TrashState::queueTrashBusy()
{
    if (m_busyNoticeQueued) {
        return;
    }
    m_busyNoticeQueued = true;
    QPointer<TrashState> self(this);
    QMetaObject::invokeMethod(
        this,
        [this, self] {
            KMessageBox::information(nullptr,
                                     i18n("Wait until the current Trash operation finishes."),
                                     i18n("Trash"));
            if (self) {
                m_busyNoticeQueued = false;
            }
        },
        Qt::QueuedConnection);
}

void TrashState::refresh()
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    if (m_diagnosticBackend) {
        m_diagnosticBackend->refresh();
        const bool empty = m_diagnosticBackend->isEmpty();
        if (empty == m_empty) {
            return;
        }
        m_empty = empty;
        Q_EMIT emptyChanged();
        return;
    }
#endif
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
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    if (m_diagnosticBackend) {
        if (!m_diagnosticBackend->isReady()) {
            queueTrashError(m_diagnosticBackend->errorString());
            return;
        }
        // Open the isolated store, never trash:/ or the user's real Trash.
        auto *job = new KIO::OpenUrlJob(QUrl::fromLocalFile(m_diagnosticBackend->filesPath()), this);
        job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, nullptr));
        job->setRunExecutables(false);
        job->start();
        return;
    }
#endif
    auto *job = new KIO::OpenUrlJob(kTrashUrl, this);
    job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, nullptr));
    job->start();
}

bool TrashState::canTrashUrls(const QList<QUrl> &urls) const
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    if (m_diagnosticBackend) {
        return m_diagnosticBackend->canTrashUrls(urls);
    }
#endif
    return !urls.isEmpty() && std::all_of(urls.cbegin(), urls.cend(), isTrashableUrl);
}

bool TrashState::moveToTrash(const QList<QUrl> &urls)
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    if (m_diagnosticBackend) {
        if (m_errorNoticeOpen) {
            return false;
        }
        QString error;
        if (!m_diagnosticBackend->moveToTrash(urls, &error)) {
            queueTrashError(error);
            return false;
        }
        refresh();
        return true;
    }
#endif

    m_moveJobs.removeAll(QPointer<KJob>());
    if (m_emptyJob) {
        queueTrashBusy();
        return false;
    }
    if (!canTrashUrls(urls)) {
        return false;
    }

    QList<QUrl> sources;
    sources.reserve(urls.size());
    for (const QUrl &url : urls) {
        // Normalize file://localhost and encoded paths before handing them to
        // KIO. Only local files reach this point.
        sources.append(QUrl::fromLocalFile(normalizeLocalUrl(url).toLocalFile()));
    }

    // Asks only if the user enabled trash confirmation and records the move
    // for Undo. The result handler below reports real errors with KMessageBox
    // because DeleteOrTrashJob disables the subjob's automatic error handling.
    auto *job = new KIO::DeleteOrTrashJob(sources, KIO::AskUserActionInterface::Trash, KIO::AskUserActionInterface::DefaultConfirmation, this);
    m_moveJobs.append(job);
    connect(job, &KJob::result, this, [this, job]() {
        handleMoveResult(job, job->error(), job->errorString());
    });
    job->start();
    return true;
}

void TrashState::handleMoveResult(QPointer<KJob> job, int error, const QString &errorText)
{
    // Complete the bookkeeping before any queued message can run. A finished
    // job must never keep Empty Trash blocked while its error dialog is open.
    m_moveJobs.removeAll(job);
    refresh();
    if (error == KJob::NoError || error == KJob::KilledJobError || error == KIO::ERR_USER_CANCELED) {
        return;
    }
    queueTrashError(errorText);
}

void TrashState::emptyTrash()
{
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    if (m_diagnosticBackend) {
        if (m_errorNoticeOpen || m_emptyConfirmationOpen || m_diagnosticBackend->isEmpty()) {
            return;
        }
        if (!confirmDiagnosticTrashEmpty()) {
            return;
        }
        QString error;
        if (!m_diagnosticBackend->emptyTrash(&error)) {
            queueTrashError(error);
            refresh();
            return;
        }
        refresh();
        if (m_empty) {
            KNotification::event(QStringLiteral("Trash: emptied"),
                                 i18n("Trash Emptied"),
                                 i18n("The Trash was emptied."),
                                 QStringLiteral("user-trash"),
                                 KNotification::DefaultEvent);
        }
        return;
    }
#endif

    // A second confirmation while the first job is waiting for the user or the
    // worker would start a duplicate empty operation.
    if (m_emptyJob) {
        return;
    }

    m_moveJobs.removeAll(QPointer<KJob>());
    if (!m_moveJobs.isEmpty()) {
        queueTrashBusy();
        return;
    }

    auto *job = new KIO::DeleteOrTrashJob({}, KIO::AskUserActionInterface::EmptyTrash, KIO::AskUserActionInterface::DefaultConfirmation, this);
    m_emptyJob = job;
    connect(job, &KJob::result, this, [this, job]() {
        handleEmptyResult(job, job->error(), job->errorString());
    });
    job->start();
}

void TrashState::handleEmptyResult(QPointer<KJob> job, int error, const QString &errorText)
{
    // Clear the active empty job before the queued error/success presentation.
    // This is symmetric with handleMoveResult and prevents a re-entrant Empty
    // request from being rejected while the error dialog is still open.
    if (m_emptyJob == job) {
        m_emptyJob.clear();
    }
    refresh();
    if (error != KJob::NoError) {
        if (error != KJob::KilledJobError && error != KIO::ERR_USER_CANCELED) {
            queueTrashError(errorText);
        }
        return;
    }
    if (!m_empty) {
        // Cancellation is silent; a real failure was reported above. Do not
        // claim success if the refreshed trash state is still non-empty.
        return;
    }
    // Plasma's standard "Trash: emptied" event, as Dolphin sends it.
    KNotification::event(QStringLiteral("Trash: emptied"),
                         i18n("Trash Emptied"),
                         i18n("The Trash was emptied."),
                         QStringLiteral("user-trash"),
                         KNotification::DefaultEvent);
}

} // namespace kdockw
