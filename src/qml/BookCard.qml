// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Gutter

// One book in the library grid: its cover, title and reading progress. Or a
// series of books, shown as a stack of covers, or a folder.
QQC2.ItemDelegate {
    id: card

    required property int index
    required property int kind
    required property int bookCount
    required property int readCount
    required property url url
    required property string path
    required property string displayTitle
    required property string title
    required property string series
    required property string coverUrl
    required property int pageCount
    required property int currentPage
    required property real progress
    required property bool read
    required property bool inProgress
    required property bool broken

    signal openRequested()
    // A series' "Read Next Issue": opens the next unread issue directly.
    signal openNextRequested()

    readonly property bool isBook: kind === LibraryShelf.Book
    readonly property bool isSeries: kind === LibraryShelf.SeriesGroup
    readonly property bool isFolder: kind === LibraryShelf.Folder

    // Under the main title: the issue's own title when the main line shows
    // series and number, otherwise how far through it you are. For a series
    // or folder, how many books and how many you've read.
    readonly property string subtitle: {
        if (isSeries) {
            return readCount > 0 && readCount < bookCount
                ? i18nc("@info series progress", "%1 of %2 read", readCount, bookCount)
                : i18ncp("@info", "%1 issue", "%1 issues", bookCount)
        }
        if (isFolder) {
            return readCount > 0 && readCount < bookCount
                ? i18nc("@info folder progress", "%1 of %2 read", readCount, bookCount)
                : i18ncp("@info", "%1 book", "%1 books", bookCount)
        }
        if (broken) {
            return i18nc("@info", "Can't be opened")
        }
        if (series.length > 0 && title.length > 0 && title !== displayTitle) {
            return title
        }
        if (inProgress) {
            return i18nc("@info reading progress", "Page %1 of %2", currentPage + 1, pageCount)
        }
        return pageCount > 0 ? i18ncp("@info", "%1 page", "%1 pages", pageCount) : ""
    }

    padding: Kirigami.Units.largeSpacing
    highlighted: GridView.isCurrentItem
    hoverEnabled: true

    Accessible.name: {
        if (isSeries) {
            return i18nc("@info accessible name", "%1, series", displayTitle)
        }
        if (isFolder) {
            return i18nc("@info accessible name", "%1, folder", displayTitle)
        }
        return read ? i18nc("@info accessible name", "%1, read", displayTitle) : displayTitle
    }
    Accessible.description: subtitle

    QQC2.ToolTip.text: isBook ? displayTitle + (title.length > 0 && title !== displayTitle ? "\n" + title : "") : displayTitle
    QQC2.ToolTip.visible: hovered && titleLabel.truncated
    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

    onClicked: openRequested()

    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: menu.popup()
    }
    onPressAndHold: menu.popup()

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            // A series shows as a little stack: two cards peeking out from
            // behind the cover.
            Repeater {
                model: card.isSeries ? 2 : 0
                Rectangle {
                    required property int index
                    readonly property real step: Kirigami.Units.smallSpacing * (2 - index)
                    x: coverFrame.x + step
                    y: coverFrame.y - step
                    width: coverFrame.width
                    height: coverFrame.height
                    z: -1
                    color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.08 + 0.06 * index)
                    border.color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.25)
                }
            }

            // Covers keep their shape and sit on the bottom edge, like books
            // on a shelf. A series leaves room for its stack.
            Image {
                id: cover
                anchors.fill: parent
                anchors.topMargin: card.isSeries ? Kirigami.Units.smallSpacing * 2 : 0
                anchors.rightMargin: card.isSeries ? Kirigami.Units.smallSpacing * 2 : 0
                source: card.broken ? "" : card.coverUrl
                asynchronous: true
                fillMode: Image.PreserveAspectFit
                verticalAlignment: Image.AlignBottom
                smooth: true
                mipmap: true
                sourceSize: Qt.size(Math.ceil(width * Screen.devicePixelRatio), Math.ceil(height * Screen.devicePixelRatio))
                opacity: card.read ? 0.6 : 1
            }

            // Stand-in while the cover loads, or if there isn't one.
            Rectangle {
                anchors.fill: parent
                visible: cover.status !== Image.Ready
                color: Kirigami.Theme.alternateBackgroundColor
                border.color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.15)
                radius: Kirigami.Units.cornerRadius

                Kirigami.Icon {
                    anchors.centerIn: parent
                    width: Kirigami.Units.iconSizes.large
                    height: width
                    source: card.broken ? "dialog-error-symbolic" : (card.isFolder ? "folder" : "application-x-cbz")
                    opacity: 0.5
                }
            }

            Rectangle {
                id: coverFrame
                x: cover.x + (cover.width - width) / 2
                y: cover.y + cover.height - height
                width: cover.status === Image.Ready ? cover.paintedWidth : cover.width
                height: cover.status === Image.Ready ? cover.paintedHeight : cover.height
                color: "transparent"
                border.color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.2)
                visible: cover.status === Image.Ready
            }

            // A folder's books are behind a folder badge; a series shows how
            // many issues it has.
            Rectangle {
                anchors {
                    left: coverFrame.left
                    top: coverFrame.top
                    margins: Kirigami.Units.smallSpacing
                }
                visible: card.isFolder || card.isSeries
                width: badgeRow.implicitWidth + Kirigami.Units.smallSpacing * 2
                height: badgeRow.implicitHeight + Kirigami.Units.smallSpacing
                radius: height / 2
                color: Kirigami.Theme.backgroundColor
                opacity: 0.9

                RowLayout {
                    id: badgeRow
                    anchors.centerIn: parent
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Icon {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                        source: card.isFolder ? "folder" : "view-group"
                    }
                    QQC2.Label {
                        text: card.bookCount
                        font: Kirigami.Theme.smallFont
                    }
                }
            }

            // "Read" badge in the corner of the cover.
            Kirigami.Icon {
                anchors {
                    right: coverFrame.right
                    bottom: coverFrame.bottom
                    margins: Kirigami.Units.smallSpacing
                }
                width: Kirigami.Units.iconSizes.smallMedium
                height: width
                visible: card.read
                source: "checkmark"
                color: Kirigami.Theme.positiveTextColor
                isMask: true

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -2
                    z: -1
                    radius: width / 2
                    color: Kirigami.Theme.backgroundColor
                }
            }

            // Progress along the bottom of the cover for books you've started,
            // or series you're part way through.
            Rectangle {
                anchors {
                    left: coverFrame.left
                    right: coverFrame.right
                    bottom: coverFrame.bottom
                }
                height: Math.max(3, Kirigami.Units.smallSpacing)
                visible: card.inProgress
                color: Qt.rgba(0, 0, 0, 0.4)

                Rectangle {
                    width: parent.width * card.progress
                    height: parent.height
                    color: Kirigami.Theme.highlightColor
                }
            }
        }

        QQC2.Label {
            id: titleLabel
            Layout.fillWidth: true
            text: card.displayTitle
            font.bold: !card.read && !card.inProgress // new books stand out
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
        }

        QQC2.Label {
            Layout.fillWidth: true
            text: card.subtitle
            visible: text.length > 0
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
            font: Kirigami.Theme.smallFont
            color: card.broken ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
        }
    }

    QQC2.Menu {
        id: menu

        QQC2.MenuItem {
            icon.name: "document-open"
            text: i18nc("@action:inmenu", "Open")
            onTriggered: card.openRequested()
        }
        QQC2.MenuItem {
            visible: card.isSeries
            height: visible ? implicitHeight : 0
            icon.name: "document-open"
            text: i18nc("@action:inmenu", "Read Next Issue")
            onTriggered: card.openNextRequested()
        }
        QQC2.MenuItem {
            visible: !card.isFolder
            height: visible ? implicitHeight : 0
            icon.name: card.read ? "mail-mark-unread" : "mail-mark-read"
            text: card.isSeries
                ? (card.read ? i18nc("@action:inmenu", "Mark Series as Unread") : i18nc("@action:inmenu", "Mark Series as Read"))
                : (card.read ? i18nc("@action:inmenu", "Mark as Unread") : i18nc("@action:inmenu", "Mark as Read"))
            onTriggered: Shelf.setRead(card.index, !card.read)
        }
        QQC2.MenuItem {
            icon.name: "folder-open"
            text: card.isFolder ? i18nc("@action:inmenu", "Open in File Manager") : i18nc("@action:inmenu", "Show in Folder")
            onTriggered: Shelf.showInFolder(card.index)
        }
    }
}
