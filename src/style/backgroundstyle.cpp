// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#include "backgroundstyle.h"

#include <KColorScheme>
#include <KWindowEffects>

#include <QPainterPath>

namespace kdockw
{

QRegion panelBackgroundRegion(BackgroundStyleType type, const QRect &panel, int cornerRadius, const QRegion &themeMask)
{
    if (panel.isEmpty()) {
        return {};
    }

    const QRect maskBounds = themeMask.boundingRect();
    if (type == BackgroundStyleType::PanelInherit && !themeMask.isEmpty() && qAbs(maskBounds.width() - panel.width()) <= 1
        && qAbs(maskBounds.height() - panel.height()) <= 1) {
        return themeMask.translated(panel.topLeft());
    }

    if (cornerRadius > 0) {
        QPainterPath path;
        path.addRoundedRect(QRectF(panel), cornerRadius, cornerRadius);
        return QRegion(path.toFillPolygon().toPolygon());
    }
    return QRegion(panel);
}

BackgroundEffectPlan backgroundEffectPlan(BackgroundStyleType type, const QRegion &region)
{
    return {
        .blurEnabled = type == BackgroundStyleType::PanelInherit || type == BackgroundStyleType::Acrylic,
        .contrastEnabled = type == BackgroundStyleType::PanelInherit,
        .region = region,
    };
}

BackgroundEffectTransition backgroundEffectTransition(const BackgroundEffectPlan &plan, const BackgroundEffectPlan &previousPlan)
{
    return {
        .setBlurRegion = plan.blurEnabled,
        .disableBlur = !plan.blurEnabled && previousPlan.blurEnabled,
        .setContrastRegion = plan.contrastEnabled,
        .disableContrast = !plan.contrastEnabled && previousPlan.contrastEnabled,
    };
}

void applyBackgroundToWindow(QWindow *window, const BackgroundEffectPlan &plan, const BackgroundEffectPlan &previousPlan)
{
    if (!window) {
        return;
    }

    const BackgroundEffectTransition transition = backgroundEffectTransition(plan, previousPlan);
    if (transition.setBlurRegion && KWindowEffects::isEffectAvailable(KWindowEffects::BlurBehind)) {
        // KWindowEffects replaces the previous region when called enabled=true.
        // Keep blur active while zoom changes the panel bounds; toggling it off
        // first creates a visible unblurred frame on every geometry update.
        KWindowEffects::enableBlurBehind(window, true, plan.region);
    } else if (transition.disableBlur) {
        KWindowEffects::enableBlurBehind(window, false);
    }

    if (transition.setContrastRegion && KWindowEffects::isEffectAvailable(KWindowEffects::BackgroundContrast)) {
        KWindowEffects::enableBackgroundContrast(window, true, 1.0, 1.0, 1.0, plan.region);
    } else if (transition.disableContrast) {
        KWindowEffects::enableBackgroundContrast(window, false);
    }
}

void removeBackgroundFromWindow(QWindow *window)
{
    if (!window) {
        return;
    }

    KWindowEffects::enableBlurBehind(window, false);
    KWindowEffects::enableBackgroundContrast(window, false);
}

QColor computeBackgroundColor(BackgroundStyleType type,
                              const QString &tintColorHex,
                              qreal opacity,
                              bool useAccentColor,
                              bool useSystemColor,
                              bool acrylicUseCustomColor)
{
    if (type == BackgroundStyleType::Transparent) {
        return Qt::transparent;
    }

    const auto headerColor = [] {
        KColorScheme scheme(QPalette::Normal, KColorScheme::Header);
        return scheme.background(KColorScheme::NormalBackground).color();
    };
    const auto accentColor = [] {
        KColorScheme scheme(QPalette::Normal, KColorScheme::Selection);
        return scheme.background(KColorScheme::NormalBackground).color();
    };

    QColor color;

    switch (type) {
    case BackgroundStyleType::PanelInherit: {
        // The dock paints the Plasma panel artwork. A stale UseAccentColor
        // value from another style must not leak the Selection color into
        // popups that share DockView.backgroundColor.
        color = headerColor();
        break;
    }

    case BackgroundStyleType::Acrylic: {
        if (useAccentColor) {
            color = accentColor();
        } else if (acrylicUseCustomColor) {
            color = QColor::fromString(tintColorHex);
        }
        if (!color.isValid()) {
            color = headerColor();
        }
        break;
    }

    case BackgroundStyleType::Tinted: {
        if (useSystemColor) {
            color = useAccentColor ? accentColor() : headerColor();
        } else {
            color = QColor::fromString(tintColorHex);
            if (!color.isValid()) {
                color = headerColor();
            }
        }
        break;
    }

    default:
        break;
    }

    color.setAlphaF(static_cast<float>(opacity));
    return color;
}

bool styleUsesBlur(BackgroundStyleType type)
{
    return type == BackgroundStyleType::PanelInherit || type == BackgroundStyleType::Acrylic;
}

bool isStyleAvailable(BackgroundStyleType /* type */)
{
    return true;
}

} // namespace kdockw
