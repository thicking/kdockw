// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

// BackgroundOpacity range of the generated KDockWSettings (kdockw.kcfg).
//
// The Panel Style page opacity slider offers 0% to 100%. Every value it can
// produce, including 0% (fully transparent background, no blur), must be stored
// as chosen and survive a restart instead of being clamped by KConfigXT.

#include "kdockw.h"
#include "style/backgroundstyle.h"

#include <catch2/catch_test_macros.hpp>

#include <KConfig>
#include <KConfigGroup>

#include <QTemporaryDir>
#include <QString>

#include <cmath>

namespace
{

// Isolates kdockwrc in a throwaway XDG_CONFIG_HOME for the test's lifetime.
struct ScratchConfig {
    QTemporaryDir dir;
    QByteArray previous;

    ScratchConfig()
    {
        REQUIRE(dir.isValid());
        previous = qgetenv("XDG_CONFIG_HOME");
        qputenv("XDG_CONFIG_HOME", dir.path().toLocal8Bit());
    }

    ~ScratchConfig()
    {
        if (previous.isNull()) {
            qunsetenv("XDG_CONFIG_HOME");
        } else {
            qputenv("XDG_CONFIG_HOME", previous);
        }
    }

    [[nodiscard]] QString kdockwrc() const
    {
        return dir.filePath(QStringLiteral("kdockwrc"));
    }
};

// Sets the opacity the way the settings slider does (property write), saves,
// and returns what a freshly started KDockW loads.
double storeAndReload(double opacity)
{
    {
        KDockWSettings settings;
        settings.load();
        settings.setBackgroundOpacity(opacity);
        settings.save();
    }
    KDockWSettings restarted;
    restarted.load();
    return restarted.backgroundOpacity();
}

} // namespace

TEST_CASE("BackgroundOpacity keeps every value the settings slider offers", "[settings][background-opacity]")
{
    ScratchConfig config;

    SECTION("0% is stored and survives a restart")
    {
        CHECK(storeAndReload(0.0) == 0.0);

        const KConfig onDisk(config.kdockwrc(), KConfig::SimpleConfig);
        CHECK(onDisk.group(QStringLiteral("General")).readEntry("BackgroundOpacity", -1.0) == 0.0);
    }

    SECTION("intermediate and full opacity are unchanged")
    {
        CHECK(storeAndReload(0.05) == 0.05);
        CHECK(storeAndReload(0.35) == 0.35);
        CHECK(storeAndReload(1.0) == 1.0);
    }

    SECTION("out-of-range values are clamped to [0, 1]")
    {
        CHECK(storeAndReload(-0.2) == 0.0);
        CHECK(storeAndReload(1.5) == 1.0);
    }
}

TEST_CASE("Popup and Acrylic appearance settings keep compatible defaults", "[settings][background-appearance]")
{
    ScratchConfig config;

    SECTION("new settings have non-destructive defaults")
    {
        KDockWSettings settings;
        settings.load();
        CHECK_FALSE(settings.acrylicUseCustomColor());
        CHECK(settings.acrylicTintColor() == QStringLiteral("#4b4144"));
        CHECK(settings.popupBackgroundOpacity() == 0.72);
        CHECK(settings.popupBlurEnabled());
    }

    SECTION("values survive a restart")
    {
        {
            KDockWSettings settings;
            settings.load();
            settings.setAcrylicUseCustomColor(true);
            settings.setAcrylicTintColor(QStringLiteral("#123456"));
            settings.setPopupBackgroundOpacity(0.55);
            settings.setPopupBlurEnabled(false);
            settings.save();
        }
        KDockWSettings restarted;
        restarted.load();
        CHECK(restarted.acrylicUseCustomColor());
        CHECK(restarted.acrylicTintColor() == QStringLiteral("#123456"));
        CHECK(restarted.popupBackgroundOpacity() == 0.55);
        CHECK_FALSE(restarted.popupBlurEnabled());
    }

    SECTION("an older config keeps its existing background settings")
    {
        {
            KConfig oldConfig(config.kdockwrc(), KConfig::SimpleConfig);
            KConfigGroup general = oldConfig.group(QStringLiteral("General"));
            general.writeEntry("BackgroundStyle", 3);
            general.writeEntry("BackgroundOpacity", 0.8);
            general.writeEntry("UseAccentColor", true);
            general.sync();
        }
        KDockWSettings settings;
        settings.load();
        CHECK(settings.backgroundStyle() == 3);
        CHECK(settings.backgroundOpacity() == 0.8);
        CHECK(settings.useAccentColor());
        CHECK_FALSE(settings.acrylicUseCustomColor());
    }

    SECTION("resolved Acrylic color follows AcrylicTintColor, not Tinted TintColor")
    {
        KDockWSettings settings;
        settings.load();
        settings.setBackgroundStyle(3);
        settings.setBackgroundOpacity(0.6);
        settings.setUseAccentColor(false);
        settings.setUseSystemColor(false);
        settings.setTintColor(QStringLiteral("#112233"));
        settings.setAcrylicUseCustomColor(true);
        settings.setAcrylicTintColor(QStringLiteral("#abcdef"));

        const QColor resolved = kdockw::resolvedBackgroundColor(settings);
        CHECK(resolved.rgb() == QColor(QStringLiteral("#abcdef")).rgb());
        CHECK(resolved.rgb() != QColor(QStringLiteral("#112233")).rgb());
        CHECK(std::abs(resolved.alphaF() - 0.6) < 0.01);
    }
}
