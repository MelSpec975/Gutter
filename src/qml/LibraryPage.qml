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

    title: Shelf.locationTitle.length > 0 ? Shelf.locationTitle : i18nc("@title", "Library")

    // Inside a series or folder, a back arrow sits left of the title, where
    // the reader has its own.
    titleDelegate: RowLayout {
        spacing: Kirigami.Units.smallSpacing
        Layout.fillWidth: true

        QQC2.ToolButton {
            visible: Shelf.canGoUp
            icon.name: "go-previous"
            text: i18nc("@action:button", "Back")
            display: QQC2.AbstractButton.IconOnly
            QQC2.ToolTip.text: i18nc("@info:tooltip", "Back to where you were (Backspace)")
            QQC2.ToolTip.visible: hovered
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: page.goUp()
        }

        Kirigami.Heading {
            Layout.fillWidth: true
            Layout.leftMargin: Shelf.canGoUp ? 0 : Kirigami.Units.largeSpacing
            text: page.title
            level: 1
            elide: Text.ElideRight
            maximumLineCount: 1
        }
    }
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
    Shortcut { sequences: ["Backspace", "Alt+Left"]; enabled: page.isCurrentPage && Shelf.canGoUp && !searchField.activeFocus; onActivated: page.goUp() }

    // Opens a book, or steps into a series or folder.
    function activate(row, kind, url) {
        if (kind === LibraryShelf.Book) {
            page.openBookRequested(url)
        } else {
            Shelf.enter(row)
            grid.currentIndex = grid.activeFocus ? 0 : -1
        }
    }

    function goUp() {
        Shelf.goUp()
        grid.currentIndex = -1
    }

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

                // How books are arranged: series, every book, or folders.
                QQC2.ButtonGroup { id: viewGroup }
                Repeater {
                    model: [
                        { text: i18nc("@option:radio library view", "Series"), icon: "view-group", value: LibraryShelf.Series,
                          tip: i18nc("@info:tooltip", "Show the issues of each series together") },
                        { text: i18nc("@option:radio library view", "Books"), icon: "view-list-icons", value: LibraryShelf.Books,
                          tip: i18nc("@info:tooltip", "Show every book on its own") },
                        { text: i18nc("@option:radio library view", "Folders"), icon: "folder", value: LibraryShelf.Folders,
                          tip: i18nc("@info:tooltip", "Browse the library folder by folder") },
                    ]
                    delegate: QQC2.ToolButton {
                        required property var modelData
                        text: modelData.text
                        icon.name: modelData.icon
                        checkable: true
                        checked: Shelf.view === modelData.value
                        display: page.width > Kirigami.Units.gridUnit * 40 ? QQC2.AbstractButton.TextBesideIcon : QQC2.AbstractButton.IconOnly
                        QQC2.ButtonGroup.group: viewGroup
                        QQC2.ToolTip.text: modelData.tip
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                        onClicked: {
                            Shelf.view = modelData.value
                            grid.currentIndex = -1
                        }
                    }
                }

                Kirigami.Separator {
                    Layout.fillHeight: true
                    Layout.margins: Kirigami.Units.smallSpacing
                }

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
                    : (Shelf.canGoUp || Shelf.bookCount !== Library.count
                        ? (Shelf.canGoUp
                            ? i18ncp("@info:status books in the open series or folder", "%1 book here", "%1 books here", Shelf.bookCount)
                            : i18nc("@info:status %1 shown out of %2", "%1 of %2 books", Shelf.bookCount, Library.count))
                        : i18ncp("@info:status", "%1 book", "%1 books", Library.count))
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

        model: Shelf
        keyNavigationEnabled: true
        currentIndex: -1
        activeFocusOnTab: true
        reuseItems: true
        cacheBuffer: cellHeight * 2

        // The mouse's back button leaves a series or folder too.
        TapHandler {
            acceptedButtons: Qt.BackButton
            onTapped: page.goUp()
        }

        delegate: BookCard {
            width: grid.cellWidth
            height: grid.cellHeight
            onOpenRequested: page.activate(index, kind, url)
            onOpenNextRequested: page.openBookRequested(url)
        }

        Keys.onReturnPressed: {
            if (currentItem) {
                page.activate(currentIndex, currentItem.kind, currentItem.url)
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
