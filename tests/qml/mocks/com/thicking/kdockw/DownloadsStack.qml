// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

// Mock of the DownloadsStack C++ singleton. Tests append rows with the same
// roles as the production model; the real filesystem watcher and KIO preview
// provider are exercised by C++ unit tests instead.
pragma Singleton
import QtQuick

ListModel {
    id: root

    signal downloadCompleted(string fileName)
    signal openItemRequested(int row)
    signal openContainingFolderRequested(int row)
    signal openDownloadsFolderRequested()

    property string directoryPath: "/tmp/Downloads"
    property bool directoryExists: true
    property bool loading: false
    property bool activeDownload: false
    property int activeDownloadCount: 0
    property bool progressKnown: false
    property real progress: 0
    property string progressSource: ""
    property string errorMessage: ""
    property bool truncated: false
    property int sortMode: 0
    property var stackItems: []
    property var calls: []

    onCountChanged: refreshStackItems()

    function itemData(row) {
        if (row < 0 || row >= count) return ({})
        return Object.assign({}, get(row))
    }

    function appendItem(data) {
        append(Object.assign({
            display: "file",
            name: "file",
            fileUrl: "file:///tmp/Downloads/file",
            iconName: "application-octet-stream",
            isDirectory: false,
            isImage: false,
            mimeType: "application/octet-stream",
            modifiedTime: new Date(),
            addedTime: new Date(),
            addedTimeReliable: true,
            size: 1,
            thumbnailUrl: ""
        }, data || {}))
        refreshStackItems()
    }

    function resetItems() {
        clear()
        refreshStackItems()
    }

    function refreshStackItems() {
        const result = []
        for (let i = 0; i < Math.min(3, count); ++i)
            result.push(itemData(i))
        stackItems = result
    }

    function refresh() {
        calls = calls.concat([{ name: "refresh" }])
    }

    function openItem(row) {
        calls = calls.concat([{ name: "openItem", row: row }])
        openItemRequested(row)
        return true
    }

    function openContainingFolder(row) {
        calls = calls.concat([{ name: "openContainingFolder", row: row }])
        openContainingFolderRequested(row)
        return true
    }

    function openDownloadsFolder() {
        calls = calls.concat([{ name: "openDownloadsFolder" }])
        openDownloadsFolderRequested()
        return true
    }

    function clearError() {
        errorMessage = ""
    }

    function callsTo(name) {
        return calls.filter(call => call.name === name)
    }

    function reset() {
        resetItems()
        directoryPath = "/tmp/Downloads"
        directoryExists = true
        loading = false
        activeDownload = false
        activeDownloadCount = 0
        progressKnown = false
        progress = 0
        progressSource = ""
        errorMessage = ""
        truncated = false
        sortMode = 0
        calls = []
    }
}
