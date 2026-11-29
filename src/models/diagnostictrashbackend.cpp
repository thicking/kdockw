// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#include "diagnostictrashbackend.h"

#ifdef KDOCKW_DIAGNOSTIC_BUILD

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <KLocalizedString>

#include <QSet>
#include <QStandardPaths>
#include <QUuid>

#include <utility>

namespace kdockw
{

namespace
{
constexpr QDir::Filters kStoreFilters = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System;

QString canonicalDirectory(const QString &path)
{
    const QFileInfo info(path);
    if (!info.exists() || !info.isDir() || info.isSymLink()) {
        return {};
    }
    const QString absolute = QDir::cleanPath(info.absoluteFilePath());
    const QString canonical = info.canonicalFilePath();
    // Reject a root that is itself a symlink or contains a symlinked parent.
    return canonical == absolute ? canonical : QString{};
}

bool isWithin(const QString &path, const QString &root)
{
    return path == root || path.startsWith(root + QLatin1Char('/'));
}
} // namespace

DiagnosticTrashBackend::DiagnosticTrashBackend(QString fixtureRoot, QString storeRoot)
    : m_fixtureRoot(std::move(fixtureRoot))
    , m_storeRoot(std::move(storeRoot))
{
    validateRoots(&m_error);
}

bool DiagnosticTrashBackend::isReady() const
{
    return m_ready;
}

QString DiagnosticTrashBackend::errorString() const
{
    return m_error;
}

QString DiagnosticTrashBackend::filesPath() const
{
    return m_filesRoot;
}

bool DiagnosticTrashBackend::isEmpty() const
{
    return m_empty;
}

bool DiagnosticTrashBackend::refresh()
{
    if (!m_ready) {
        return false;
    }
    QString error;
    if (!validateRoots(&error)) {
        m_ready = false;
        m_error = error;
        const bool changed = !m_empty;
        m_empty = true;
        return changed;
    }
    const bool empty = QDir(m_filesRoot).entryList(kStoreFilters).isEmpty();
    const bool changed = empty != m_empty;
    m_empty = empty;
    return changed;
}

QUrl DiagnosticTrashBackend::normalizeLocalUrl(const QUrl &url)
{
    QUrl normalized = url;
    if (normalized.scheme().compare(QLatin1String("file"), Qt::CaseInsensitive) != 0) {
        return normalized;
    }
    if (normalized.host().compare(QLatin1String("localhost"), Qt::CaseInsensitive) == 0) {
        // Qt 6.10 decodes file://localhost/path as //localhost/path. Clear the
        // authority before QUrl::toLocalFile() so the local path stays /path.
        normalized.setHost(QString());
        normalized.setAuthority(QString());
    }
    return normalized;
}

bool DiagnosticTrashBackend::isForbiddenPath(const QString &path) const
{
    const QString clean = QDir::cleanPath(path);
    if (clean.isEmpty()) {
        return true;
    }

    const QString homeTrash = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash");
    const QStringList forbidden = {
        homeTrash,
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation),
        QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation),
        QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation),
    };
    for (const QString &candidate : forbidden) {
        if (candidate.isEmpty()) {
            continue;
        }
        const QString canonical = QFileInfo(candidate).canonicalFilePath();
        const QString root = canonical.isEmpty() ? QDir::cleanPath(candidate) : canonical;
        if (isWithin(clean, root)) {
            return true;
        }
    }

    // Mounted-volume trash stores must never become a diagnostic root, even
    // though this backend does not use KIO trash workers.
    const QStringList components = clean.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString &component : components) {
        if (component == QLatin1String(".Trash")
            || component.startsWith(QLatin1String(".Trash-"))) {
            return true;
        }
    }
    return false;
}

