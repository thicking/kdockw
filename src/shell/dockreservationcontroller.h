// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW contributors

#pragma once

#include "platform/dockplatform.h"
#include "platform/reservationsurface.h"

#include <QPointer>
#include <QSize>
#include <QTimer>
#include <QString>

#include <functional>
#include <memory>

namespace kdockw
{

/// Requested reservation mode before platform/geometry checks.
enum class ReservationMode {
    None = 0,
    Standard = 1,
    PlasmaCompatibility = 2,
};

/// Inputs used to resolve and apply one reservation state.
struct ReservationRequest {
    bool reserveScreenSpace = true;
    int strategy = 0; ///< KConfig value; 1 requests Plasma compatibility.
    DockPlatform::VisibilityMode visibilityMode = DockPlatform::VisibilityMode::AlwaysVisible;
    bool supported = false;
    DockPlatform::Edge edge = DockPlatform::Edge::Bottom;
    QPointer<QScreen> screen;
    QSize outputSize;
    int span = 0;
    int depth = 0;
};

/**
 * Resolves Standard, experimental Plasma compatibility and No reservation.
 *
 * The controller owns the optional separate surface. It guarantees that the
 * visual surface gets a positive zone only after the separate surface is
 * destroyed, and that the separate surface is created only after the visual
 * surface has released its positive zone. Invalid geometry, unsupported
 * platforms and surface-creation failures fall back to Standard.
 */
class DockReservationController
{
public:
    using SurfaceFactory = std::function<std::unique_ptr<ReservationSurface>()>;
    using VisualZoneSetter = std::function<void(int)>;
    using VisualCommitRequester = std::function<void()>;

    DockReservationController(SurfaceFactory surfaceFactory,
                              VisualZoneSetter setVisualZone,
                              VisualCommitRequester requestVisualCommit = {});
    ~DockReservationController();

    DockReservationController(const DockReservationController &) = delete;
    DockReservationController &operator=(const DockReservationController &) = delete;

    void evaluate(const ReservationRequest &request);

    /// Called after the visual surface's negative-zone frame has committed.
    /// Creates the pending separate role only after the visual positive zone is
    /// released.
    void activatePending();

    /// Destroy the separate surface without changing the current visual zone.
    /// Used while the dock surface is being recreated for lock/DPMS recovery.
    void suspend();

    [[nodiscard]] ReservationMode requestedMode() const;
    [[nodiscard]] ReservationMode effectiveMode() const;
    [[nodiscard]] int visualZone() const;
    [[nodiscard]] bool surfaceActive() const;
    [[nodiscard]] bool pendingSurfaceActivation() const;
    [[nodiscard]] int effectiveDepth() const;
    [[nodiscard]] QString fallbackReason() const;
    [[nodiscard]] ReservationSurfaceSpec surfaceSpec() const;

    /// Stable diagnostic strings for traces and tests.
    [[nodiscard]] static QString modeName(ReservationMode mode);

private:
    [[nodiscard]] ReservationMode resolve(const ReservationRequest &request, QString *fallback) const;
    void setVisualZone(int zone);
    void destroySurface();

    SurfaceFactory m_surfaceFactory;
    VisualZoneSetter m_setVisualZone;
    VisualCommitRequester m_requestVisualCommit;
    std::unique_ptr<ReservationSurface> m_surface;
    ReservationSurfaceSpec m_surfaceSpec;
    ReservationMode m_requestedMode = ReservationMode::Standard;
    ReservationMode m_effectiveMode = ReservationMode::Standard;
    QString m_fallbackReason;
    ReservationSurfaceSpec m_pendingSpec;
    QTimer m_pendingActivationTimer;
    bool m_pendingCompatibility = false;
    int m_visualZone = -999;
};

} // namespace kdockw
