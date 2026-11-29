// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Dialogs
import org.kde.kirigami as Kirigami
import Gutter

Kirigami.ApplicationWindow {
    id: root

    title: Comic.isOpen ? i18nc("@title:window %1 is the comic's name", "%1 — Gutter", Comic.title) : i18nc("@title:window", "Gutter")
    width: Kirigami.Units.gridUnit * 50
    height: Kirigami.Units.gridUnit * 40
    minimumWidth: Kirigami.Units.gridUnit * 20
    minimumHeight: Kirigami.Units.gridUnit * 15

    pageStack.globalToolBar.style: Kirigami.ApplicationHeaderStyle.ToolBar
    pageStack.initialPage: ReaderPage {
        onOpenRequested: fileDialog.open()
    }

    function toggleFullScreen() {
        root.visibility = root.visibility === Window.FullScreen ? Window.Windowed : Window.FullScreen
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
        onAccepted: Comic.open(selectedFile)
    }

    DropArea {
        anchors.fill: parent
        keys: ["text/uri-list"]
        onEntered: (drag) => drag.accepted = drag.hasUrls && Comic.canOpen(drag.urls[0])
        onDropped: (drop) => Comic.open(drop.urls[0])
    }
}
