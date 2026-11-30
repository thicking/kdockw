// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#include "plasmadtheme.h"

#include <KConfigGroup>
#include <KDirWatch>
#include <KSharedConfig>

#include <QStandardPaths>

namespace kdockw
{

namespace
{
QString plasmaConfigPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/plasmarc");
}
} // namespace

PlasmaDesktopTheme::PlasmaDesktopTheme(QObject *parent)
    : QObject(parent)
    , m_themeName(QStringLiteral("default"))
{
    reload();

    // plasmarc may not exist yet on a fresh profile. KDirWatch keeps watching
    // the directory and reports when the file appears.
    KDirWatch::self()->addFile(plasmaConfigPath());
    connect(KDirWatch::self(), &KDirWatch::dirty, this, &PlasmaDesktopTheme::reload);
    connect(KDirWatch::self(), &KDirWatch::created, this, &PlasmaDesktopTheme::reload);
}

QString PlasmaDesktopTheme::themeName() const
{
    return m_themeName;
}

void PlasmaDesktopTheme::reload()
{
    auto config = KSharedConfig::openConfig(QStringLiteral("plasmarc"));
    config->reparseConfiguration();

    const KConfigGroup themeGroup(config, QStringLiteral("Theme"));
    QString themeName = themeGroup.readEntry("name", QStringLiteral("default"));
    if (themeName.isEmpty()) {
        themeName = QStringLiteral("default");
    }
    if (themeName == m_themeName) {
        return;
    }

    m_themeName = themeName;
    Q_EMIT themeNameChanged();
}

} // namespace kdockw
