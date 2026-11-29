// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Gutter

Kirigami.ScrollablePage {
    id: page

    signal openFileRequested()
    signal openBookRequested(url url)

    title: i18nc("@title", "Library")
    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.ToolBar

    actions: [
        Kirigami.Action {
            icon.name: "document-open"
            text: i18nc("@action:intoolbar", "Open File…")
            tooltip: i18nc("@info:tooltip", "Open a comic that isn't in your library (Ctrl+O)")
            onTriggered: page.openFileRequested()
        },
        Kirigami.Action {
            icon.name: "folder-new"
            text: i18nc("@action:intoolbar", "Add Folder…")
            tooltip: i18nc("@info:tooltip", "Add a folder of comics to the library")
            onTriggered: folderDialog.open()
        },
        Kirigami.Action {
            icon.name: "folder-open"
            text: i18nc("@action:intoolbar", "Library Folders…")
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: foldersDialog.open()
        },
        Kirigami.Action {
            icon.name: "view-refresh"
            text: i18nc("@action:intoolbar", "Rescan")
            tooltip: i18nc("@info:tooltip", "Look for new, changed and removed books (F5)")
            displayHint: Kirigami.DisplayHint.AlwaysHide
            enabled: !Library.scanning && Library.folders.length > 0
            onTriggered: Library.rescan()
        }
    ]

    // Only while the library is the page on screen.
    Shortcut { sequence: StandardKey.Open; enabled: page.isCurrentPage; onActivated: page.openFileRequested() }
    Shortcut { sequences: [StandardKey.Refresh]; enabled: page.isCurrentPage; onActivated: Library.rescan() }

    // Shows why a book couldn't be opened.
    function showError(message) {
        errorMessage.text = message
        errorMessage.visible = true
    }

    header: ColumnLayout {
        spacing: 0

        Kirigami.InlineMessage {
            id: errorMessage
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            type: Kirigami.MessageType.Error
            showCloseButton: true
            visible: false
        }

        QQC2.ToolBar {
            Layout.fillWidth: true
            visible: Library.count > 0
            contentItem: RowLayout {
                spacing: Kirigami.Units.smallSpacing

                Kirigami.SearchField {
                    id: searchField
                    Layout.fillWidth: true
                    placeholderText: i18nc("@info:placeholder", "Search titles, series and writers…")
                    onTextChanged: LibraryView.searchText = text
                    Keys.onDownPressed: grid.forceActiveFocus()
                }

                QQC2.ComboBox {
                    id: stateBox
                    Accessible.name: i18nc("@label:listbox", "Show")
                    textRole: "text"
                    valueRole: "value"
                    model: [
                        { text: i18nc("@item:inlistbox", "All books"), value: LibraryFilter.All },
                        { text: i18nc("@item:inlistbox", "Unread"), value: LibraryFilter.Unread },
                        { text: i18nc("@item:inlistbox", "In progress"), value: LibraryFilter.InProgress },
                        { text: i18nc("@item:inlistbox", "Read"), value: LibraryFilter.Read },
                    ]
                    Component.onCompleted: currentIndex = indexOfValue(LibraryView.state)
                    onActivated: LibraryView.state = currentValue
                }

                QQC2.ComboBox {
                    id: sortBox
                    Accessible.name: i18nc("@label:listbox", "Sort by")
                    textRole: "text"
                    valueRole: "value"
                    model: [
                        { text: i18nc("@item:inlistbox sort order", "Series"), value: LibraryFilter.BySeries },
                        { text: i18nc("@item:inlistbox sort order", "Title"), value: LibraryFilter.ByTitle },
                        { text: i18nc("@item:inlistbox sort order", "Recently read"), value: LibraryFilter.RecentlyRead },
                        { text: i18nc("@item:inlistbox sort order", "Recently added"), value: LibraryFilter.RecentlyAdded },
                    ]
                    Component.onCompleted: currentIndex = indexOfValue(LibraryView.sort)
                    onActivated: LibraryView.sort = currentValue
                }
            }
        }
    }

    footer: QQC2.ToolBar {
        visible: Library.scanning || Library.count > 0
        contentItem: RowLayout {
            QQC2.BusyIndicator {
                Layout.preferredHeight: Kirigami.Units.iconSizes.small
                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                running: Library.scanning
                visible: running
            }
            QQC2.Label {
                Layout.fillWidth: true
                text: Library.scanning
                    ? i18ncp("@info:status", "Scanning folders… %1 book so far", "Scanning folders… %1 books so far", Library.count)
                    : (grid.count === Library.count
                        ? i18ncp("@info:status", "%1 book", "%1 books", Library.count)
                        : i18nc("@info:status %1 shown out of %2", "%1 of %2 books", grid.count, Library.count))
                color: Kirigami.Theme.disabledTextColor
            }
        }
    }

    GridView {
        id: grid

        // As many columns of roughly 9 grid units as fit, sharing the spare
        // width so covers fill the row.
        readonly property int columns: Math.max(1, Math.floor(width / (Kirigami.Units.gridUnit * 9)))
        cellWidth: Math.floor(width / columns)
        cellHeight: Math.round((cellWidth - Kirigami.Units.largeSpacing * 2) * 1.5) + Kirigami.Units.gridUnit * 3.5

        model: LibraryView
        keyNavigationEnabled: true
        currentIndex: -1
        activeFocusOnTab: true
        reuseItems: true
        cacheBuffer: cellHeight * 2

        delegate: BookCard {
            width: grid.cellWidth
            height: grid.cellHeight
            onOpenRequested: page.openBookRequested(url)
        }

        Keys.onReturnPressed: {
            if (currentItem) {
                page.openBookRequested(currentItem.url)
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: Library.count === 0 && !Library.scanning
            icon.name: "folder-documents"
            text: Library.folders.length === 0
                ? i18nc("@info:placeholder", "Your library is empty")
                : i18nc("@info:placeholder", "No comics found")
            explanation: Library.folders.length === 0
                ? i18nc("@info:placeholder", "Add the folder where you keep your comics. Gutter finds CBZ, CBR, PDF and EPUB files in it and its sub-folders, and keeps up as you add more.")
                : i18nc("@info:placeholder", "None of your library folders contain CBZ, CBR, CB7, CBT, PDF or EPUB files.")
            helpfulAction: Kirigami.Action {
                icon.name: "folder-new"
                text: i18nc("@action:button", "Add Folder…")
                onTriggered: folderDialog.open()
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: Library.count > 0 && grid.count === 0
            icon.name: "edit-none"
            text: i18nc("@info:placeholder", "No books match")
            helpfulAction: Kirigami.Action {
                icon.name: "edit-clear"
                text: i18nc("@action:button", "Show All Books")
                onTriggered: {
                    searchField.text = ""
                    LibraryView.state = LibraryFilter.All
                    stateBox.currentIndex = 0
                }
            }
        }
    }

    FolderDialog {
        id: folderDialog
        title: i18nc("@title:window", "Add Folder to Library")
        onAccepted: Library.addFolder(selectedFolder)
    }

    FoldersDialog {
        id: foldersDialog
        onAddRequested: folderDialog.open()
    }
}
