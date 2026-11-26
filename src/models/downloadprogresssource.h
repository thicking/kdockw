// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#pragma once

#include <QVariantList>

class QObject;

namespace kdockw
{

/**
 * Read-only source of application progress that can be associated with
 * browser download activity. It deliberately exposes an aggregate list, not
 * per-file progress: Unity LauncherEntry does not identify which operation
 * the percentage belongs to.
 */
class DownloadProgressSource
{
public:
    virtual ~DownloadProgressSource() = default;

    /// Each map contains appId, name and progress (0..100).
    [[nodiscard]] virtual QVariantList visibleProgressEntries() const = 0;

    /// QObject used to subscribe to revisionChanged().
    [[nodiscard]] virtual QObject *progressNotifier() = 0;
};

} // namespace kdockw
