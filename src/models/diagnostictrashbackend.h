// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#pragma once

#ifdef KDOCKW_DIAGNOSTIC_BUILD

#include <QList>
#include <QString>
#include <QUrl>

namespace kdockw
{

/**
 * Destructive Trash operations restricted to an explicit diagnostic fixture
 * root and an explicit diagnostic store.
 *
 * This backend never calls KIO trash, never reads or writes trashrc, and never
 * falls back to the production backend. It is selected only by the diagnostic
 * launcher through KDOCKW_DIAGNOSTIC_TRASH_* variables. An invalid or missing
 * path keeps the backend unavailable; all destructive requests then fail
 * closed with a diagnostic error.
 */
class DiagnosticTrashBackend
{
public:
    DiagnosticTrashBackend(QString fixtureRoot, QString storeRoot);

    [[nodiscard]] bool isReady() const;
    [[nodiscard]] QString errorString() const;
    [[nodiscard]] QString filesPath() const;

    [[nodiscard]] bool isEmpty() const;
    /// Re-reads the store contents. Returns true when the empty state changed.
    bool refresh();

    [[nodiscard]] bool canTrashUrls(const QList<QUrl> &urls, QString *error = nullptr) const;
    bool moveToTrash(const QList<QUrl> &urls, QString *error = nullptr);
    bool emptyTrash(QString *error = nullptr);

private:
    bool validateRoots(QString *error = nullptr);
    bool validateSource(const QUrl &url, QString *normalizedPath, QString *error) const;
    bool removeEntry(const QString &path, QString *error);
    [[nodiscard]] bool isInsideRoot(const QString &path) const;
    [[nodiscard]] bool isForbiddenPath(const QString &path) const;
    static QUrl normalizeLocalUrl(const QUrl &url);

    QString m_fixtureRoot;
    QString m_storeRoot;
    QString m_filesRoot;
    QString m_error;
    bool m_ready = false;
    bool m_empty = true;
};

} // namespace kdockw

#endif // KDOCKW_DIAGNOSTIC_BUILD
