// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#include <catch2/catch_test_macros.hpp>

#include "utils/docksizing.h"

#include <cmath>

namespace
{
kdockw::DockSizingItem iconItem()
{
    return {0.0, true};
}

kdockw::DockSizingItem fixedItem(double extent)
{
    return {extent, false};
}

kdockw::DockSizingInput baseInput(int icons, double available)
{
    kdockw::DockSizingInput input;
    input.availableLength = available;
    input.configuredIconSize = 48.0;
    input.configuredSpacing = 10.0;
    input.minimumIconSize = kdockw::kMinimumAdaptiveIconSize;
    input.leadingPadding = 8.0;
    input.trailingPadding = 8.0;
    input.maxZoomFactor = 1.9;
    input.items.assign(icons, iconItem());
    return input;
}
}

TEST_CASE("Adaptive dock sizing keeps the configured layout when it fits", "[docksizing]")
{
    auto input = baseInput(8, 1920.0);
    const auto result = kdockw::computeAdaptiveDockSizing(input);

    CHECK(result.iconSize == 48.0);
    CHECK(result.spacing == 10.0);
    CHECK_FALSE(result.adapted);
    CHECK(result.fits);
    CHECK(result.overflow == 0.0);
    CHECK(result.scale == 1.0);
}

TEST_CASE("Adaptive dock sizing shrinks icons and spacing proportionally", "[docksizing]")
{
    auto input = baseInput(30, 1000.0);
    const auto result = kdockw::computeAdaptiveDockSizing(input);

    CHECK(result.iconSize < 48.0);
    CHECK(result.iconSize >= kdockw::kMinimumAdaptiveIconSize);
    CHECK(result.adapted);
    CHECK(result.fits);
    CHECK(result.spacing < 10.0);
    CHECK(result.scale == result.iconSize / 48.0);
    CHECK(result.contentLength + result.magnificationReserve
          <= result.availableContentLength + 1e-6);
}

TEST_CASE("Adaptive dock sizing restores the configured size after rows are removed", "[docksizing]")
{
    auto crowded = baseInput(40, 1000.0);
    const auto crowdedResult = kdockw::computeAdaptiveDockSizing(crowded);
    CHECK(crowdedResult.adapted);

    auto sparse = baseInput(4, 1000.0);
    const auto sparseResult = kdockw::computeAdaptiveDockSizing(sparse);
    CHECK(sparseResult.iconSize == 48.0);
    CHECK(sparseResult.spacing == 10.0);
    CHECK_FALSE(sparseResult.adapted);
}

TEST_CASE("Adaptive dock sizing follows orientation and screen geometry", "[docksizing]")
{
    auto landscape = baseInput(24, 1920.0);
    auto portrait = baseInput(24, 900.0);

    const auto landscapeResult = kdockw::computeAdaptiveDockSizing(landscape);
    const auto portraitResult = kdockw::computeAdaptiveDockSizing(portrait);

    CHECK(landscapeResult.iconSize == 48.0);
    CHECK(portraitResult.iconSize < landscapeResult.iconSize);
    CHECK(portraitResult.adapted);
    CHECK(portraitResult.fits);
}

TEST_CASE("Adaptive dock sizing preserves fixed widget extents", "[docksizing]")
{
    kdockw::DockSizingInput input;
    input.availableLength = 340.0;
    input.configuredIconSize = 48.0;
    input.configuredSpacing = 10.0;
    input.leadingPadding = 8.0;
    input.trailingPadding = 8.0;
    input.maxZoomFactor = 1.9;
    input.items = {iconItem(), fixedItem(32.0), fixedItem(200.0), iconItem()};

    const auto result = kdockw::computeAdaptiveDockSizing(input);
    CHECK(result.adapted);
    CHECK(result.fits);
    CHECK(result.contentLength == result.iconSize * 2.0 + 32.0 + 200.0
              + result.spacing * 3.0);
}

TEST_CASE("Adaptive dock sizing reserves growth for magnification", "[docksizing]")
{
    auto input = baseInput(30, 1200.0);
    input.maxZoomFactor = 1.9;
    const auto withZoom = kdockw::computeAdaptiveDockSizing(input);

    input.maxZoomFactor = 1.0;
    const auto withoutZoom = kdockw::computeAdaptiveDockSizing(input);

    CHECK(withZoom.iconSize <= withoutZoom.iconSize);
    CHECK(withZoom.magnificationReserve > 0.0);
    CHECK(std::abs(withZoom.magnificationReserve - withZoom.iconSize * 0.9) < 1e-9);
    CHECK(withoutZoom.magnificationReserve == 0.0);
    CHECK(withZoom.fits);
}

