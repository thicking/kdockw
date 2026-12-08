// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#include "backgroundstyle.h"

#include "kdockw.h"

#include <KColorScheme>
#include <KConfig>
#include <KConfigGroup>
#include <KSharedConfig>
#include <KWindowEffects>

#include <QPainterPath>
#include <QStandardPaths>

#include <utility>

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

QColor plasmaPanelBackgroundColor()
{
    // Match KSvg's ImageSet color source for the panel artwork: the active
    // Plasma desktop theme's own colors file, Window color set, Normal
    // background. The application palette is unrelated to the Plasma theme.
    auto plasmaConfig = KSharedConfig::openConfig(QStringLiteral("plasmarc"));
    plasmaConfig->reparseConfiguration();
    const KConfigGroup themeGroup(plasmaConfig, QStringLiteral("Theme"));
    QString themeName = themeGroup.readEntry("name", QStringLiteral("default"));
    if (themeName.isEmpty()) {
        themeName = QStringLiteral("default");
    }

    QStringList candidates{themeName};
    if (themeName != QStringLiteral("default")) {
        candidates.append(QStringLiteral("default"));
    }

    for (const QString &candidate : std::as_const(candidates)) {
        const QString colorsPath = QStandardPaths::locate(
            QStandardPaths::GenericDataLocation,
            QStringLiteral("plasma/desktoptheme/%1/colors").arg(candidate));
        if (colorsPath.isEmpty()) {
            continue;
        }
        const auto colorsConfig = KSharedConfig::openConfig(colorsPath, KConfig::SimpleConfig);
        const KColorScheme scheme(QPalette::Active, KColorScheme::Window, colorsConfig);
        const QColor color = scheme.background(KColorScheme::NormalBackground).color();
        if (color.isValid()) {
            return color;
        }
    }

    const KColorScheme fallback(QPalette::Active, KColorScheme::Window);
    return fallback.background(KColorScheme::NormalBackground).color();
}

QColor computeBackgroundColor(BackgroundStyleType type,
                              const QString &tintColorHex,
                              const QString &acrylicTintColorHex,
                              qreal opacity,
                              bool useAccentColor,
                              bool useSystemColor,
                              bool acrylicUseCustomColor,
                              const QColor &panelInheritColor)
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
        // The dock paints the Plasma panel artwork. Resolve the same theme
        // color source KSvg uses for that artwork instead of the application
        // Header palette, which can come from an unrelated color scheme.
        color = panelInheritColor.isValid() ? panelInheritColor : plasmaPanelBackgroundColor();
        break;
    }

    case BackgroundStyleType::Acrylic: {
        if (useAccentColor) {
            color = accentColor();
        } else if (acrylicUseCustomColor) {
            color = QColor::fromString(acrylicTintColorHex);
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

QColor resolvedBackgroundColor(const KDockWSettings &settings, const QColor &panelInheritColor)
{
    return computeBackgroundColor(static_cast<BackgroundStyleType>(settings.backgroundStyle()),
                                  settings.tintColor(),
                                  settings.acrylicTintColor(),
                                  settings.backgroundOpacity(),
                                  settings.useAccentColor(),
                                  settings.useSystemColor(),
                                  settings.acrylicUseCustomColor(),
                                  panelInheritColor);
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
