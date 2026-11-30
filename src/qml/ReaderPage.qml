// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Window
import org.kde.kirigami as Kirigami
import Gutter

Kirigami.Page {
    id: page

    signal openRequested()
    signal libraryRequested()

    // The page is kept after it leaves the stack, so isCurrentPage can't be
    // trusted to switch the shortcuts off.
    readonly property bool onScreen: applicationWindow().pageStack.currentItem === page

    // How the page is sized: "page" fits the whole page in the window,
    // "width" and "height" fit one dimension, "custom" uses zoomFactor.
    property string fitMode: "page"
    property real zoomFactor: 1.0

    readonly property real minZoom: 0.1
    readonly property real maxZoom: 8.0

    // Panel reading. The view fits the current panel, and glides from one
    // panel to the next by animating the panel's rectangle (in page
    // fractions); the zoom and position follow from it.
    readonly property bool panelMode: Panels.enabled && Comic.isOpen
    property bool editingPanels: false
    property real shownX: 0
    property real shownY: 0
    property real shownW: 1
    property real shownH: 1
    property bool animatePanels: false
    property int shownPanelPage: -1
    readonly property rect panelRect: Qt.rect(shownX, shownY, shownW, shownH)
    readonly property real panelMargin: Kirigami.Units.largeSpacing
    readonly property real panelScale: {
        const w = panelRect.width * spreadWidth
        const h = panelRect.height * spreadHeight
        if (w <= 0 || h <= 0 || flick.width <= 0 || flick.height <= 0) {
            return 1
        }
        return Math.max(minZoom, Math.min(maxZoom, (flick.width - 2 * panelMargin) / w, (flick.height - 2 * panelMargin) / h))
    }
    // Where the page goes so the panel sits in the middle of the view.
    readonly property real panelX: flick.width / 2 - (panelRect.x + panelRect.width / 2) * spreadWidth * panelScale
    readonly property real panelY: flick.height / 2 - (panelRect.y + panelRect.height / 2) * spreadHeight * panelScale

    function updatePanelRect() {
        const r = Panels.currentRect
        // Glide between panels on the same page; jump to a new page.
        animatePanels = Panels.page === shownPanelPage
        shownPanelPage = Panels.page
        shownX = r.x
        shownY = r.y
        shownW = r.width
        shownH = r.height
    }

    Behavior on shownX { enabled: page.animatePanels; NumberAnimation { duration: Kirigami.Units.longDuration * 1.5; easing.type: Easing.InOutCubic } }
    Behavior on shownY { enabled: page.animatePanels; NumberAnimation { duration: Kirigami.Units.longDuration * 1.5; easing.type: Easing.InOutCubic } }
    Behavior on shownW { enabled: page.animatePanels; NumberAnimation { duration: Kirigami.Units.longDuration * 1.5; easing.type: Easing.InOutCubic } }
    Behavior on shownH { enabled: page.animatePanels; NumberAnimation { duration: Kirigami.Units.longDuration * 1.5; easing.type: Easing.InOutCubic } }

    Connections {
        target: Panels
        function onChanged() { page.updatePanelRect() }
        function onEnabledChanged() {
            if (!Panels.enabled) {
                page.editingPanels = false
            }
        }
    }
    Component.onCompleted: updatePanelRect()

    // While editing, the whole page is shown so every panel can be seen.
    onEditingPanelsChanged: Panels.wholePage = editingPanels
    Connections {
        target: Comic
        function onCurrentPageChanged() {
            if (page.editingPanels) {
                Panels.wholePage = true
            }
        }
        function onLoaded() { page.editingPanels = false }
    }

    // Pages on screen, left to right. In right-to-left mode the first page
    // in reading order goes on the right.
    readonly property var screenPages: Comic.rightToLeft ? Comic.visiblePages.slice().reverse() : Comic.visiblePages

    // The spread at 100%: pages are scaled to a common height and placed
    // side by side.
    readonly property real spreadHeight: {
        let height = 0
        for (const index of screenPages) {
            height = Math.max(height, Comic.pageSize(index).height)
        }
        return height
    }
    readonly property real spreadWidth: {
        let width = 0
        for (const index of screenPages) {
            const size = Comic.pageSize(index)
            width += size.height > 0 ? size.width * spreadHeight / size.height : 0
        }
        return width
    }

    readonly property real displayScale: {
        const sw = spreadWidth
        const sh = spreadHeight
        if (sw <= 0 || sh <= 0 || flick.width <= 0 || flick.height <= 0) {
            return 1
        }
        if (panelMode) {
            return panelScale
        }
        switch (fitMode) {
        case "width": return flick.width / sw
        case "height": return flick.height / sh
        case "custom": return zoomFactor
        default: return Math.min(flick.width / sw, flick.height / sh)
        }
    }

    // PDF pages are re-rendered to match the zoom, but only once zooming or
    // resizing pauses, so they stay sharp without re-rendering every frame.
    property real renderScale: displayScale
    onDisplayScaleChanged: renderTimer.restart()
    Timer {
        id: renderTimer
        interval: 150
        onTriggered: page.renderScale = page.displayScale
    }

    // Next and previous step through panels in panel mode, and pages
    // otherwise. While editing panels they always turn the page.
    function goNext() {
        editingPanels ? Comic.nextPage() : Panels.next()
    }
    function goPrevious() {
        editingPanels ? Comic.previousPage() : Panels.previous()
    }

    // Left and right on screen mean previous and next, swapped for manga.
    function goLeft() {
        Comic.rightToLeft ? goNext() : goPrevious()
    }
    function goRight() {
        Comic.rightToLeft ? goPrevious() : goNext()
    }

    // Zooms around the middle of the view, so what you're looking at stays put.
    function setZoom(factor) {
        const centreX = (flick.contentX + flick.width / 2) / Math.max(1, flick.contentWidth)
        const centreY = (flick.contentY + flick.height / 2) / Math.max(1, flick.contentHeight)
        zoomFactor = Math.max(minZoom, Math.min(maxZoom, factor))
        fitMode = "custom"
        flick.contentX = Math.max(0, Math.min(centreX * flick.contentWidth - flick.width / 2, flick.contentWidth - flick.width))
        flick.contentY = Math.max(0, Math.min(centreY * flick.contentHeight - flick.height / 2, flick.contentHeight - flick.height))
    }

    function zoomBy(step) {
        setZoom(displayScale * step)
    }

    // Space and Page Down scroll through a tall page before turning it.
    function scrollOrNext() {
        if (panelMode) {
            goNext()
        } else if (flick.contentY + flick.height < flick.contentHeight - 1) {
            flick.contentY = Math.min(flick.contentY + flick.height * 0.9, flick.contentHeight - flick.height)
        } else {
            Comic.nextPage()
        }
    }

    function scrollOrPrevious() {
        if (panelMode) {
            goPrevious()
        } else if (flick.contentY > 1) {
            flick.contentY = Math.max(0, flick.contentY - flick.height * 0.9)
        } else {
            Comic.previousPage()
        }
    }

    title: Comic.isOpen ? Comic.title : i18nc("@title", "Gutter")
    padding: 0
    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.ToolBar

    actions: [
        Kirigami.Action {
            icon.name: "document-open"
            text: i18nc("@action:intoolbar", "Open…")
            tooltip: i18nc("@info:tooltip", "Open a comic (Ctrl+O)")
            onTriggered: page.openRequested()
        },
        Kirigami.Action {
            icon.name: "go-previous"
            text: Comic.rightToLeft ? i18nc("@action:intoolbar", "Next") : i18nc("@action:intoolbar", "Previous")
            displayHint: Kirigami.DisplayHint.IconOnly
            enabled: Comic.isOpen && (Comic.rightToLeft ? !Panels.atEnd : !Panels.atStart)
            onTriggered: page.goLeft()
        },
        Kirigami.Action {
            icon.name: "go-next"
            text: Comic.rightToLeft ? i18nc("@action:intoolbar", "Previous") : i18nc("@action:intoolbar", "Next")
            displayHint: Kirigami.DisplayHint.IconOnly
            enabled: Comic.isOpen && (Comic.rightToLeft ? !Panels.atStart : !Panels.atEnd)
            onTriggered: page.goRight()
        },
        Kirigami.Action {
            icon.name: "view-split-left-right"
            text: i18nc("@action:intoolbar", "Two Pages")
            tooltip: i18nc("@info:tooltip", "Show pages side by side, like an open book (D)")
            displayHint: Kirigami.DisplayHint.IconOnly
            checkable: true
            checked: Comic.twoPageMode
            // Panels are read a page at a time.
            enabled: !page.panelMode
            onTriggered: Comic.twoPageMode = !Comic.twoPageMode
        },
        Kirigami.Action {
            icon.name: "format-text-direction-rtl"
            text: i18nc("@action:intoolbar", "Right to Left")
            tooltip: i18nc("@info:tooltip", "Read from right to left, for manga (M). Remembered for each book.")
            displayHint: Kirigami.DisplayHint.IconOnly
            checkable: true
            checked: Comic.rightToLeft
            enabled: Comic.isOpen
            onTriggered: Comic.rightToLeft = !Comic.rightToLeft
        },
        Kirigami.Action {
            icon.name: "view-preview"
            text: i18nc("@action:intoolbar", "Panels")
            tooltip: i18nc("@info:tooltip", "Read one panel at a time (P)")
            checkable: true
            checked: Panels.enabled
            enabled: Comic.isOpen
            onTriggered: Panels.enabled = !Panels.enabled
        },
        Kirigami.Action {
            icon.name: "zoom-fit-page"
            text: i18nc("@action:intoolbar", "Whole Page")
            tooltip: i18nc("@info:tooltip", "Show the whole page, then carry on from the same panel (Z)")
            displayHint: Kirigami.DisplayHint.IconOnly
            visible: page.panelMode
            enabled: !page.editingPanels
            checkable: true
            checked: Panels.wholePage && !page.editingPanels
            onTriggered: Panels.wholePage = !Panels.wholePage
        },
        Kirigami.Action {
            icon.name: "document-edit"
            text: i18nc("@action:intoolbar", "Edit Panels")
            tooltip: i18nc("@info:tooltip", "Fix the panels on this page (E)")
            displayHint: Kirigami.DisplayHint.IconOnly
            visible: page.panelMode
            checkable: true
            checked: page.editingPanels
            onTriggered: page.editingPanels = !page.editingPanels
        },
        Kirigami.Action {
            icon.name: "zoom-fit-best"
            text: i18nc("@action:intoolbar", "Fit")
            enabled: Comic.isOpen && !page.panelMode

            Kirigami.Action {
                text: i18nc("@action:inmenu", "Fit Page")
                checkable: true
                checked: page.fitMode === "page"
                onTriggered: page.fitMode = "page"
            }
            Kirigami.Action {
                text: i18nc("@action:inmenu", "Fit Width")
                checkable: true
                checked: page.fitMode === "width"
                onTriggered: page.fitMode = "width"
            }
            Kirigami.Action {
                text: i18nc("@action:inmenu", "Fit Height")
                checkable: true
                checked: page.fitMode === "height"
                onTriggered: page.fitMode = "height"
            }
            Kirigami.Action {
                text: i18nc("@action:inmenu", "Actual Size")
                checkable: true
                checked: page.fitMode === "custom" && page.zoomFactor === 1
                onTriggered: page.setZoom(1)
            }
        },
        Kirigami.Action {
            icon.name: "zoom-in"
            text: i18nc("@action:intoolbar", "Zoom In")
            displayHint: Kirigami.DisplayHint.IconOnly
            enabled: Comic.isOpen && !page.panelMode && page.displayScale < page.maxZoom
            onTriggered: page.zoomBy(1.25)
        },
        Kirigami.Action {
            icon.name: "zoom-out"
            text: i18nc("@action:intoolbar", "Zoom Out")
            displayHint: Kirigami.DisplayHint.IconOnly
            enabled: Comic.isOpen && !page.panelMode && page.displayScale > page.minZoom
            onTriggered: page.zoomBy(0.8)
        },
        Kirigami.Action {
            icon.name: "document-export"
            text: i18nc("@action:inmenu", "Export Panels…")
            tooltip: i18nc("@info:tooltip", "Save your panel corrections for this book to a file you can share")
            displayHint: Kirigami.DisplayHint.AlwaysHide
            enabled: Panels.editedPages > 0
            onTriggered: {
                exportDialog.currentFolder = page.folderOf(Comic.source)
                exportDialog.selectedFile = page.panelFileFor(Comic.source)
                exportDialog.open()
            }
        },
        Kirigami.Action {
            icon.name: "document-import"
            text: i18nc("@action:inmenu", "Import Panels…")
            tooltip: i18nc("@info:tooltip", "Use panel corrections someone shared for this book")
            displayHint: Kirigami.DisplayHint.AlwaysHide
            enabled: Comic.isOpen
            onTriggered: {
                // Shared panel files are usually kept beside the comic.
                importDialog.currentFolder = page.folderOf(Comic.source)
                importDialog.open()
            }
        },
        Kirigami.Action {
            icon.name: "view-fullscreen"
            text: i18nc("@action:intoolbar", "Full Screen")
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: applicationWindow().toggleFullScreen()
        }
    ]

    // Keyboard shortcuts live here rather than on the toolbar actions: an
    // action's shortcut stops working when the toolbar is too narrow and
    // tucks that action into its overflow menu.
    // The reader's shortcuts only work while it's on screen.
    Shortcut { enabled: page.onScreen; sequence: StandardKey.Open; onActivated: page.openRequested() }
    Shortcut { enabled: page.onScreen && !page.panelMode; sequence: "D"; onActivated: Comic.twoPageMode = !Comic.twoPageMode }
    Shortcut { sequence: "P"; enabled: page.onScreen && Comic.isOpen; onActivated: Panels.enabled = !Panels.enabled }
    Shortcut { sequence: "Z"; enabled: page.onScreen && page.panelMode && !page.editingPanels; onActivated: Panels.wholePage = !Panels.wholePage }
    Shortcut { sequence: "E"; enabled: page.onScreen && page.panelMode; onActivated: page.editingPanels = !page.editingPanels }
    // While editing panels.
    Shortcut { sequences: [StandardKey.Delete, "Backspace"]; enabled: page.onScreen && page.editingPanels; onActivated: editorLoader.item.deleteSelected() }
    Shortcut { sequence: "["; enabled: page.onScreen && page.editingPanels; onActivated: editorLoader.item.moveSelected(-1) }
    Shortcut { sequence: "]"; enabled: page.onScreen && page.editingPanels; onActivated: editorLoader.item.moveSelected(1) }
    Shortcut { sequence: StandardKey.Undo; enabled: page.onScreen && page.panelMode && Panels.canUndo; onActivated: Panels.undo() }
    Shortcut { sequence: "M"; enabled: page.onScreen && Comic.isOpen; onActivated: Comic.rightToLeft = !Comic.rightToLeft }
    Shortcut { sequence: "Ctrl+0"; enabled: page.onScreen && Comic.isOpen && !page.panelMode; onActivated: page.fitMode = "page" }
    Shortcut { sequence: "W"; enabled: page.onScreen && Comic.isOpen && !page.panelMode; onActivated: page.fitMode = "width" }
    Shortcut { sequence: "H"; enabled: page.onScreen && Comic.isOpen && !page.panelMode; onActivated: page.fitMode = "height" }
    Shortcut { sequence: "Ctrl+1"; enabled: page.onScreen && Comic.isOpen && !page.panelMode; onActivated: page.setZoom(1) }
    Shortcut { sequences: [StandardKey.ZoomIn, "Ctrl+="]; enabled: page.onScreen && Comic.isOpen && !page.panelMode; onActivated: page.zoomBy(1.25) }
    Shortcut { sequence: StandardKey.ZoomOut; enabled: page.onScreen && Comic.isOpen && !page.panelMode; onActivated: page.zoomBy(0.8) }

    // Page-turning keys.
    Shortcut { sequence: "Right"; enabled: page.onScreen && Comic.isOpen; onActivated: page.goRight() }
    Shortcut { sequence: "Left"; enabled: page.onScreen && Comic.isOpen; onActivated: page.goLeft() }
    Shortcut { sequences: ["PgDown", "Space"]; enabled: page.onScreen && Comic.isOpen; onActivated: page.scrollOrNext() }
    Shortcut { sequences: ["PgUp", "Shift+Space", "Backspace"]; enabled: page.onScreen && Comic.isOpen && !page.editingPanels; onActivated: page.scrollOrPrevious() }
    Shortcut { sequence: "Home"; enabled: page.onScreen && Comic.isOpen; onActivated: Comic.firstPage() }
    Shortcut { sequence: "End"; enabled: page.onScreen && Comic.isOpen; onActivated: Comic.lastPage() }
    Shortcut { enabled: page.onScreen; sequences: ["F", "F11", StandardKey.FullScreen]; onActivated: applicationWindow().toggleFullScreen() }
    // Escape stops editing panels, then leaves full screen, then goes back
    // to the library.
    Shortcut {
        sequence: "Escape"
        enabled: page.onScreen
        onActivated: {
            if (page.editingPanels) {
                page.editingPanels = false
            } else if (applicationWindow().visibility === Window.FullScreen) {
                applicationWindow().toggleFullScreen()
            } else {
                page.libraryRequested()
            }
        }
    }
    // The toolbar's back button, Alt+Left and the mouse's back button all
    // close the book and return to the library instead of just sliding the
    // reader out of view.
    onBackRequested: (event) => {
        event.accepted = true
        page.libraryRequested()
    }

    Rectangle {
        anchors.fill: parent
        color: Kirigami.Theme.alternateBackgroundColor
    }

    Kirigami.InlineMessage {
        id: errorMessage
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
            margins: Kirigami.Units.smallSpacing
        }
        z: 2
        type: Kirigami.MessageType.Error
        text: Comic.errorString
        visible: text.length > 0
        showCloseButton: true
    }

    // Panel files (.gut): corrections shared between people with the same
    // book.
    function folderOf(source) {
        return String(source).replace(/\/[^/]*$/, "")
    }

    function panelFileFor(source) {
        return String(source).replace(/\.[^./]*$/, "") + ".gut"
    }

    function importPanels(url, anyway) {
        const result = Panels.importPanels(url, anyway)
        if (result === Panels.Imported) {
            Panels.enabled = true
            showPanelMessage(Kirigami.MessageType.Positive,
                             i18ncp("@info", "Imported panels for %1 page.", "Imported panels for %1 pages.", Panels.lastImportCount()))
        } else if (result === Panels.OtherBook) {
            showPanelMessage(Kirigami.MessageType.Warning, Panels.lastError(), url)
        } else {
            showPanelMessage(Kirigami.MessageType.Error, Panels.lastError())
        }
    }

    function showPanelMessage(type, text, retryUrl) {
        panelMessage.type = type
        panelMessage.text = text
        panelMessage.retryUrl = retryUrl ?? ""
        panelMessage.visible = true
        // Good news goes away on its own.
        if (type === Kirigami.MessageType.Positive) {
            panelMessageTimer.restart()
        } else {
            panelMessageTimer.stop()
        }
    }

    FileDialog {
        id: exportDialog
        title: i18nc("@title:window", "Export Panels")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "gut"
        nameFilters: [i18n("Gutter panel files (*.gut)")]
        onAccepted: {
            if (Panels.exportPanels(selectedFile)) {
                page.showPanelMessage(Kirigami.MessageType.Positive,
                                      i18ncp("@info", "Saved panels for %1 page.", "Saved panels for %1 pages.", Panels.editedPages))
            } else {
                page.showPanelMessage(Kirigami.MessageType.Error, Panels.lastError())
            }
        }
    }

    FileDialog {
        id: importDialog
        title: i18nc("@title:window", "Import Panels")
        fileMode: FileDialog.OpenFile
        nameFilters: [i18n("Gutter panel files (*.gut)"), i18n("All files (*)")]
        onAccepted: page.importPanels(selectedFile, false)
    }

    Kirigami.InlineMessage {
        id: panelMessage
        // A file made for another copy of the book can be used anyway.
        property url retryUrl
        anchors {
            bottom: parent.bottom
            left: parent.left
            right: parent.right
            margins: Kirigami.Units.smallSpacing
        }
        z: 2
        visible: false
        showCloseButton: true
        actions: [
            Kirigami.Action {
                visible: String(panelMessage.retryUrl).length > 0
                text: i18nc("@action:button", "Import Anyway")
                icon.name: "document-import"
                onTriggered: page.importPanels(panelMessage.retryUrl, true)
            }
        ]
        Timer {
            id: panelMessageTimer
            interval: 5000
            onTriggered: panelMessage.visible = false
        }
    }

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4
        visible: !Comic.isOpen
        icon.name: "application-x-cbz"
        text: i18nc("@info:placeholder", "No comic open")
        explanation: i18nc("@info:placeholder", "Open a CBZ, CBR, PDF or EPUB file, or drop one onto this window.")
        helpfulAction: Kirigami.Action {
            icon.name: "document-open"
            text: i18nc("@action:button", "Open Comic…")
            onTriggered: page.openRequested()
        }
    }

    Flickable {
        id: flick
        anchors.fill: parent
        visible: Comic.isOpen
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        // Computed rather than read from spreadRow, whose size only updates
        // on the next layout pass, so zooming can re-centre immediately.
        // In panel mode the page is moved under a fixed view instead.
        contentWidth: page.panelMode ? width : Math.max(width, Math.floor(page.spreadWidth * page.displayScale))
        contentHeight: page.panelMode ? height : Math.max(height, Math.floor(page.spreadHeight * page.displayScale))
        interactive: !page.panelMode

        QQC2.ScrollBar.vertical: QQC2.ScrollBar {}
        QQC2.ScrollBar.horizontal: QQC2.ScrollBar {}

        Row {
            id: spreadRow
            x: page.panelMode ? page.panelX : Math.max(0, (flick.width - page.spreadWidth * page.displayScale) / 2)
            y: page.panelMode ? page.panelY : Math.max(0, (flick.height - page.spreadHeight * page.displayScale) / 2)

            Repeater {
                model: page.screenPages

                delegate: Item {
                    id: pageItem
                    required property int modelData
                    readonly property size naturalSize: Comic.pageSize(modelData)

                    width: naturalSize.height > 0 ? naturalSize.width * page.spreadHeight / naturalSize.height * page.displayScale : 0
                    height: page.spreadHeight * page.displayScale

                    Image {
                        id: pageImage
                        anchors.fill: parent
                        source: Comic.pageUrl(pageItem.modelData)
                        asynchronous: true
                        smooth: true
                        mipmap: true
                        fillMode: Image.Stretch
                        // Bitmap pages are decoded once at full size; PDF pages
                        // are rendered at the size they're shown.
                        sourceSize: Comic.isScalable
                            ? Qt.size(Math.ceil(pageItem.width / page.displayScale * page.renderScale * Screen.devicePixelRatio),
                                      Math.ceil(pageItem.height / page.displayScale * page.renderScale * Screen.devicePixelRatio))
                            : undefined
                    }

                    QQC2.BusyIndicator {
                        anchors.centerIn: parent
                        running: pageImage.status === Image.Loading && pageImage.paintedWidth === 0
                        visible: running
                    }

                    // Shown instead of a blank page when a page is damaged or can't be decoded.
                    Kirigami.PlaceholderMessage {
                        anchors.centerIn: parent
                        width: Math.min(parent.width, page.width) - Kirigami.Units.gridUnit * 2
                        visible: pageImage.status === Image.Error
                        icon.name: "image-missing"
                        text: i18nc("@info:placeholder", "This page couldn't be loaded")
                        explanation: i18nc("@info:placeholder", "The image may be damaged or in a format Gutter can't read. You can still turn to the other pages.")
                    }
                }
            }
        }

        // Everything outside the current panel fades into the background.
        Item {
            id: panelShade
            readonly property real panelLeft: spreadRow.x + page.panelRect.x * page.spreadWidth * page.displayScale
            readonly property real panelTop: spreadRow.y + page.panelRect.y * page.spreadHeight * page.displayScale
            readonly property real panelRight: panelLeft + page.panelRect.width * page.spreadWidth * page.displayScale
            readonly property real panelBottom: panelTop + page.panelRect.height * page.spreadHeight * page.displayScale
            readonly property color shade: Kirigami.Theme.alternateBackgroundColor

            width: flick.width
            height: flick.height
            opacity: page.panelMode && !page.editingPanels && !Panels.wholePage && Panels.current >= 0 ? 0.9 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Kirigami.Units.longDuration } }

            Rectangle { color: panelShade.shade; x: 0; y: 0; width: parent.width; height: Math.max(0, panelShade.panelTop) }
            Rectangle { color: panelShade.shade; x: 0; y: panelShade.panelBottom; width: parent.width; height: Math.max(0, parent.height - panelShade.panelBottom) }
            Rectangle { color: panelShade.shade; x: 0; y: panelShade.panelTop; width: Math.max(0, panelShade.panelLeft); height: panelShade.panelBottom - panelShade.panelTop }
            Rectangle { color: panelShade.shade; x: panelShade.panelRight; y: panelShade.panelTop; width: Math.max(0, parent.width - panelShade.panelRight); height: panelShade.panelBottom - panelShade.panelTop }
        }

        Loader {
            id: editorLoader
            active: page.editingPanels
            x: spreadRow.x
            y: spreadRow.y
            width: page.spreadWidth * page.displayScale
            height: page.spreadHeight * page.displayScale
            sourceComponent: PanelEditor {}
        }

        // A new page always starts at its top.
        Connections {
            target: Comic
            function onCurrentPageChanged() {
                flick.contentX = Math.max(0, (flick.contentWidth - flick.width) / 2)
                flick.contentY = 0
            }
        }

        // Clicking the left or right third of the window turns the page.
        TapHandler {
            enabled: !page.editingPanels
            onTapped: (eventPoint) => {
                const x = eventPoint.position.x - flick.contentX
                if (x < flick.width / 3) {
                    page.goLeft()
                } else if (x > flick.width * 2 / 3) {
                    page.goRight()
                }
            }
        }

        WheelHandler {
            enabled: !page.panelMode
            acceptedModifiers: Qt.ControlModifier
            onWheel: (event) => page.zoomBy(event.angleDelta.y > 0 ? 1.1 : 1 / 1.1)
        }
    }

    // Decode the next spread in the background so turning to it is instant.
    // (PDF pages render quickly and at a size that depends on the zoom, so
    // they aren't preloaded.)
    Repeater {
        model: {
            if (!Comic.isOpen || Comic.isScalable || Comic.visiblePages.length === 0) {
                return []
            }
            const last = Comic.visiblePages[Comic.visiblePages.length - 1]
            return [last + 1, last + 2].filter(index => index < Comic.pageCount)
        }
        delegate: Image {
            required property int modelData
            visible: false
            asynchronous: true
            source: Comic.pageUrl(modelData)
        }
    }

    header: QQC2.ToolBar {
        visible: page.editingPanels
        contentItem: RowLayout {
            spacing: Kirigami.Units.smallSpacing

            QQC2.Label {
                Layout.fillWidth: true
                elide: Text.ElideRight
                text: i18nc("@info", "Drag on the page to add a panel. Drag a panel to move it, or its corners to resize it.")
            }
            QQC2.ToolButton {
                icon.name: "edit-delete"
                text: i18nc("@action:button", "Delete")
                enabled: (editorLoader.item?.selected ?? -1) >= 0
                onClicked: editorLoader.item.deleteSelected()
                QQC2.ToolTip.text: i18nc("@info:tooltip", "Delete the selected panel (Delete)")
                QQC2.ToolTip.visible: hovered
            }
            QQC2.ToolButton {
                icon.name: Comic.rightToLeft ? "go-next" : "go-previous"
                text: i18nc("@action:button reading order", "Earlier")
                enabled: (editorLoader.item?.selected ?? -1) > 0
                onClicked: editorLoader.item.moveSelected(-1)
                QQC2.ToolTip.text: i18nc("@info:tooltip", "Read the selected panel sooner ([)")
                QQC2.ToolTip.visible: hovered
            }
            QQC2.ToolButton {
                icon.name: Comic.rightToLeft ? "go-previous" : "go-next"
                text: i18nc("@action:button reading order", "Later")
                enabled: editorLoader.item ? editorLoader.item.selected >= 0 && editorLoader.item.selected < Panels.count - 1 : false
                onClicked: editorLoader.item.moveSelected(1)
                QQC2.ToolTip.text: i18nc("@info:tooltip", "Read the selected panel later (])")
                QQC2.ToolTip.visible: hovered
            }
            QQC2.ToolButton {
                icon.name: "edit-undo"
                text: i18nc("@action:button", "Undo")
                enabled: Panels.canUndo
                onClicked: Panels.undo()
            }
            QQC2.ToolButton {
                icon.name: "view-refresh"
                text: i18nc("@action:button", "Detect Again")
                enabled: Panels.edited
                onClicked: Panels.resetPanels()
                QQC2.ToolTip.text: i18nc("@info:tooltip", "Throw away your changes to this page and find its panels automatically")
                QQC2.ToolTip.visible: hovered
            }
            QQC2.Button {
                icon.name: "dialog-ok"
                text: i18nc("@action:button", "Done")
                onClicked: page.editingPanels = false
            }
        }
    }

    footer: QQC2.ToolBar {
        visible: Comic.isOpen
        contentItem: RowLayout {
            spacing: Kirigami.Units.largeSpacing

            QQC2.Slider {
                id: pageSlider
                // Manga runs from right to left, so the slider does too.
                LayoutMirroring.enabled: Comic.rightToLeft
                Layout.fillWidth: true
                from: 0
                to: Math.max(0, Comic.pageCount - 1)
                stepSize: 1
                snapMode: QQC2.Slider.SnapAlways
                value: Comic.currentPage
                onMoved: Comic.currentPage = value
            }

            QQC2.Label {
                visible: page.panelMode
                color: Kirigami.Theme.disabledTextColor
                text: Panels.detecting ? i18nc("@info:status", "Finding panels…")
                    : Panels.count === 0 ? i18nc("@info:status", "Whole page")
                    : Panels.current < 0 || Panels.wholePage ? i18ncp("@info:status", "%1 panel", "%1 panels", Panels.count)
                    : i18nc("@info:status panel counter", "Panel %1 of %2", Panels.current + 1, Panels.count)
            }

            QQC2.Label {
                text: i18nc("@info:status page counter", "%1 / %2", Comic.pageLabel, Comic.pageCount)
            }

            QQC2.Label {
                text: i18nc("@info:status zoom level", "%1%", Math.round(page.displayScale * 100))
                color: Kirigami.Theme.disabledTextColor
            }
        }
    }
}
