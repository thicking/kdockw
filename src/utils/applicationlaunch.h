// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#pragma once

#include <QString>
#include <QUrl>

namespace kdockw::ApplicationLaunch
{

/// Open @p url through the installed helper process with the production
/// environment. The helper is needed because KIO OpenUrlJob performs its
/// actual fork asynchronously, after start() returns.
[[nodiscard]] bool openUrl(const QUrl &url, const QString &mimeType = {}, bool runExecutables = true);

} // namespace kdockw::ApplicationLaunch
