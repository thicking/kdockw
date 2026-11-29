// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#pragma once

#include <QProcessEnvironment>
#include <QString>

namespace kdockw
{

/// Restores the production environment for processes launched by the user.
///
/// The diagnostic candidate itself keeps its isolated XDG paths and diagnostic
/// switches. Only an explicit user-application launch gets the production
/// values, including the original absence of unset XDG variables.
class LaunchEnvironment
{
public:
    static void initialize();

    /// Environment for a QProcess-based helper such as pactl.
    [[nodiscard]] static QProcessEnvironment forApplication();

    /// Temporarily applies the production environment for the duration of a
    /// synchronous KIO launch call. Nested guards are reference-counted and
    /// the previous environment is restored exactly.
    class ScopedProduction
    {
    public:
        ScopedProduction();
        ~ScopedProduction();
        ScopedProduction(const ScopedProduction &) = delete;
        ScopedProduction &operator=(const ScopedProduction &) = delete;

    private:
        bool m_active = false;
    };
};

} // namespace kdockw
