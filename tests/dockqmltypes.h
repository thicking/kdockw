// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#pragma once

#include "scenegraph/clippedpipewiresourceitem.h"
#include "models/downloadsstackmodel.h"
#include "models/folderstackmodel.h"
#include "models/mediaartworkitem.h"
#include "platform/gpuseselection.h"
#include "utils/springzoomcontroller.h"
#include "utils/launcherresizecontroller.h"

#include <QDir>
#include <QtQml>

// Keep standalone QML harnesses aligned with the types registered by
// Application::run(). Each harness invokes this once before creating a QML
// engine that loads the production dock or preview components.
inline void registerDockQmlTypes()
{
    qmlRegisterType<kdockw::ClippedPipeWireSourceItem>("com.thicking.kdockw", 1, 0, "ClippedPipeWireSourceItem");
    qmlRegisterType<kdockw::SpringZoomController>("com.thicking.kdockw", 1, 0, "SpringZoomController");
    qmlRegisterType<LauncherResizeController>("com.thicking.kdockw", 1, 0, "LauncherResizeController");
    qmlRegisterType<kdockw::FolderStackModel>("com.thicking.kdockw", 1, 0, "FolderStackModel");
    qmlRegisterType<kdockw::MediaArtworkItem>("com.thicking.kdockw", 1, 0, "MediaArtworkItem");
    qmlRegisterSingletonType<kdockw::DownloadsStackModel>(
        "com.thicking.kdockw", 1, 0, "DownloadsStack", [](QQmlEngine *, QJSEngine *) -> QObject * {
            static kdockw::DownloadsStackModel *model = nullptr;
            if (!model) {
                model = new kdockw::DownloadsStackModel;
                const QString testDirectory = QDir::tempPath() + QStringLiteral("/kdockw-qml-downloads-test");
                QDir().mkpath(testDirectory);
                model->setDirectoryPath(testDirectory);
                QQmlEngine::setObjectOwnership(model, QQmlEngine::CppOwnership);
            }
            return model;
        });
    // Application::run() creates the GraphicsSelection object before the
    // settings window engine exists; harnesses that open the settings pages
    // need the same read-only singleton.
    qmlRegisterSingletonType<kdockw::GraphicsSelection>(
        "com.thicking.kdockw", 1, 0, "DockGraphics", [](QQmlEngine *, QJSEngine *) -> QObject * {
            static kdockw::GraphicsSelection *selection = nullptr;
            if (!selection) {
                selection = new kdockw::GraphicsSelection;
                QQmlEngine::setObjectOwnership(selection, QQmlEngine::CppOwnership);
            }
            return selection;
        });
}
