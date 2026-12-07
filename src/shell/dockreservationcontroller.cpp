// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW contributors

#include "dockreservationcontroller.h"

#include <QLoggingCategory>

#include <algorithm>
#include <utility>

Q_LOGGING_CATEGORY(lcReservation, "kdockw.shell.reservation")

namespace kdockw
{

DockReservationController::DockReservationController(SurfaceFactory surfaceFactory,
                                                     VisualZoneSetter setVisualZone,
                                                     VisualCommitRequester requestVisualCommit)
    : m_surfaceFactory(std::move(surfaceFactory))
    , m_setVisualZone(std::move(setVisualZone))
    , m_requestVisualCommit(std::move(requestVisualCommit))
{
    m_pendingActivationTimer.setSingleShot(true);
    m_pendingActivationTimer.setInterval(100);
    QObject::connect(&m_pendingActivationTimer, &QTimer::timeout, [this] {
        activatePending();
    });
}

DockReservationController::~DockReservationController()
{
    destroySurface();
}

QString DockReservationController::modeName(ReservationMode mode)
{
    switch (mode) {
    case ReservationMode::None:
        return QStringLiteral("none");
    case ReservationMode::Standard:
        return QStringLiteral("standard");
    case ReservationMode::PlasmaCompatibility:
        return QStringLiteral("plasma-compatibility");
    }
    return QStringLiteral("unknown");
}

ReservationMode DockReservationController::requestedMode() const
{
    return m_requestedMode;
}

ReservationMode DockReservationController::effectiveMode() const
{
    return m_effectiveMode;
}

int DockReservationController::visualZone() const
{
    return m_visualZone;
}

bool DockReservationController::surfaceActive() const
{
    return m_surface && m_surface->isActive();
}

bool DockReservationController::pendingSurfaceActivation() const
{
    return m_pendingCompatibility;
}

int DockReservationController::effectiveDepth() const
{
    if (m_pendingCompatibility) {
        return m_pendingSpec.depth;
    }
    if (m_effectiveMode == ReservationMode::PlasmaCompatibility) {
        return m_surfaceSpec.depth;
    }
    return std::max(0, m_visualZone);
}

QString DockReservationController::fallbackReason() const
{
    return m_fallbackReason;
}

ReservationSurfaceSpec DockReservationController::surfaceSpec() const
{
    return m_surfaceSpec;
}

void DockReservationController::setVisualZone(int zone)
{
    if (m_visualZone == zone) {
        return;
    }
    m_visualZone = zone;
    if (m_setVisualZone) {
        m_setVisualZone(zone);
    }
    if (m_requestVisualCommit) {
        m_requestVisualCommit();
    }
}

void DockReservationController::destroySurface()
{
    if (m_surface) {
        m_surface->destroy();
    }
    m_surfaceSpec = {};
}

void DockReservationController::suspend()
{
    // The visual surface is about to be destroyed/recreated. Drop the separate
    // role first; the next evaluate() recreates it only after the visual
    // surface is ready and the new geometry is known.
    m_pendingCompatibility = false;
    m_pendingSpec = {};
    destroySurface();
}

ReservationMode DockReservationController::resolve(const ReservationRequest &request, QString *fallback) const
{
    if (!request.reserveScreenSpace
        || request.visibilityMode != DockPlatform::VisibilityMode::AlwaysVisible
        || request.depth <= 0) {
        return ReservationMode::None;
    }
    if (request.strategy != 1) {
        return ReservationMode::Standard;
    }
    if (!request.supported) {
        *fallback = QStringLiteral("separate reservation is not supported by this platform");
        return ReservationMode::Standard;
    }
    if (!request.screen || !request.outputSize.isValid()) {
        *fallback = QStringLiteral("the output is unavailable");
        return ReservationMode::Standard;
    }
    const bool vertical = request.edge == DockPlatform::Edge::Left || request.edge == DockPlatform::Edge::Right;
    const int outputSpan = vertical ? request.outputSize.height() : request.outputSize.width();
    if (outputSpan <= 0 || request.span <= 0) {
        *fallback = QStringLiteral("stable resting dock geometry is not available");
        return ReservationMode::Standard;
    }
    return ReservationMode::PlasmaCompatibility;
}

void DockReservationController::evaluate(const ReservationRequest &request)
{
    QString fallback;
    m_requestedMode = [&request] {
        if (!request.reserveScreenSpace
            || request.visibilityMode != DockPlatform::VisibilityMode::AlwaysVisible
            || request.depth <= 0) {
            return ReservationMode::None;
        }
        return request.strategy == 1 ? ReservationMode::PlasmaCompatibility : ReservationMode::Standard;
    }();
    ReservationMode mode = resolve(request, &fallback);
    m_fallbackReason = fallback;

    if (mode == ReservationMode::PlasmaCompatibility) {
        const bool vertical = request.edge == DockPlatform::Edge::Left || request.edge == DockPlatform::Edge::Right;
        const int outputSpan = vertical ? request.outputSize.height() : request.outputSize.width();
        ReservationSurfaceSpec spec{
            .edge = request.edge,
            .screen = request.screen,
            .span = std::clamp(request.span, 1, outputSpan),
            .depth = request.depth,
            .outputSize = request.outputSize,
        };

        // The visual zone and the helper must never both be positive. When the
        // visual surface is still positive, release it and wait for the
        // QQuickWindow frame commit before mapping the helper.
        if (m_visualZone != -1) {
            m_pendingSpec = spec;
            m_pendingCompatibility = true;
            m_effectiveMode = ReservationMode::PlasmaCompatibility;
            m_fallbackReason.clear();
            setVisualZone(-1);
            // A static layer-shell surface does not always receive another
            // frameSwapped notification after the visual zone changes. Keep
            // the frame path as the primary handoff and use a bounded timer as
            // the fallback so the helper cannot remain pending forever.
            m_pendingActivationTimer.start();
            qCInfo(lcReservation) << "deferred plasma-compatibility activation until visual zone commit";
            return;
        }

        m_pendingCompatibility = false;
        m_pendingSpec = {};
        if (m_surface && m_surface->isActive() && m_surfaceSpec == spec) {
            m_effectiveMode = ReservationMode::PlasmaCompatibility;
            m_fallbackReason.clear();
            return;
        }

        destroySurface();
        if (!m_surface && m_surfaceFactory) {
            m_surface = m_surfaceFactory();
        }
        if (!m_surface || !m_surface->create(spec) || !m_surface->isActive()) {
            destroySurface();
            m_fallbackReason = QStringLiteral("separate reservation surface initialization failed");
            mode = ReservationMode::Standard;
        } else {
            m_surfaceSpec = spec;
            m_effectiveMode = ReservationMode::PlasmaCompatibility;
            m_fallbackReason.clear();
            qCInfo(lcReservation) << "effective mode=plasma-compatibility"
                                  << "edge=" << static_cast<int>(spec.edge)
                                  << "span=" << spec.span << "depth=" << spec.depth;
            return;
        }
    }

    // Standard and No reservation never coexist with the separate surface.
    m_pendingActivationTimer.stop();
    m_pendingCompatibility = false;
    m_pendingSpec = {};
    destroySurface();
    setVisualZone(mode == ReservationMode::None ? 0 : request.depth);
    m_effectiveMode = mode;
    if (mode == ReservationMode::Standard && !m_fallbackReason.isEmpty()) {
        qCWarning(lcReservation) << "falling back to standard reservation:" << m_fallbackReason;
    }
    qCInfo(lcReservation) << "effective mode=" << modeName(mode)
                          << "requested=" << (request.strategy == 1 ? "plasma-compatibility" : "standard")
                          << "visualZone=" << m_visualZone
                          << "fallback=" << m_fallbackReason;
}

void DockReservationController::activatePending()
{
    m_pendingActivationTimer.stop();
    if (!m_pendingCompatibility) {
        return;
    }
    m_pendingCompatibility = false;
    if (m_effectiveMode != ReservationMode::PlasmaCompatibility || m_visualZone != -1) {
        m_pendingSpec = {};
        return;
    }

    const ReservationSurfaceSpec spec = m_pendingSpec;
    m_pendingSpec = {};
    destroySurface();
    if (!m_surface && m_surfaceFactory) {
        m_surface = m_surfaceFactory();
    }
    if (!m_surface || !m_surface->create(spec) || !m_surface->isActive()) {
        destroySurface();
        m_fallbackReason = QStringLiteral("separate reservation surface initialization failed");
        m_effectiveMode = ReservationMode::Standard;
        setVisualZone(spec.depth);
        qCWarning(lcReservation) << "falling back to standard reservation:" << m_fallbackReason;
        return;
    }
    m_surfaceSpec = spec;
    m_effectiveMode = ReservationMode::PlasmaCompatibility;
    m_fallbackReason.clear();
    qCInfo(lcReservation) << "effective mode=plasma-compatibility"
                          << "edge=" << static_cast<int>(spec.edge)
                          << "span=" << spec.span << "depth=" << spec.depth;
}

} // namespace kdockw