bool DiagnosticTrashBackend::validateRoots(QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    if (m_fixtureRoot.isEmpty() || m_storeRoot.isEmpty()) {
        return fail(i18n("The diagnostic Trash fixture root or store is missing."));
    }
    if (!QDir::isAbsolutePath(m_fixtureRoot) || !QDir::isAbsolutePath(m_storeRoot)) {
        return fail(i18n("The diagnostic Trash paths must be absolute."));
    }

    const QString fixture = canonicalDirectory(m_fixtureRoot);
    const QString store = canonicalDirectory(m_storeRoot);
    if (fixture.isEmpty() || store.isEmpty()) {
        return fail(i18n("The diagnostic Trash fixture root and store must be real directories, "
                         "not symlinks."));
    }
    if (isForbiddenPath(fixture) || isForbiddenPath(store)) {
        return fail(i18n("The diagnostic Trash paths overlap a production Trash or user data location."));
    }
    if (isWithin(fixture, store) || isWithin(store, fixture)) {
        return fail(i18n("The diagnostic Trash fixture root and store must be separate directories."));
    }

    const QString files = canonicalDirectory(store + QStringLiteral("/files"));
    if (files.isEmpty()) {
        return fail(i18n("The diagnostic Trash store has no safe files directory."));
    }

    m_fixtureRoot = fixture;
    m_storeRoot = store;
    m_filesRoot = files;
    m_ready = true;
    m_error.clear();
    m_empty = QDir(files).entryList(kStoreFilters).isEmpty();
    return true;
}

bool DiagnosticTrashBackend::isInsideRoot(const QString &path) const
{
    return isWithin(path, m_fixtureRoot);
}

bool DiagnosticTrashBackend::validateSource(const QUrl &url, QString *normalizedPath, QString *error) const
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    const QUrl normalized = normalizeLocalUrl(url);
    if (!normalized.isValid() || !normalized.isLocalFile() || !normalized.host().isEmpty()) {
        return fail(i18n("Only local file paths can be moved to the diagnostic Trash."));
    }
    const QString path = normalized.toLocalFile();
    if (path.isEmpty() || !QDir::isAbsolutePath(path)) {
        return fail(i18n("The diagnostic Trash accepts only absolute local paths."));
    }

    const QFileInfo info(path);
    if (!info.exists() && !info.isSymLink()) {
        return fail(i18n("The diagnostic Trash source does not exist."));
    }
    if (info.fileName().isEmpty() || info.fileName() == QLatin1String(".") || info.fileName() == QLatin1String("..")) {
        return fail(i18n("The diagnostic Trash source path is not a movable entry."));
    }

    const QFileInfo parent(info.absolutePath());
    if (!parent.exists() || !parent.isDir()) {
        return fail(i18n("The diagnostic Trash source parent is unavailable."));
    }
    const QString parentCanonical = parent.canonicalFilePath();
    if (parentCanonical.isEmpty() || !isInsideRoot(parentCanonical)) {
        return fail(i18n("The diagnostic Trash source is outside the fixture root."));
    }
    if (isWithin(parentCanonical, m_storeRoot)) {
        return fail(i18n("The diagnostic Trash store cannot be used as a source."));
    }

    // A symlink is moved as a link object; its target is never followed. A
    // regular file or directory must also resolve inside the fixture root.
    if (!info.isSymLink()) {
        const QString canonical = info.canonicalFilePath();
        if (canonical.isEmpty() || !isInsideRoot(canonical) || canonical == m_fixtureRoot) {
            return fail(i18n("The diagnostic Trash source resolves outside the fixture root."));
        }
    }

    if (normalizedPath) {
        *normalizedPath = info.absoluteFilePath();
    }
    return true;
}

bool DiagnosticTrashBackend::canTrashUrls(const QList<QUrl> &urls, QString *error) const
{
    if (!m_ready) {
        if (error) {
            *error = m_error;
        }
        return false;
    }
    if (urls.isEmpty()) {
        if (error) {
            *error = i18n("No files were selected for the diagnostic Trash.");
        }
        return false;
    }

    QSet<QString> seen;
    for (const QUrl &url : urls) {
        QString path;
        if (!validateSource(url, &path, error)) {
            return false;
        }
        if (seen.contains(path)) {
            if (error) {
                *error = i18n("The same file was selected more than once.");
            }
            return false;
        }
        seen.insert(path);
    }
    return true;
}

