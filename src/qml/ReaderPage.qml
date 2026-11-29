// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Gutter

Kirigami.Page {
    id: page

    signal openRequested()

    // How the page is sized: "page" fits the whole page in the window,
    // "width" and "height" fit one dimension, "custom" uses zoomFactor.
    property string fitMode: "page"
    property real zoomFactor: 1.0

    readonly property real minZoom: 0.1
    readonly property real maxZoom: 8.0

    readonly property real displayScale: {
        const sw = pageImage.sourceSize.width
        const sh = pageImage.sourceSize.height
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

    function setZoom(factor) {
        zoomFactor = Math.max(minZoom, Math.min(maxZoom, factor))
        fitMode = "custom"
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
            shortcut: StandardKey.Open
            onTriggered: page.openRequested()
        },
        Kirigami.Action {
            icon.name: "go-previous"
            text: i18nc("@action:intoolbar", "Previous Page")
            displayHint: Kirigami.DisplayHint.IconOnly
            enabled: Comic.isOpen && Comic.currentPage > 0
            onTriggered: Comic.previousPage()
        },
        Kirigami.Action {
            icon.name: "go-next"
            text: i18nc("@action:intoolbar", "Next Page")
            displayHint: Kirigami.DisplayHint.IconOnly
            enabled: Comic.isOpen && Comic.currentPage < Comic.pageCount - 1
            onTriggered: Comic.nextPage()
        },
        Kirigami.Action {
            icon.name: "zoom-fit-best"
            text: i18nc("@action:intoolbar", "Fit")
            enabled: Comic.isOpen

            Kirigami.Action {
                text: i18nc("@action:inmenu", "Fit Page")
                checkable: true
                checked: page.fitMode === "page"
                shortcut: "Ctrl+0"
                onTriggered: page.fitMode = "page"
            }
            Kirigami.Action {
                text: i18nc("@action:inmenu", "Fit Width")
                checkable: true
                checked: page.fitMode === "width"
                shortcut: "W"
                onTriggered: page.fitMode = "width"
            }
            Kirigami.Action {
                text: i18nc("@action:inmenu", "Fit Height")
                checkable: true
                checked: page.fitMode === "height"
                shortcut: "H"
                onTriggered: page.fitMode = "height"
            }
            Kirigami.Action {
                text: i18nc("@action:inmenu", "Actual Size")
                checkable: true
                checked: page.fitMode === "custom" && page.zoomFactor === 1
                shortcut: "Ctrl+1"
                onTriggered: page.setZoom(1)
            }
        },
        Kirigami.Action {
            icon.name: "zoom-in"
            text: i18nc("@action:intoolbar", "Zoom In")
            displayHint: Kirigami.DisplayHint.IconOnly
            shortcut: StandardKey.ZoomIn
            enabled: Comic.isOpen && page.displayScale < page.maxZoom
            onTriggered: page.zoomBy(1.25)
        },
        Kirigami.Action {
            icon.name: "zoom-out"
            text: i18nc("@action:intoolbar", "Zoom Out")
            displayHint: Kirigami.DisplayHint.IconOnly
            shortcut: StandardKey.ZoomOut
            enabled: Comic.isOpen && page.displayScale > page.minZoom
            onTriggered: page.zoomBy(0.8)
        },
        Kirigami.Action {
            icon.name: "view-fullscreen"
            text: i18nc("@action:intoolbar", "Full Screen")
            displayHint: Kirigami.DisplayHint.AlwaysHide
            shortcut: StandardKey.FullScreen
            onTriggered: applicationWindow().toggleFullScreen()
        }
    ]

    // Page-turning keys that don't belong on a visible button.
    Shortcut { sequence: "Right"; enabled: Comic.isOpen; onActivated: Comic.nextPage() }
    Shortcut { sequence: "Left"; enabled: Comic.isOpen; onActivated: Comic.previousPage() }
    Shortcut { sequences: ["PgDown", "Space"]; enabled: Comic.isOpen; onActivated: page.scrollOrNext() }
    Shortcut { sequences: ["PgUp", "Shift+Space", "Backspace"]; enabled: Comic.isOpen; onActivated: page.scrollOrPrevious() }
    Shortcut { sequence: "Home"; enabled: Comic.isOpen; onActivated: Comic.firstPage() }
    Shortcut { sequence: "End"; enabled: Comic.isOpen; onActivated: Comic.lastPage() }
    Shortcut { sequences: ["F", "F11"]; onActivated: applicationWindow().toggleFullScreen() }
    Shortcut {
        sequence: "Escape"
        enabled: applicationWindow().visibility === Window.FullScreen
        onActivated: applicationWindow().toggleFullScreen()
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
        explanation: i18nc("@info:placeholder", "Open a CBZ or CBR file, or drop one onto this window.")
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

        contentWidth: Math.max(width, pageImage.width)
        contentHeight: Math.max(height, pageImage.height)

        QQC2.ScrollBar.vertical: QQC2.ScrollBar {}
        QQC2.ScrollBar.horizontal: QQC2.ScrollBar {}

        Image {
            id: pageImage
            source: Comic.isOpen ? Comic.pageUrl(Comic.currentPage) : ""
            asynchronous: true
            smooth: true
            mipmap: true
            fillMode: Image.Stretch

            width: sourceSize.width * page.displayScale
            height: sourceSize.height * page.displayScale
            x: Math.max(0, (flick.width - width) / 2)
            y: Math.max(0, (flick.height - height) / 2)

            // A new page always starts at its top.
            onSourceChanged: {
                flick.contentX = Math.max(0, (flick.contentWidth - flick.width) / 2)
                flick.contentY = 0
            }
        }

        // Clicking the left or right third of the window turns the page.
        TapHandler {
            onTapped: (eventPoint) => {
                const x = eventPoint.position.x - flick.contentX
                if (x < flick.width / 3) {
                    Comic.previousPage()
                } else if (x > flick.width * 2 / 3) {
                    Comic.nextPage()
                }
            }
        }

        WheelHandler {
            acceptedModifiers: Qt.ControlModifier
            onWheel: (event) => page.zoomBy(event.angleDelta.y > 0 ? 1.1 : 1 / 1.1)
        }
    }

    QQC2.BusyIndicator {
        anchors.centerIn: parent
        running: Comic.isOpen && pageImage.status === Image.Loading
        visible: running
    }

    // Shown instead of a blank page when a page is damaged or can't be decoded.
    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4
        visible: Comic.isOpen && pageImage.status === Image.Error
        icon.name: "image-missing"
        text: i18nc("@info:placeholder", "This page couldn't be loaded")
        explanation: i18nc("@info:placeholder", "The image may be damaged or in a format Gutter can't read. You can still turn to the other pages.")
    }

    // Decode the next page in the background so turning to it is instant.
    Image {
        visible: false
        asynchronous: true
        source: Comic.isOpen && Comic.currentPage + 1 < Comic.pageCount ? Comic.pageUrl(Comic.currentPage + 1) : ""
    }

    footer: QQC2.ToolBar {
        visible: Comic.isOpen
        contentItem: RowLayout {
            spacing: Kirigami.Units.largeSpacing

            QQC2.Slider {
                id: pageSlider
                Layout.fillWidth: true
                from: 0
                to: Math.max(0, Comic.pageCount - 1)
                stepSize: 1
                snapMode: QQC2.Slider.SnapAlways
                value: Comic.currentPage
                onMoved: Comic.currentPage = value
            }

            QQC2.Label {
                text: i18nc("@info:status page counter", "%1 / %2", Comic.currentPage + 1, Comic.pageCount)
            }

            QQC2.Label {
                text: i18nc("@info:status zoom level", "%1%", Math.round(page.displayScale * 100))
                color: Kirigami.Theme.disabledTextColor
            }
        }
    }
}
