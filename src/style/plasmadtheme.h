// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#pragma once

#include <QObject>
#include <QString>

namespace kdockw
{

/**
 * Name of the active Plasma desktop theme.
 *
 * KSvg resolves themed images through its global ImageSet, which defaults to
 * the application-specific svgtheme directory. QML code points that ImageSet at
 * plasma/desktoptheme/ and this singleton supplies the selected theme name.
 * plasmarc is watched so a live Plasma theme change repaints the dock.
 */
class PlasmaDesktopTheme : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString themeName READ themeName NOTIFY themeNameChanged)

public:
    explicit PlasmaDesktopTheme(QObject *parent = nullptr);

    [[nodiscard]] QString themeName() const;

Q_SIGNALS:
    void themeNameChanged();

private:
    void reload();

    QString m_themeName;
};

} // namespace kdockw
