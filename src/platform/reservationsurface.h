// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW contributors

#pragma once

#include "dockplatform.h"

#include <QPointer>
#include <QScreen>
#include <QSize>

namespace kdockw
{

/// Geometry requested from a separate reservation surface.
struct ReservationSurfaceSpec {
    DockPlatform::Edge edge = DockPlatform::Edge::Bottom;
    QPointer<QScreen> screen;
    int span = 0; ///< Resting length along the dock edge, in logical pixels.
    int depth = 0; ///< Reserved depth from the edge, including the window gap.
    QSize outputSize;

    [[nodiscard]] bool isValid() const
    {
        return screen && span > 0 && depth > 0 && outputSize.isValid();
    }

    friend bool operator==(const ReservationSurfaceSpec &, const ReservationSurfaceSpec &) = default;
};

/// Owns one separate layer-shell surface that publishes the reservation zone.
class ReservationSurface
{
public:
    virtual ~ReservationSurface() = default;

    /// Create and map the surface. A false result means the caller must fall
    /// back to Standard reservation.
    virtual bool create(const ReservationSurfaceSpec &spec) = 0;

    /// Destroy the surface synchronously so the compositor releases its zone
    /// before the visual surface acquires a positive zone again.
    virtual void destroy() = 0;

    [[nodiscard]] virtual bool isActive() const = 0;
};

} // namespace kdockw
