// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace kdockw
{

/// Lowest effective icon size used by adaptive dock sizing. The settings
/// already expose 24 logical pixels as the smallest manually selectable icon
/// size; keeping the automatic floor at the same value avoids introducing a
/// second, lower usability limit. Below this size badges, running indicators
/// and window-preview anchors become too small to remain practical.
inline constexpr double kMinimumAdaptiveIconSize = 24.0;

/// One dock row measured along the primary axis.
struct DockSizingItem {
    /// Primary-axis extent when this row does not follow the icon size.
    double fixedExtent = 0.0;
    /// True for task icons, Folder Stacks, the Launcher icon, compact media,
    /// and automatic separators. False for fixed spacers, sized separators,
    /// and the expanded/controls media widget extents.
    bool scalesWithIcon = false;
};

struct DockSizingInput {
    /// Logical output length along the dock's primary axis.
    double availableLength = 0.0;
    /// User-configured icon size. Never modified by this calculation.
    double configuredIconSize = 0.0;
    /// User-configured gap between rows. Scaled proportionally with the icon.
    double configuredSpacing = 0.0;
    /// Hard lower bound for the effective icon size.
    double minimumIconSize = kMinimumAdaptiveIconSize;
    /// Content padding on the primary axis. These remain fixed so the dock's
    /// visual insets do not change while icons adapt.
    double leadingPadding = 0.0;
    double trailingPadding = 0.0;
    /// True when a pinned/running separator gap is present.
    bool hasBoundary = false;
    /// Separator line thickness in logical pixels (normally 1 px).
    double boundaryThickness = 1.0;
    /// Maximum parabolic/in-place magnification factor.
    double maxZoomFactor = 1.0;
    std::vector<DockSizingItem> items;
};

struct DockSizingResult {
    /// Effective icon size. Equal to configuredIconSize when the dock fits.
    double iconSize = 0.0;
    /// Effective spacing, proportional to iconSize.
    double spacing = 0.0;
    /// Rest content length without the magnification reserve.
    double contentLength = 0.0;
    /// Available content length after primary-axis padding.
    double availableContentLength = 0.0;
    /// Additional length reserved for a magnified edge icon.
    double magnificationReserve = 0.0;
    /// Length still exceeding the available content length at iconSize.
    double overflow = 0.0;
    /// iconSize / configuredIconSize.
    double scale = 1.0;
    bool adapted = false;
    bool fits = true;
};

namespace detail
{

inline double adaptiveSpacing(const DockSizingInput &input, double iconSize)
{
    if (input.configuredIconSize <= 0.0) {
        return 0.0;
    }
    return std::max(0.0, input.configuredSpacing * iconSize / input.configuredIconSize);
}

inline double adaptiveContentLength(const DockSizingInput &input, double iconSize)
{
    double length = 0.0;
    for (const DockSizingItem &item : input.items) {
        length += item.scalesWithIcon ? iconSize : std::max(0.0, item.fixedExtent);
    }
    if (!input.items.empty()) {
        length += adaptiveSpacing(input, iconSize) * static_cast<double>(input.items.size() - 1);
    }
    if (input.hasBoundary) {
        length += adaptiveSpacing(input, iconSize) + std::max(0.0, input.boundaryThickness);
    }
    return length;
}

inline double adaptiveRequiredLength(const DockSizingInput &input, double iconSize)
{
    const double content = adaptiveContentLength(input, iconSize);
    const double reserve = input.items.empty()
        ? 0.0
        : iconSize * std::max(0.0, input.maxZoomFactor - 1.0);
    return content + reserve;
}

} // namespace detail

/// Choose the largest effective icon size that keeps the rest layout plus one
/// icon's maximum magnification growth inside the output's primary length.
///
/// The configured icon size is the upper bound and is returned unchanged when
/// it already fits. When it does not fit, icon size and spacing are reduced
/// proportionally until the layout fits or the minimum icon size is reached.
/// Fixed-width rows (spacers, sized separators, expanded media) keep their
/// configured extent. User configuration is never modified.
[[nodiscard]] inline DockSizingResult computeAdaptiveDockSizing(const DockSizingInput &input)
{
    DockSizingResult result;
    const double configured = input.configuredIconSize;
    if (!(configured > 0.0) || !std::isfinite(configured)) {
        return result;
    }

    const double available = std::isfinite(input.availableLength)
        ? std::max(0.0, input.availableLength)
        : 0.0;
    const double leading = std::isfinite(input.leadingPadding) ? std::max(0.0, input.leadingPadding) : 0.0;
    const double trailing = std::isfinite(input.trailingPadding) ? std::max(0.0, input.trailingPadding) : 0.0;
    result.availableContentLength = std::max(0.0, available - leading - trailing);

    const double minimum = std::clamp(input.minimumIconSize, 0.0, configured);
    const auto required = [&input](double iconSize) {
        return detail::adaptiveRequiredLength(input, iconSize);
    };

    double iconSize = configured;
    const double requiredAtConfigured = required(configured);
    if (requiredAtConfigured > result.availableContentLength + 1e-9) {
        iconSize = minimum;
        if (required(minimum) <= result.availableContentLength + 1e-9) {
            double low = minimum;
            double high = configured;
            // A fixed number of bisection steps gives sub-pixel precision and
            // cannot oscillate with continuously changing screen geometry.
            for (int step = 0; step < 48; ++step) {
                const double mid = (low + high) * 0.5;
                if (required(mid) <= result.availableContentLength + 1e-9) {
                    low = mid;
                } else {
                    high = mid;
                }
            }
            iconSize = low;
        }
    }

    result.iconSize = iconSize;
    result.spacing = detail::adaptiveSpacing(input, iconSize);
    result.contentLength = detail::adaptiveContentLength(input, iconSize);
    result.magnificationReserve = input.items.empty()
        ? 0.0
        : iconSize * std::max(0.0, input.maxZoomFactor - 1.0);
    const double requiredFinal = result.contentLength + result.magnificationReserve;
    result.overflow = std::max(0.0, requiredFinal - result.availableContentLength);
    result.scale = iconSize / configured;
    result.adapted = iconSize < configured - 1e-9;
    result.fits = result.overflow <= 1e-6;
    return result;
}

} // namespace kdockw
