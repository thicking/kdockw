// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#include "launchenvironment.h"

#include "config/applicationconfig.h"

#include <QDebug>
#include <QFile>
#include <QHash>
#include <QProcessEnvironment>
#include <QSet>
#include <QStringList>

#include <optional>

namespace kdockw
{
namespace
{

const QStringList &managedKeys()
{
    static const QStringList keys = {
        QStringLiteral("XDG_CONFIG_HOME"),
        QStringLiteral("XDG_CONFIG_DIRS"),
        QStringLiteral("XDG_DATA_HOME"),
        QStringLiteral("XDG_DATA_DIRS"),
        QStringLiteral("XDG_CACHE_HOME"),
        QStringLiteral("XDG_STATE_HOME"),
        QStringLiteral("XDG_RUNTIME_DIR"),
        QStringLiteral("QT_LOGGING_RULES"),
        QStringLiteral("QT_QUICK_CONTROLS_STYLE"),
        QStringLiteral("QT_MESSAGE_PATTERN"),
        QStringLiteral("WAYLAND_DEBUG"),
        QStringLiteral("LD_PRELOAD"),
    };
    return keys;
}

struct LaunchEnvironmentState {
    bool initialized = false;
    bool diagnostic = false;
    int guardDepth = 0;
    QHash<QString, std::optional<QString>> production;
    QHash<QString, std::optional<QString>> saved;
};

LaunchEnvironmentState &state()
{
    static LaunchEnvironmentState value;
    return value;
}

bool isDiagnosticPath(const QString &value)
{
    return value.contains(QLatin1String("/diagnostics/"))
        || (value.contains(QLatin1String("/build/")) && value.contains(QLatin1String("diagnostic")));
}

std::optional<QString> currentValue(const QString &name)
{
    if (!qEnvironmentVariableIsSet(name.toUtf8().constData())) {
        return std::nullopt;
    }
    return qEnvironmentVariable(name.toUtf8().constData());
}

void setValue(const QString &name, const std::optional<QString> &value)
{
    if (value) {
        qputenv(name.toUtf8().constData(), value->toUtf8());
    } else {
        qunsetenv(name.toUtf8().constData());
    }
}

void readProductionFile(const QString &path)
{
    auto &current = state();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "LaunchEnvironment: cannot read production environment file" << path;
        return;
    }
    QSet<QString> managed;
    for (const QString &key : managedKeys()) {
        managed.insert(key);
    }
    while (!file.atEnd()) {
        const QByteArray raw = file.readLine().trimmed();
        if (raw.isEmpty() || raw.startsWith('#')) {
            continue;
        }
        const QString line = QString::fromUtf8(raw);
        if (line.startsWith(QLatin1String("unset:"))) {
            const QString name = line.mid(6);
            if (managed.contains(name)) {
                current.production.insert(name, std::nullopt);
            }
            continue;
        }
        const qsizetype separator = line.indexOf(QLatin1Char('='));
        if (separator <= 0) {
            continue;
        }
        const QString name = line.left(separator);
        if (managed.contains(name)) {
            current.production.insert(name, line.mid(separator + 1));
        }
    }
}

void fillFallbackProductionValues()
{
    auto &current = state();
    for (const QString &name : managedKeys()) {
        if (current.production.contains(name)) {
            continue;
        }
        const auto value = currentValue(name);
        if (!value) {
            current.production.insert(name, std::nullopt);
            continue;
        }
        if (name == QLatin1String("XDG_RUNTIME_DIR")) {
            // Never alter the session runtime directory.
            current.production.insert(name, value);
        } else if ((name.startsWith(QLatin1String("XDG_")) && !isDiagnosticPath(*value))
                   || name == QLatin1String("XDG_DATA_DIRS")) {
            current.production.insert(name, value);
        } else {
            current.production.insert(name, std::nullopt);
        }
    }
}

void removeDiagnosticProcessVariables()
{
    const QStringList currentKeys = QProcessEnvironment::systemEnvironment().keys();
    for (const QString &key : currentKeys) {
        if (key.startsWith(QLatin1String("KDOCKW_"))) {
            qunsetenv(key.toUtf8().constData());
        }
    }
}

void applyProductionValues()
{
    auto &current = state();
    for (auto it = current.production.cbegin(); it != current.production.cend(); ++it) {
        setValue(it.key(), it.value());
    }
    removeDiagnosticProcessVariables();
}

} // namespace

void LaunchEnvironment::initialize()
{
    auto &current = state();
    if (current.initialized) {
        return;
    }
    current.initialized = true;
    if (diagnosticConfigPath().isEmpty()) {
        return;
    }
    current.diagnostic = true;
    const QString path = diagnosticProductionEnvironmentPath();
    if (!path.isEmpty()) {
        readProductionFile(path);
    }
    if (current.production.isEmpty()) {
        qWarning() << "LaunchEnvironment: production environment file is missing; using safe fallbacks";
    }
    fillFallbackProductionValues();
}

QProcessEnvironment LaunchEnvironment::forApplication()
{
    initialize();
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    const auto &current = state();
    if (!current.diagnostic) {
        return environment;
    }
    for (auto it = current.production.cbegin(); it != current.production.cend(); ++it) {
        if (it.value()) {
            environment.insert(it.key(), *it.value());
        } else {
            environment.remove(it.key());
        }
    }
    for (const QString &key : environment.keys()) {
        if (key.startsWith(QLatin1String("KDOCKW_"))) {
            environment.remove(key);
        }
    }
    return environment;
}

LaunchEnvironment::ScopedProduction::ScopedProduction()
{
    initialize();
    auto &current = state();
    if (!current.diagnostic) {
        return;
    }
    m_active = true;
    if (current.guardDepth++ != 0) {
        return;
    }
    const QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (const QString &key : environment.keys()) {
        if (managedKeys().contains(key) || key.startsWith(QLatin1String("KDOCKW_"))) {
            current.saved.insert(key, environment.value(key));
        }
    }
    applyProductionValues();
}

LaunchEnvironment::ScopedProduction::~ScopedProduction()
{
    if (!m_active) {
        return;
    }
    auto &current = state();
    if (--current.guardDepth != 0) {
        return;
    }
    for (auto it = current.saved.cbegin(); it != current.saved.cend(); ++it) {
        setValue(it.key(), it.value());
    }
    current.saved.clear();
}

} // namespace kdockw
