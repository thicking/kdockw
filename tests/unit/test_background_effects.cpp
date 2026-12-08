// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#include "style/backgroundstyle.h"

#include <KColorScheme>

#include <cmath>

#include <catch2/catch_test_macros.hpp>

using kdockw::BackgroundStyleType;

TEST_CASE("Panel Inherit uses the theme panel mask for compositor effects", "[background][effects][panel-inherit]")
{
    QRegion themeMask;
    themeMask += QRect(0, 0, 100, 4);
    themeMask += QRect(0, 4, 96, 12);
    themeMask += QRect(0, 16, 100, 4);

    const QRect panel(200, 100, 100, 20);
    const QRegion inherited = kdockw::panelBackgroundRegion(BackgroundStyleType::PanelInherit, panel, 17, themeMask);
    CHECK(inherited == themeMask.translated(panel.topLeft()));
    CHECK(inherited.rectCount() == 3);

    const QRegion staleMask = kdockw::panelBackgroundRegion(BackgroundStyleType::PanelInherit, QRect(200, 100, 120, 20), 17, themeMask);
    CHECK(staleMask != themeMask.translated(QPoint(200, 100)));
    CHECK(staleMask.boundingRect() == QRect(200, 100, 120, 20));

    const QRegion acrylic = kdockw::panelBackgroundRegion(BackgroundStyleType::Acrylic, panel, 0, themeMask);
    CHECK(acrylic == QRegion(panel));

    CHECK(kdockw::panelBackgroundRegion(BackgroundStyleType::PanelInherit, QRect(), 17, themeMask).isEmpty());
}

TEST_CASE("Background effect plans match each visual style", "[background][effects]")
{
    const QRegion region(QRect(200, 1020, 1509, 56));

    const auto panel = kdockw::backgroundEffectPlan(BackgroundStyleType::PanelInherit, region);
    CHECK(panel.blurEnabled);
    CHECK(panel.contrastEnabled);
    CHECK(panel.region == region);

    const auto acrylic = kdockw::backgroundEffectPlan(BackgroundStyleType::Acrylic, region);
    CHECK(acrylic.blurEnabled);
    CHECK_FALSE(acrylic.contrastEnabled);
    CHECK(acrylic.region == region);

    for (const auto type : {BackgroundStyleType::Transparent, BackgroundStyleType::Tinted}) {
        const auto direct = kdockw::backgroundEffectPlan(type, region);
        CHECK_FALSE(direct.blurEnabled);
        CHECK_FALSE(direct.contrastEnabled);
    }
}

TEST_CASE("Zoom geometry replaces effect regions without disabling blur", "[background][effects][zoom]")
{
    const QRegion before(QRect(204, 1020, 1509, 56));
    const QRegion during(QRect(200, 1020, 1520, 56));
    const auto previous = kdockw::backgroundEffectPlan(BackgroundStyleType::PanelInherit, before);
    const auto current = kdockw::backgroundEffectPlan(BackgroundStyleType::PanelInherit, during);
    const auto transition = kdockw::backgroundEffectTransition(current, previous);

    CHECK(current.region == during);
    CHECK(transition.setBlurRegion);
    CHECK_FALSE(transition.disableBlur);
    CHECK(transition.setContrastRegion);
    CHECK_FALSE(transition.disableContrast);
}

TEST_CASE("Background style changes disable only effects no longer used", "[background][effects]")
{
    const QRegion region(QRect(200, 1020, 1520, 56));
    const auto panel = kdockw::backgroundEffectPlan(BackgroundStyleType::PanelInherit, region);
    const auto acrylic = kdockw::backgroundEffectPlan(BackgroundStyleType::Acrylic, region);
    const auto tinted = kdockw::backgroundEffectPlan(BackgroundStyleType::Tinted, region);

    const auto toAcrylic = kdockw::backgroundEffectTransition(acrylic, panel);
    CHECK(toAcrylic.setBlurRegion);
    CHECK_FALSE(toAcrylic.disableBlur);
    CHECK_FALSE(toAcrylic.setContrastRegion);
    CHECK(toAcrylic.disableContrast);

    const auto toTinted = kdockw::backgroundEffectTransition(tinted, acrylic);
    CHECK_FALSE(toTinted.setBlurRegion);
    CHECK(toTinted.disableBlur);
    CHECK_FALSE(toTinted.disableContrast);
}

TEST_CASE("Resolved popup colors follow the selected style without leaking accent", "[background][effects][popup]")
{
    const QColor header = KColorScheme(QPalette::Normal, KColorScheme::Header)
                              .background(KColorScheme::NormalBackground)
                              .color();
    const QColor accent = KColorScheme(QPalette::Normal, KColorScheme::Selection)
                              .background(KColorScheme::NormalBackground)
                              .color();

    const QColor panelInherit = kdockw::computeBackgroundColor(
        BackgroundStyleType::PanelInherit, QStringLiteral("#123456"), 0.5, true, false, true);
    CHECK(panelInherit.rgb() == header.rgb());
    CHECK(std::abs(panelInherit.alphaF() - 0.5) < 0.01);

    const QColor acrylicAccent = kdockw::computeBackgroundColor(
        BackgroundStyleType::Acrylic, QStringLiteral("#123456"), 0.5, true, false, true);
    CHECK(acrylicAccent.rgb() == accent.rgb());

    const QColor acrylicHeader = kdockw::computeBackgroundColor(
        BackgroundStyleType::Acrylic, QStringLiteral("#123456"), 0.5, false, false, false);
    CHECK(acrylicHeader.rgb() == header.rgb());

    const QColor acrylicCustom = kdockw::computeBackgroundColor(
        BackgroundStyleType::Acrylic, QStringLiteral("#123456"), 0.5, false, false, true);
    CHECK(acrylicCustom.rgb() == QColor(QStringLiteral("#123456")).rgb());
    CHECK(std::abs(acrylicCustom.alphaF() - 0.5) < 0.01);

    const QColor transparent = kdockw::computeBackgroundColor(
        BackgroundStyleType::Transparent, QStringLiteral("#123456"), 0.5);
    CHECK(transparent.alpha() == 0);
}
