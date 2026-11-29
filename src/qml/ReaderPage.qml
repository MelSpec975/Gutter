// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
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

    // Left and right on screen mean previous and next, swapped for manga.
    function goLeft() {
        Comic.rightToLeft ? Comic.nextPage() : Comic.previousPage()
    }
    function goRight() {
        Comic.rightToLeft ? Comic.previousPage() : Comic.nextPage()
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
        if (flick.contentY + flick.height < flick.contentHeight - 1) {
            flick.contentY = Math.min(flick.contentY + flick.height * 0.9, flick.contentHeight - flick.height)
        } else {
            Comic.nextPage()
        }
    }

    function scrollOrPrevious() {
        if (flick.contentY > 1) {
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
            text: Comic.rightToLeft ? i18nc("@action:intoolbar", "Next Page") : i18nc("@action:intoolbar", "Previous Page")
            displayHint: Kirigami.DisplayHint.IconOnly
            enabled: Comic.isOpen && (Comic.rightToLeft ? !Comic.atEnd : !Comic.atStart)
            onTriggered: page.goLeft()
        },
        Kirigami.Action {
            icon.name: "go-next"
            text: Comic.rightToLeft ? i18nc("@action:intoolbar", "Previous Page") : i18nc("@action:intoolbar", "Next Page")
            displayHint: Kirigami.DisplayHint.IconOnly
            enabled: Comic.isOpen && (Comic.rightToLeft ? !Comic.atStart : !Comic.atEnd)
            onTriggered: page.goRight()
        },
        Kirigami.Action {
            icon.name: "view-split-left-right"
            text: i18nc("@action:intoolbar", "Two Pages")
            tooltip: i18nc("@info:tooltip", "Show pages side by side, like an open book (D)")
            displayHint: Kirigami.DisplayHint.IconOnly
            checkable: true
            checked: Comic.twoPageMode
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
            icon.name: "zoom-fit-best"
            text: i18nc("@action:intoolbar", "Fit")
            enabled: Comic.isOpen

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
            enabled: Comic.isOpen && page.displayScale < page.maxZoom
            onTriggered: page.zoomBy(1.25)
        },
        Kirigami.Action {
            icon.name: "zoom-out"
            text: i18nc("@action:intoolbar", "Zoom Out")
            displayHint: Kirigami.DisplayHint.IconOnly
            enabled: Comic.isOpen && page.displayScale > page.minZoom
            onTriggered: page.zoomBy(0.8)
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
    Shortcut { enabled: page.onScreen; sequence: "D"; onActivated: Comic.twoPageMode = !Comic.twoPageMode }
    Shortcut { sequence: "M"; enabled: page.onScreen && Comic.isOpen; onActivated: Comic.rightToLeft = !Comic.rightToLeft }
    Shortcut { sequence: "Ctrl+0"; enabled: page.onScreen && Comic.isOpen; onActivated: page.fitMode = "page" }
    Shortcut { sequence: "W"; enabled: page.onScreen && Comic.isOpen; onActivated: page.fitMode = "width" }
    Shortcut { sequence: "H"; enabled: page.onScreen && Comic.isOpen; onActivated: page.fitMode = "height" }
    Shortcut { sequence: "Ctrl+1"; enabled: page.onScreen && Comic.isOpen; onActivated: page.setZoom(1) }
    Shortcut { sequences: [StandardKey.ZoomIn, "Ctrl+="]; enabled: page.onScreen && Comic.isOpen; onActivated: page.zoomBy(1.25) }
    Shortcut { sequence: StandardKey.ZoomOut; enabled: page.onScreen && Comic.isOpen; onActivated: page.zoomBy(0.8) }

    // Page-turning keys.
    Shortcut { sequence: "Right"; enabled: page.onScreen && Comic.isOpen; onActivated: page.goRight() }
    Shortcut { sequence: "Left"; enabled: page.onScreen && Comic.isOpen; onActivated: page.goLeft() }
    Shortcut { sequences: ["PgDown", "Space"]; enabled: page.onScreen && Comic.isOpen; onActivated: page.scrollOrNext() }
    Shortcut { sequences: ["PgUp", "Shift+Space", "Backspace"]; enabled: page.onScreen && Comic.isOpen; onActivated: page.scrollOrPrevious() }
    Shortcut { sequence: "Home"; enabled: page.onScreen && Comic.isOpen; onActivated: Comic.firstPage() }
    Shortcut { sequence: "End"; enabled: page.onScreen && Comic.isOpen; onActivated: Comic.lastPage() }
    Shortcut { enabled: page.onScreen; sequences: ["F", "F11", StandardKey.FullScreen]; onActivated: applicationWindow().toggleFullScreen() }
    // Escape leaves full screen first, then goes back to the library.
    Shortcut {
        sequence: "Escape"
        enabled: page.onScreen
        onActivated: {
            if (applicationWindow().visibility === Window.FullScreen) {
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
        contentWidth: Math.max(width, Math.floor(page.spreadWidth * page.displayScale))
        contentHeight: Math.max(height, Math.floor(page.spreadHeight * page.displayScale))

        QQC2.ScrollBar.vertical: QQC2.ScrollBar {}
        QQC2.ScrollBar.horizontal: QQC2.ScrollBar {}

        Row {
            id: spreadRow
            x: Math.max(0, (flick.width - page.spreadWidth * page.displayScale) / 2)
            y: Math.max(0, (flick.height - page.spreadHeight * page.displayScale) / 2)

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
                text: i18nc("@info:status page counter", "%1 / %2", Comic.pageLabel, Comic.pageCount)
            }

            QQC2.Label {
                text: i18nc("@info:status zoom level", "%1%", Math.round(page.displayScale * 100))
                color: Kirigami.Theme.disabledTextColor
            }
        }
    }
}
