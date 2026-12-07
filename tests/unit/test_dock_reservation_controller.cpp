// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW contributors

#include "platform/reservationsurface.h"
#include "shell/dockreservationcontroller.h"

#include <catch2/catch_test_macros.hpp>

#include <QGuiApplication>
#include <QScreen>
#include <QTest>

#include <memory>
#include <vector>

namespace
{

class FakeReservationSurface final : public kdockw::ReservationSurface
{
public:
    bool create(const kdockw::ReservationSurfaceSpec &spec) override
    {
        ++creates;
        lastSpec = spec;
        active = !failCreate;
        return active;
    }

    void destroy() override
    {
        if (active) {
            ++destroys;
        }
        active = false;
    }

    [[nodiscard]] bool isActive() const override
    {
        return active;
    }

    int creates = 0;
    int destroys = 0;
    bool failCreate = false;
    bool active = false;
    kdockw::ReservationSurfaceSpec lastSpec;
};

struct Harness {
    FakeReservationSurface *surface = nullptr;
    std::vector<int> zones;
    int visualCommitRequests = 0;
    bool doublePositiveZone = false;

    kdockw::DockReservationController controller()
    {
        return kdockw::DockReservationController(
            [this] {
                auto candidate = std::make_unique<FakeReservationSurface>();
                surface = candidate.get();
                return candidate;
            },
            [this](int zone) {
                if (zone > 0 && surface && surface->isActive()) {
                    doublePositiveZone = true;
                }
                zones.push_back(zone);
            },
            [this] { ++visualCommitRequests; });
    }
};

kdockw::ReservationRequest request(kdockw::DockPlatform::Edge edge = kdockw::DockPlatform::Edge::Left)
{
    kdockw::ReservationRequest value;
    value.screen = QGuiApplication::primaryScreen();
    value.outputSize = QSize(1600, 900);
    value.edge = edge;
    value.span = 400;
    value.depth = 76;
    value.supported = true;
    return value;
}

} // namespace

TEST_CASE("Standard reservation keeps the visual positive zone", "[reservation]")
{
    Harness harness;
    auto controller = harness.controller();
    auto value = request();
    value.strategy = 0;

    controller.evaluate(value);

    CHECK(controller.requestedMode() == kdockw::ReservationMode::Standard);
    CHECK(controller.effectiveMode() == kdockw::ReservationMode::Standard);
    CHECK(controller.visualZone() == 76);
    CHECK_FALSE(controller.surfaceActive());
    CHECK_FALSE(controller.fallbackReason().contains(QLatin1String("failed")));
    CHECK(harness.surface == nullptr);
    CHECK(harness.zones == std::vector<int>{76});
}

TEST_CASE("Plasma compatibility releases the visual zone and creates one surface", "[reservation]")
{
    Harness harness;
    auto controller = harness.controller();
    auto value = request();
    value.strategy = 1;

    controller.evaluate(value);
    CHECK(controller.pendingSurfaceActivation());
    CHECK(controller.visualZone() == -1);
    CHECK_FALSE(controller.surfaceActive());
    CHECK(harness.visualCommitRequests > 0);
    controller.activatePending();

    REQUIRE(harness.surface);
    CHECK(controller.requestedMode() == kdockw::ReservationMode::PlasmaCompatibility);
    CHECK(controller.effectiveMode() == kdockw::ReservationMode::PlasmaCompatibility);
    CHECK(controller.visualZone() == -1);
    CHECK(controller.surfaceActive());
    CHECK(harness.surface->creates == 1);
    CHECK(harness.surface->lastSpec.span == 400);
    CHECK(harness.surface->lastSpec.depth == 76);
    CHECK(harness.surface->lastSpec.edge == kdockw::DockPlatform::Edge::Left);
    CHECK_FALSE(harness.doublePositiveZone);

    controller.evaluate(value);
    controller.activatePending();
    CHECK(harness.surface->creates == 1);
    CHECK(harness.surface->destroys == 0);
}

TEST_CASE("Compatibility activates through the bounded frame fallback", "[reservation]")
{
    Harness harness;
    auto controller = harness.controller();
    auto value = request();
    value.strategy = 1;

    controller.evaluate(value);
    REQUIRE(controller.pendingSurfaceActivation());
    CHECK(controller.visualZone() == -1);
    CHECK(harness.visualCommitRequests > 0);

    // A static layer-shell surface may not emit another frameSwapped after the
    // visual zone change. The controller must still create the helper.
    QTRY_VERIFY_WITH_TIMEOUT(controller.surfaceActive(), 2000);
    CHECK(controller.effectiveMode() == kdockw::ReservationMode::PlasmaCompatibility);
    CHECK_FALSE(harness.doublePositiveZone);
}

