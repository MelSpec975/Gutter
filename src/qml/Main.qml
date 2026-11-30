// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Dialogs
import org.kde.kirigami as Kirigami
import Gutter

Kirigami.ApplicationWindow {
    id: root

    readonly property bool readerShown: pageStack.depth > 1

    title: readerShown && Comic.isOpen ? i18nc("@title:window %1 is the comic's name", "%1 — Gutter", Comic.title) : i18nc("@title:window", "Gutter")
    width: Kirigami.Units.gridUnit * 50
    height: Kirigami.Units.gridUnit * 40
    minimumWidth: Kirigami.Units.gridUnit * 20
    minimumHeight: Kirigami.Units.gridUnit * 15

    // One page at a time, even in a wide window: the library, or the reader.
    pageStack.columnView.columnResizeMode: Kirigami.ColumnView.SingleColumn
    pageStack.globalToolBar.style: Kirigami.ApplicationHeaderStyle.ToolBar
    pageStack.globalToolBar.showNavigationButtons: Kirigami.ApplicationHeaderStyle.ShowBackButton
    pageStack.initialPage: LibraryPage {
        id: libraryPage
        onOpenFileRequested: fileDialog.open()
        onOpenBookRequested: (url) => root.openBook(url)
    }

    Component {
        id: readerComponent
        ReaderPage {
            onOpenRequested: fileDialog.open()
            onLibraryRequested: root.showLibrary()
        }
    }

    function openBook(url) {
        if (Comic.open(url)) {
            showReader()
        } else if (!readerShown) {
            libraryPage.showError(Comic.errorString)
        }
    }

    // One reader page is made the first time a book opens and reused after
    // that. Making it here, inside the window, rather than letting the page
    // stack make it, avoids a Kirigami warning about a page with no parent.
    property Item readerPage: null

    function showReader() {
        if (pageStack.depth < 2) {
            if (!readerPage) {
                readerPage = readerComponent.createObject(root.contentItem, { visible: false })
            }
            pageStack.push(readerPage)
        }
        pageStack.currentIndex = pageStack.depth - 1
    }

    function showLibrary() {
        if (root.visibility === Window.FullScreen) {
            root.visibility = Window.Windowed
        }
        while (pageStack.depth > 1) {
            pageStack.pop()
        }
    }

    function toggleFullScreen() {
        root.visibility = root.visibility === Window.FullScreen ? Window.Windowed : Window.FullScreen
    }

    // A book given on the command line opens straight into the reader.
    Component.onCompleted: {
        if (Comic.isOpen) {
            showReader()
        }
    }

    FileDialog {
        id: fileDialog
        title: i18nc("@title:window", "Open Comic")
        nameFilters: [
            i18n("Comics and books (*.cbz *.cbr *.cb7 *.cbt *.zip *.rar *.7z *.tar *.pdf *.epub)"),
            i18n("Comic archives (*.cbz *.cbr *.cb7 *.cbt *.zip *.rar *.7z *.tar)"),
            i18n("PDF documents (*.pdf)"),
            i18n("EPUB books (*.epub)"),
            i18n("All files (*)"),
        ]
        onAccepted: root.openBook(selectedFile)
    }

    DropArea {
        anchors.fill: parent
        keys: ["text/uri-list"]
        // A comic opens; a panel file (.gut) adds its panels to the open one.
        onEntered: (drag) => drag.accepted = drag.hasUrls
            && (Comic.canOpen(drag.urls[0]) || (Comic.isOpen && pageStack.currentItem === readerPage && Panels.isPanelFile(drag.urls[0])))
        onDropped: (drop) => {
            if (Panels.isPanelFile(drop.urls[0])) {
                readerPage.importPanels(drop.urls[0], false)
            } else {
                root.openBook(drop.urls[0])
            }
        }
    }
}
