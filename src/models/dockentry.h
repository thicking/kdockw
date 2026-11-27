// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#pragma once

#include <QList>
#include <QStringList>
#include <QUrl>

namespace kdockw
{

enum class DockEntryType {
    Task,
    FolderStack,
    BuiltInWidget,
};

enum class DockWidgetSlot {
    Start,
    Center,
    End,
};

/** A persistable item in the dock's pinned order. */
struct DockEntry {
    QString id;
    DockEntryType type = DockEntryType::Task;
    QUrl url;
    QString iconName;
    QUrl iconUrl;
    QString widgetKind;
    DockWidgetSlot slot = DockWidgetSlot::Center;
    int widgetSize = 0;
    bool widgetVisible = true;
    bool iconIsCustom = false;

    [[nodiscard]] static DockEntry task(const QUrl &url);
    [[nodiscard]] static DockEntry folderStack(const QUrl &url);
    [[nodiscard]] static DockEntry separator(DockWidgetSlot slot);
    [[nodiscard]] static DockEntry spacer(DockWidgetSlot slot, int size);
    [[nodiscard]] static DockEntry applicationLauncher(DockWidgetSlot slot);
    [[nodiscard]] static DockEntry mediaPlayer(DockWidgetSlot slot);
    [[nodiscard]] static DockEntry downloadsStack(DockWidgetSlot slot);
    [[nodiscard]] static DockEntry trash(DockWidgetSlot slot);
    [[nodiscard]] bool isValid() const;
    bool operator==(const DockEntry &) const = default;
};

/** Versioned serialization and v0.4.x launcher migration for pinned entries. */
class DockEntriesCodec
{
public:
    struct DecodeResult {
        QList<DockEntry> entries;
        bool validDocument = false;
    };

    [[nodiscard]] static QString encode(const QList<DockEntry> &entries);
    [[nodiscard]] static DecodeResult decode(const QString &serialized);
    [[nodiscard]] static QList<DockEntry> fromLegacyLaunchers(const QStringList &launchers);
};

} // namespace kdockw
