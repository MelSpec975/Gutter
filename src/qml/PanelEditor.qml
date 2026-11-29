// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import Gutter

// Draws the current page's panels over the page and lets you fix them: drag
// on the page to add a panel, drag a panel to move it, drag its corners to
// resize it. Each change is saved straight away and can be undone.
Item {
    id: editor

    // Index of the selected panel, or -1.
    property int selected: -1

    // The panels being edited, in page fractions. A copy of Panels.panels,
    // changed live while dragging and saved when the drag ends.
    property var rects: []

    readonly property real minSize: 0.03

    function reload() {
        rects = Panels.panels.map(r => Qt.rect(r.x, r.y, r.width, r.height))
        if (selected >= rects.length) {
            selected = rects.length - 1
        }
    }

    function save() {
        Panels.setPanels(rects)
    }

    function tint(alpha) {
        const c = Kirigami.Theme.highlightColor
        return Qt.rgba(c.r, c.g, c.b, alpha)
    }

    function clamp(value, low, high) {
        return Math.max(low, Math.min(high, value))
    }

    function updateRect(index, rect) {
        const copy = rects.slice()
        copy[index] = rect
        rects = copy
    }

    function deleteSelected() {
        if (selected < 0) {
            return
        }
        const copy = rects.slice()
        copy.splice(selected, 1)
        rects = copy
        selected = Math.min(selected, rects.length - 1)
        save()
    }

    // Moves the selected panel earlier (-1) or later (+1) in reading order.
    function moveSelected(step) {
        const to = selected + step
        if (selected < 0 || to < 0 || to >= rects.length) {
            return
        }
        const copy = rects.slice()
        const panel = copy.splice(selected, 1)[0]
        copy.splice(to, 0, panel)
        rects = copy
        selected = to
        save()
    }

    Component.onCompleted: reload()
    Connections {
        target: Panels
        function onChanged() { editor.reload() }
    }

    // Drag on an empty part of the page to draw a new panel.
    MouseArea {
        id: drawArea
        anchors.fill: parent
        cursorShape: Qt.CrossCursor
        property point start
        property bool drawing: false

        onPressed: (mouse) => {
            start = Qt.point(mouse.x / width, mouse.y / height)
            drawing = true
            editor.selected = -1
            newPanel.x1 = start.x
            newPanel.y1 = start.y
            newPanel.x2 = start.x
            newPanel.y2 = start.y
        }
        onPositionChanged: (mouse) => {
            newPanel.x2 = editor.clamp(mouse.x / width, 0, 1)
            newPanel.y2 = editor.clamp(mouse.y / height, 0, 1)
        }
        onReleased: {
            drawing = false
            const r = Qt.rect(Math.min(newPanel.x1, newPanel.x2), Math.min(newPanel.y1, newPanel.y2),
                              Math.abs(newPanel.x2 - newPanel.x1), Math.abs(newPanel.y2 - newPanel.y1))
            if (r.width >= editor.minSize && r.height >= editor.minSize) {
                editor.rects = editor.rects.concat([r])
                editor.selected = editor.rects.length - 1
                editor.save()
            }
        }
    }

    Rectangle {
        id: newPanel
        property real x1
        property real y1
        property real x2
        property real y2
        visible: drawArea.drawing
        x: Math.min(x1, x2) * editor.width
        y: Math.min(y1, y2) * editor.height
        width: Math.abs(x2 - x1) * editor.width
        height: Math.abs(y2 - y1) * editor.height
        color: editor.tint(0.2)
        border.color: Kirigami.Theme.highlightColor
        border.width: 2
    }

    Repeater {
        model: editor.rects.length

        delegate: Rectangle {
            id: box
            required property int index
            readonly property rect panel: editor.rects[index] ?? Qt.rect(0, 0, 0, 0)
            readonly property bool isSelected: editor.selected === index

            x: panel.x * editor.width
            y: panel.y * editor.height
            width: panel.width * editor.width
            height: panel.height * editor.height
            color: editor.tint(isSelected ? 0.25 : 0.08)
            border.color: Kirigami.Theme.highlightColor
            border.width: isSelected ? 3 : 2
            z: isSelected ? 2 : 1

            // Drag to move.
            MouseArea {
                anchors.fill: parent
                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                property point start
                property rect from
                property bool moved: false
                onPressed: (mouse) => {
                    editor.selected = box.index
                    start = mapToItem(editor, mouse.x, mouse.y)
                    from = box.panel
                    moved = false
                }
                onPositionChanged: (mouse) => {
                    const p = mapToItem(editor, mouse.x, mouse.y)
                    const dx = (p.x - start.x) / editor.width
                    const dy = (p.y - start.y) / editor.height
                    moved = true
                    editor.updateRect(box.index, Qt.rect(editor.clamp(from.x + dx, 0, 1 - from.width),
                                                         editor.clamp(from.y + dy, 0, 1 - from.height),
                                                         from.width, from.height))
                }
                onReleased: {
                    if (moved) {
                        editor.save()
                    }
                }
            }

            Rectangle {
                anchors { left: parent.left; top: parent.top; margins: Kirigami.Units.smallSpacing }
                width: Math.max(height, number.implicitWidth + Kirigami.Units.smallSpacing * 2)
                height: number.implicitHeight + Kirigami.Units.smallSpacing
                radius: height / 2
                color: Kirigami.Theme.highlightColor
                QQC2.Label {
                    id: number
                    anchors.centerIn: parent
                    text: box.index + 1
                    color: Kirigami.Theme.highlightedTextColor
                    font.bold: true
                }
            }

            // Corner handles to resize the selected panel. Each moves the
            // two edges that meet at its corner.
            Repeater {
                model: box.isSelected ? [Qt.point(0, 0), Qt.point(1, 0), Qt.point(0, 1), Qt.point(1, 1)] : []
                delegate: Rectangle {
                    id: handle
                    required property point modelData
                    readonly property real size: Kirigami.Units.gridUnit * 0.8
                    x: modelData.x * box.width - size / 2
                    y: modelData.y * box.height - size / 2
                    width: size
                    height: size
                    radius: size / 2
                    color: Kirigami.Theme.backgroundColor
                    border.color: Kirigami.Theme.highlightColor
                    border.width: 2

                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -Kirigami.Units.smallSpacing
                        cursorShape: (handle.modelData.x === handle.modelData.y) ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
                        property rect from
                        onPressed: from = box.panel
                        onPositionChanged: (mouse) => {
                            const p = mapToItem(editor, mouse.x, mouse.y)
                            const px = editor.clamp(p.x / editor.width, 0, 1)
                            const py = editor.clamp(p.y / editor.height, 0, 1)
                            let left = from.x, top = from.y, right = from.x + from.width, bottom = from.y + from.height
                            if (handle.modelData.x === 0) {
                                left = Math.min(px, right - editor.minSize)
                            } else {
                                right = Math.max(px, left + editor.minSize)
                            }
                            if (handle.modelData.y === 0) {
                                top = Math.min(py, bottom - editor.minSize)
                            } else {
                                bottom = Math.max(py, top + editor.minSize)
                            }
                            editor.updateRect(box.index, Qt.rect(left, top, right - left, bottom - top))
                        }
                        onReleased: editor.save()
                    }
                }
            }
        }
    }
}
