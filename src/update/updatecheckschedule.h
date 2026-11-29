// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#pragma once

#include <QDateTime>

#include <optional>

namespace kdockw
{

/// Automatic checks are spaced from the last successful check, so a restart
/// never grants a fresh interval.
inline constexpr qint64 kAutomaticCheckIntervalSeconds = 3 * 60 * 60;

/// A transient network or API failure is retried after this delay unless the
/// server imposed a later rate-limit deadline.
inline constexpr qint64 kTransientRetryIntervalSeconds = 15 * 60;

/// Stored server deadlines further away than this are treated as corrupt or
/// as a large backward clock jump instead of blocking checks indefinitely.
inline constexpr qint64 kMaximumServerRetryHorizonSeconds = 7 * 24 * 60 * 60;

enum class UpdateCheckAction {
    Disabled,
    Blocked,
    CheckNow,
    Wait,
};

enum class UpdateCheckReason {
    AutomaticChecksDisabled,
    CheckInFlight,
    NoHistory,
    IntervalElapsed,
    WaitingForInterval,
    WaitingForTransientRetry,
    WaitingForRateLimit,
};

struct UpdateCheckInput {
    QDateTime now;
    std::optional<QDateTime> lastSuccessfulCheck;
    std::optional<QDateTime> lastAutomaticAttempt;
    std::optional<QDateTime> retryAfter;
    bool automaticChecksEnabled = true;
    bool checkInFlight = false;
    /// Diagnostic builds may shorten these values for mock-only acceptance.
    /// Production always uses the defaults.
    qint64 intervalSeconds = kAutomaticCheckIntervalSeconds;
    qint64 transientRetrySeconds = kTransientRetryIntervalSeconds;
};

struct UpdateCheckDecision {
    UpdateCheckAction action = UpdateCheckAction::Disabled;
    UpdateCheckReason reason = UpdateCheckReason::AutomaticChecksDisabled;
    /// Meaningful for Wait. For CheckNow the caller may act immediately.
    QDateTime dueAt;
};

/// Compute the next automatic-check decision without timers, network access or
/// side effects. All timestamps are converted to UTC; invalid values are
/// ignored and timestamps in the future are treated as recoverable clock skew.
[[nodiscard]] inline UpdateCheckDecision decideUpdateCheck(const UpdateCheckInput &input)
{
    if (!input.automaticChecksEnabled) {
        return {UpdateCheckAction::Disabled, UpdateCheckReason::AutomaticChecksDisabled, {}};
    }
    if (input.checkInFlight) {
        return {UpdateCheckAction::Blocked, UpdateCheckReason::CheckInFlight, {}};
    }

    const QDateTime now = input.now.toUTC();
    const auto lastSuccess = input.lastSuccessfulCheck ? std::optional<QDateTime>(input.lastSuccessfulCheck->toUTC()) : std::nullopt;
    const auto lastAttempt = input.lastAutomaticAttempt ? std::optional<QDateTime>(input.lastAutomaticAttempt->toUTC()) : std::nullopt;
    const auto retryAfter = input.retryAfter ? std::optional<QDateTime>(input.retryAfter->toUTC()) : std::nullopt;
    const qint64 intervalSeconds = input.intervalSeconds > 0 ? input.intervalSeconds : kAutomaticCheckIntervalSeconds;
    const qint64 transientRetrySeconds = input.transientRetrySeconds > 0 ? input.transientRetrySeconds : kTransientRetryIntervalSeconds;

    // Without history the first check happens at startup. A stored success in
    // the future is recoverable clock skew and must not postpone checks.
    UpdateCheckReason reason = lastSuccess ? UpdateCheckReason::IntervalElapsed : UpdateCheckReason::NoHistory;
    QDateTime dueAt = now;
    if (lastSuccess && *lastSuccess <= now) {
        dueAt = lastSuccess->addSecs(intervalSeconds);
    }

    if (dueAt > now) {
        reason = UpdateCheckReason::WaitingForInterval;
    }

    // An attempt newer than the last success means the previous check failed.
    // A failed attempt in the future is also clock skew, not a reason to wait.
    if (lastAttempt && *lastAttempt <= now && (!lastSuccess || *lastAttempt > *lastSuccess)) {
        const QDateTime transientDue = lastAttempt->addSecs(transientRetrySeconds);
        if (transientDue > dueAt) {
            dueAt = transientDue;
            reason = UpdateCheckReason::WaitingForTransientRetry;
        }
    }

    if (retryAfter && *retryAfter > now) {
        const qint64 distance = now.secsTo(*retryAfter);
        if (distance <= kMaximumServerRetryHorizonSeconds && *retryAfter > dueAt) {
            dueAt = *retryAfter;
            reason = UpdateCheckReason::WaitingForRateLimit;
        }
    }

    if (dueAt <= now) {
        return {UpdateCheckAction::CheckNow, reason, now};
    }
    return {UpdateCheckAction::Wait, reason, dueAt};
}

} // namespace kdockw