bool DiagnosticTrashBackend::moveToTrash(const QList<QUrl> &urls, QString *error)
{
    QString rootError;
    if (!validateRoots(&rootError)) {
        m_ready = false;
        m_error = rootError;
        if (error) {
            *error = rootError;
        }
        return false;
    }

    QString validationError;
    if (!canTrashUrls(urls, &validationError)) {
        if (error) {
            *error = validationError;
        }
        return false;
    }

    struct MovedEntry {
        QString source;
        QString destination;
    };
    QList<MovedEntry> moved;
    for (const QUrl &url : urls) {
        QString source;
        if (!validateSource(url, &source, error)) {
            // All URLs were validated above; a path may have changed between
            // validation and the operation. Roll back anything already moved.
            for (auto it = moved.crbegin(); it != moved.crend(); ++it) {
                QFile rollback(it->destination);
                (void)rollback.rename(it->source);
            }
            return false;
        }

        const QString baseName = QFileInfo(source).fileName();
        QString destination;
        for (int attempt = 0; attempt < 100; ++attempt) {
            const QString unique = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmsszzz"))
                + QLatin1Char('-') + QUuid::createUuid().toString(QUuid::WithoutBraces);
            destination = m_filesRoot + QLatin1Char('/') + unique + QLatin1Char('-') + baseName;
            if (!QFileInfo::exists(destination)) {
                break;
            }
            destination.clear();
        }
        if (destination.isEmpty()) {
            if (error) {
                *error = i18n("Could not allocate a diagnostic Trash destination.");
            }
            for (auto it = moved.crbegin(); it != moved.crend(); ++it) {
                QFile rollback(it->destination);
                (void)rollback.rename(it->source);
            }
            return false;
        }

        QFile sourceFile(source);
        if (!sourceFile.rename(destination)) {
            QString message = i18n("Could not move a diagnostic fixture to Trash: %1")
                                  .arg(sourceFile.errorString());
            for (auto it = moved.crbegin(); it != moved.crend(); ++it) {
                QFile rollback(it->destination);
                if (!rollback.rename(it->source)) {
                    message += QLatin1Char(' ')
                        + i18n("Rollback also failed for: %1").arg(it->source);
                }
            }
            if (error) {
                *error = message;
            }
            return false;
        }
        moved.append({source, destination});
    }

    m_empty = false;
    return true;
}

bool DiagnosticTrashBackend::emptyTrash(QString *error)
{
    QString rootError;
    if (!validateRoots(&rootError)) {
        m_ready = false;
        m_error = rootError;
        if (error) {
            *error = rootError;
        }
        return false;
    }

    const QFileInfoList entries = QDir(m_filesRoot).entryInfoList(kStoreFilters);
    for (const QFileInfo &entry : entries) {
        if (!removeEntry(entry.absoluteFilePath(), error)) {
            m_empty = QDir(m_filesRoot).entryList(kStoreFilters).isEmpty();
            return false;
        }
    }
    m_empty = true;
    return true;
}

bool DiagnosticTrashBackend::removeEntry(const QString &path, QString *error)
{
    const QFileInfo info(path);
    if (info.isSymLink() || !info.isDir()) {
        QFile file(path);
        if (!file.remove()) {
            if (error) {
                *error = i18n("Could not delete a diagnostic Trash entry: %1")
                             .arg(file.errorString());
            }
            return false;
        }
        return true;
    }

    const QFileInfoList children = QDir(path).entryInfoList(kStoreFilters);
    for (const QFileInfo &child : children) {
        if (!removeEntry(child.absoluteFilePath(), error)) {
            return false;
        }
    }
    if (!QDir().rmdir(path)) {
        if (error) {
            *error = i18n("Could not remove a diagnostic Trash directory: %1").arg(path);
        }
        return false;
    }
    return true;
}

} // namespace kdockw

#endif // KDOCKW_DIAGNOSTIC_BUILD