TEST_CASE("Reservation mode changes release the old owner first", "[reservation]")
{
    Harness harness;
    auto controller = harness.controller();
    auto value = request();
    value.strategy = 1;
    controller.evaluate(value);
    controller.activatePending();
    REQUIRE(harness.surface);
    REQUIRE(harness.surface->active);

    value.strategy = 0;
    controller.evaluate(value);
    CHECK(controller.effectiveMode() == kdockw::ReservationMode::Standard);
    CHECK(controller.visualZone() == 76);
    CHECK(harness.surface->destroys == 1);
    CHECK_FALSE(harness.doublePositiveZone);

    value.reserveScreenSpace = false;
    controller.evaluate(value);
    CHECK(controller.effectiveMode() == kdockw::ReservationMode::None);
    CHECK(controller.visualZone() == 0);
    CHECK_FALSE(controller.surfaceActive());
}

TEST_CASE("No reservation and hidden visibility modes never create a surface", "[reservation]")
{
    Harness harness;
    auto controller = harness.controller();
    auto value = request();
    value.strategy = 1;
    value.reserveScreenSpace = false;

    controller.evaluate(value);
    CHECK(controller.effectiveMode() == kdockw::ReservationMode::None);
    CHECK(controller.visualZone() == 0);
    CHECK(harness.surface == nullptr);

    value.reserveScreenSpace = true;
    value.visibilityMode = kdockw::DockPlatform::VisibilityMode::AutoHide;
    controller.evaluate(value);
    CHECK(controller.effectiveMode() == kdockw::ReservationMode::None);
    CHECK(controller.visualZone() == 0);
    CHECK(harness.surface == nullptr);
}

TEST_CASE("Unsupported or invalid compatibility geometry falls back to Standard", "[reservation]")
{
    Harness harness;
    auto controller = harness.controller();
    auto value = request();
    value.strategy = 1;

    value.supported = false;
    controller.evaluate(value);
    CHECK(controller.effectiveMode() == kdockw::ReservationMode::Standard);
    CHECK(controller.visualZone() == 76);
    CHECK_FALSE(controller.fallbackReason().isEmpty());
    CHECK(harness.surface == nullptr);

    value.supported = true;
    value.span = 0;
    controller.evaluate(value);
    CHECK(controller.effectiveMode() == kdockw::ReservationMode::Standard);
    CHECK(controller.visualZone() == 76);
    CHECK_FALSE(controller.fallbackReason().isEmpty());
}

TEST_CASE("Surface initialization failure falls back without leaving a positive helper", "[reservation]")
{
    Harness harness;
    auto controller = harness.controller();
    auto value = request();
    value.strategy = 1;

    // The factory creates the surface only when evaluate() asks for it.
    controller.evaluate(value);
    controller.activatePending();
    REQUIRE(harness.surface);
    harness.surface->failCreate = true;

    // Force a recreate by changing the spec.
    value.span = 420;
    controller.evaluate(value);

    CHECK(controller.effectiveMode() == kdockw::ReservationMode::Standard);
    CHECK(controller.visualZone() == 76);
    CHECK(controller.fallbackReason().contains(QLatin1String("initialization")));
    CHECK_FALSE(harness.doublePositiveZone);
}

TEST_CASE("Suspending and re-evaluating does not leave a stale reservation", "[reservation]")
{
    Harness harness;
    auto controller = harness.controller();
    auto value = request();
    value.strategy = 1;
    controller.evaluate(value);
    controller.activatePending();
    REQUIRE(harness.surface->active);

    controller.suspend();
    CHECK_FALSE(controller.surfaceActive());
    CHECK_FALSE(harness.surface->active);
    CHECK(controller.visualZone() == -1);

    controller.evaluate(value);
    controller.activatePending();
    CHECK(controller.surfaceActive());
    CHECK(harness.surface->creates == 2);
    CHECK_FALSE(harness.doublePositiveZone);
}

TEST_CASE("Unlock recovery re-evaluates the reservation and recreates one helper", "[reservation][unlock]")
{
    // DockView::handleScreenLockChanged() destroys the helper on lock and must
    // call updateReservation() on the unchanged unlock path.  This is the
    // controller half of that contract: suspend followed by one evaluate()
    // creates exactly one positive helper and releases the visual zone.
    Harness harness;
    auto controller = harness.controller();
    auto value = request();
    value.strategy = 1;
    controller.evaluate(value);
    controller.activatePending();
    REQUIRE(harness.surface->active);

    controller.suspend();
    CHECK_FALSE(controller.surfaceActive());
    CHECK_FALSE(harness.surface->active);

    controller.evaluate(value);
    controller.activatePending();
    CHECK(controller.effectiveMode() == kdockw::ReservationMode::PlasmaCompatibility);
    CHECK(controller.surfaceActive());
    CHECK(controller.visualZone() == -1);
    CHECK(harness.surface->creates == 2);
    CHECK_FALSE(harness.doublePositiveZone);
}
