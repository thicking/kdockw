// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#include <KIO/OpenUrlJob>

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QUrl>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("kdockw-open-url-helper"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Open a URL in the user's production environment."));
    parser.addHelpOption();
    const QCommandLineOption urlOption({QStringLiteral("u"), QStringLiteral("url")}, QStringLiteral("URL to open"), QStringLiteral("url"));
    const QCommandLineOption mimeOption(QStringLiteral("mime"), QStringLiteral("MIME type hint"), QStringLiteral("mime"));
    const QCommandLineOption noExecutablesOption(QStringLiteral("no-executables"), QStringLiteral("Refuse to run executables"));
    parser.addOption(urlOption);
    parser.addOption(mimeOption);
    parser.addOption(noExecutablesOption);
    parser.addPositionalArgument(QStringLiteral("url"), QStringLiteral("URL to open"));
    parser.process(app);

    const QString urlText = parser.isSet(urlOption) ? parser.value(urlOption) : parser.positionalArguments().value(0);
    const QUrl url(urlText, QUrl::StrictMode);
    if (!url.isValid()) {
        return 2;
    }

    auto *job = new KIO::OpenUrlJob(url, parser.value(mimeOption), &app);
    job->setRunExecutables(!parser.isSet(noExecutablesOption));
    job->setShowOpenOrExecuteDialog(false);
    QObject::connect(job, &KJob::result, &app, [&app](KJob *finished) {
        QCoreApplication::exit(finished->error() == KJob::NoError ? 0 : 1);
    });
    job->start();
    return app.exec();
}
