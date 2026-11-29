// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#include "applicationlaunch.h"

#include "launchenvironment.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace kdockw::ApplicationLaunch
{

bool openUrl(const QUrl &url, const QString &mimeType, bool runExecutables)
{
    if (!url.isValid()) {
        return false;
    }
    const QString helper = QCoreApplication::applicationDirPath() + QStringLiteral("/kdockw-open-url-helper");
    if (!QFileInfo(helper).isExecutable()) {
        qWarning() << "KDockW open URL helper is missing:" << helper;
        return false;
    }

    auto *process = new QProcess(QCoreApplication::instance());
    process->setProcessEnvironment(LaunchEnvironment::forApplication());
    process->setProgram(helper);
    QStringList arguments{QStringLiteral("--url"), url.toString(QUrl::FullyEncoded)};
    if (!mimeType.isEmpty()) {
        arguments << QStringLiteral("--mime") << mimeType;
    }
    if (!runExecutables) {
        arguments << QStringLiteral("--no-executables");
    }
    process->setArguments(arguments);
    QObject::connect(process, &QProcess::errorOccurred, process, [process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            qWarning() << "KDockW open URL helper failed to start:" << process->errorString();
            process->deleteLater();
        }
    });
    QObject::connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), process, &QObject::deleteLater);
    process->start();
    return true;
}

} // namespace kdockw::ApplicationLaunch