TEST_CASE("Adaptive vertical sizing includes both primary-axis insets", "[docksizing]")
{
    // The vertical dock uses the asymmetric configured top/bottom values as
    // one total inset. Both must reduce the available height; the centered
    // panel then splits the remaining space equally.
    auto input = baseInput(32, 1080.0);
    input.configuredIconSize = 36.0;
    input.configuredSpacing = 7.0;
    input.leadingPadding = 8.0;
    input.trailingPadding = 0.0;
    input.maxZoomFactor = 1.7;

    const auto result = kdockw::computeAdaptiveDockSizing(input);
    CHECK(result.availableContentLength == 1072.0);
    CHECK(result.adapted);
    CHECK(result.iconSize > kdockw::kMinimumAdaptiveIconSize);
    CHECK(result.fits);
    CHECK(result.contentLength + result.magnificationReserve
          <= result.availableContentLength + 1e-6);

    // The compositor can shorten the stretched layer surface inside an
    // exclusive zone (for example below a 32 px top panel). The fit must use
    // that real length, not the full 1080 px output height.
    input.availableLength = 1048.0;
    const auto constrained = kdockw::computeAdaptiveDockSizing(input);
    CHECK(constrained.availableContentLength == 1040.0);
    CHECK(constrained.iconSize > kdockw::kMinimumAdaptiveIconSize);
    CHECK(constrained.fits);
    CHECK(constrained.contentLength + constrained.magnificationReserve
          <= constrained.availableContentLength + 1e-6);
}

TEST_CASE("Overflow stack activates only after the full row fails at the minimum", "[docksizing][overflow]")
{
    auto input = baseInput(8, 1920.0);
    auto result = kdockw::computeDockOverflow(input, 24.0);
    CHECK_FALSE(result.active);
    CHECK(result.visibleCount == 8);

    input = baseInput(80, 600.0);
    result = kdockw::computeDockOverflow(input, 24.0);
    CHECK(result.active);
    CHECK(result.visibleCount > 0);
    CHECK(result.visibleCount < 80);
    CHECK(result.contentLength + result.magnificationReserve
          <= result.availableContentLength + 1e-6);
}

TEST_CASE("Overflow stack reserves the ellipsis slot and its magnification growth", "[docksizing][overflow]")
{
    auto input = baseInput(40, 700.0);
    input.maxZoomFactor = 1.8;
    const auto withZoom = kdockw::computeDockOverflow(input, 24.0);

    input.maxZoomFactor = 1.0;
    const auto withoutZoom = kdockw::computeDockOverflow(input, 24.0);

    CHECK(withZoom.active);
    CHECK(withZoom.visibleCount < 40);
    CHECK(withZoom.visibleCount <= withoutZoom.visibleCount);
    CHECK(withZoom.magnificationReserve > 0.0);
    CHECK(withZoom.contentLength + withZoom.magnificationReserve
          <= withZoom.availableContentLength + 1e-6);
}

TEST_CASE("Overflow stack keeps a visible prefix and reports residual overflow", "[docksizing][overflow]")
{
    auto input = baseInput(100, 20.0);
    input.leadingPadding = 8.0;
    input.trailingPadding = 0.0;
    input.boundaryIndex = 30;
    input.hasBoundary = true;

    const auto result = kdockw::computeDockOverflow(input, kdockw::kMinimumAdaptiveIconSize);
    CHECK(result.active);
    CHECK(result.visibleCount == 0);
    CHECK(result.availableContentLength == 12.0);
    CHECK(result.overflow > 0.0);
    CHECK(result.contentLength + result.magnificationReserve
          >= result.availableContentLength);
}

TEST_CASE("Adaptive dock sizing reports residual overflow at the minimum", "[docksizing]")
{
    auto input = baseInput(100, 400.0);
    const auto result = kdockw::computeAdaptiveDockSizing(input);

    CHECK(result.iconSize == kdockw::kMinimumAdaptiveIconSize);
    CHECK(result.adapted);
    CHECK_FALSE(result.fits);
    CHECK(result.overflow > 0.0);
    CHECK(result.spacing == 10.0 * kdockw::kMinimumAdaptiveIconSize / 48.0);
}

TEST_CASE("Adaptive dock sizing is deterministic and does not modify configuration", "[docksizing]")
{
    auto input = baseInput(17, 777.5);
    input.configuredIconSize = 53.0;
    input.configuredSpacing = 7.0;
    input.leadingPadding = 8.0;
    input.trailingPadding = 8.0;

    const auto first = kdockw::computeAdaptiveDockSizing(input);
    const auto second = kdockw::computeAdaptiveDockSizing(input);

    CHECK(first.iconSize == second.iconSize);
    CHECK(first.spacing == second.spacing);
    CHECK(first.contentLength == second.contentLength);
    CHECK(input.configuredIconSize == 53.0);
    CHECK(input.configuredSpacing == 7.0);
    CHECK(first.iconSize <= input.configuredIconSize);
}

TEST_CASE("Adaptive dock sizing handles an empty dock and invalid geometry", "[docksizing]")
{
    auto empty = baseInput(0, 0.0);
    const auto emptyResult = kdockw::computeAdaptiveDockSizing(empty);
    CHECK(emptyResult.iconSize == 48.0);
    CHECK(emptyResult.fits);
    CHECK(emptyResult.overflow == 0.0);

    auto invalid = baseInput(10, 0.0);
    const auto invalidResult = kdockw::computeAdaptiveDockSizing(invalid);
    CHECK(invalidResult.iconSize == kdockw::kMinimumAdaptiveIconSize);
    CHECK_FALSE(invalidResult.fits);
    CHECK(invalidResult.overflow > 0.0);
}
