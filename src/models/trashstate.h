// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QUrl>

#ifdef KDOCKW_DIAGNOSTIC_BUILD
#include "diagnostictrashbackend.h"
#endif

#include <functional>
#include <memory>

class KDirWatch;
class KJob;

namespace kdockw
{

/**
 * State and commands for the built-in Trash widget.
 *
 * Full/empty state comes from KIO's trashrc ([Status] Empty), the same key
 * Dolphin reads. The KIO trash worker rewrites that file whenever the trash
 * changes between empty and non-empty, so a file watch is enough to follow it.
 */
class TrashState final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool empty READ isEmpty NOTIFY emptyChanged)

public:
    explicit TrashState(QObject *parent = nullptr);

    [[nodiscard]] bool isEmpty() const;

    /// Opens trash:/ in the default file manager.
    Q_INVOKABLE void open();
    /// Moves @p urls to the trash with KDE's standard confirmation and Undo record.
    /// Returns true only when a valid request was started; the KIO job itself
    /// completes asynchronously and may still be cancelled or fail.
    Q_INVOKABLE bool moveToTrash(const QList<QUrl> &urls);
    /// Empties the trash after KDE's standard confirmation.
    Q_INVOKABLE void emptyTrash();

    /// True when every URL is a local user file/directory that may be trashed.
    /// In a diagnostic session this uses the isolated fixture-root contract.
    [[nodiscard]] bool canTrashUrls(const QList<QUrl> &urls) const;

    /// True when the diagnostic launcher selected the isolated backend.
    [[nodiscard]] bool diagnosticBackendActive() const;
    /// True when the selected diagnostic backend passed its root validation.
    [[nodiscard]] bool diagnosticBackendReady() const;

    /// Re-reads trashrc or the diagnostic store. Public for tests.
    void refresh();

    /// The launcher/QA tests can replace the modal error presenter. The
    /// production path always uses KMessageBox.
    using ErrorPresenter = std::function<void(const QString &)>;
    using ConfirmationPresenter = std::function<bool()>;
    void setErrorPresenterForTesting(ErrorPresenter presenter);
    void setConfirmationPresenterForTesting(ConfirmationPresenter presenter);

Q_SIGNALS:
    void emptyChanged();

private:
    friend class TrashStateTestPeer;

    void setupProductionWatch();
    void handleMoveResult(QPointer<KJob> job, int error, const QString &errorText);
    void handleEmptyResult(QPointer<KJob> job, int error, const QString &errorText);
    void queueTrashError(const QString &message);
    void queueTrashBusy();
    bool confirmDiagnosticTrashEmpty();

    KDirWatch *m_watch = nullptr;
    QList<QPointer<KJob>> m_moveJobs;
    QPointer<KJob> m_emptyJob;
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    std::unique_ptr<DiagnosticTrashBackend> m_diagnosticBackend;
#endif
    ErrorPresenter m_errorPresenter;
    ConfirmationPresenter m_confirmationPresenter;
    bool m_empty = true;
    bool m_busyNoticeQueued = false;
    bool m_emptyConfirmationOpen = false;
    bool m_errorNoticeOpen = false;
};

} // namespace kdockw
