// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW contributors

#pragma once

#include "reservationsurface.h"

namespace LayerShellQt
{
class Window;
}

class QWindow;

namespace kdockw
{

/**
 * Wayland reservation surface for the experimental Plasma panel compatibility
 * mode.
 *
 * The window is a transparent raster surface with no QML tree. It requests a
 * single-edge layer-shell anchor and a finite desired size, publishes a
 * positive exclusive zone, and is transparent to input and keyboard focus.
 */
class WaylandReservationSurface final : public ReservationSurface
{
public:
    WaylandReservationSurface() = default;
    ~WaylandReservationSurface() override;

    bool create(const ReservationSurfaceSpec &spec) override;
    void destroy() override;
    [[nodiscard]] bool isActive() const override;

private:
    QWindow *m_window = nullptr;
    LayerShellQt::Window *m_layerWindow = nullptr;
    ReservationSurfaceSpec m_spec;
};

} // namespace kdockw
