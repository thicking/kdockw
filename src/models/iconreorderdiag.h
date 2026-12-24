// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#pragma once

#include <QElapsedTimer>
#include <QString>

// Monotonic millisecond timestamp for [KDOCKW_ICON_REORDER] traces.
// Process-wide, started on first use. Opt-in only: every call site gates
// on diagnosticTaskLoggingEnabled() (KDOCKW_TASK_DIAGNOSTICS=1), which is
// always false outside diagnostic builds, so production has no tracing
// cost beyond the gate checks.
namespace kdockw
{

inline qint64 iconReorderNowMs()
{
    static QElapsedTimer clock;
    if (!clock.isValid()) {
        clock.start();
    }
    return clock.elapsed();
}

inline QString iconReorderPrefix()
{
    return QStringLiteral("[KDOCKW_ICON_REORDER t=%1]").arg(iconReorderNowMs());
}

} // namespace kdockw
