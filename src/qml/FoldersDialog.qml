// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Gutter

// Lists the library's folders, with a button to remove each one.
Kirigami.Dialog {
    id: dialog

    signal addRequested()

    title: i18nc("@title:window", "Library Folders")
    preferredWidth: Kirigami.Units.gridUnit * 28
    standardButtons: Kirigami.Dialog.Close
    padding: 0

    customFooterActions: [
        Kirigami.Action {
            icon.name: "folder-new"
            text: i18nc("@action:button", "Add Folder…")
            onTriggered: dialog.addRequested()
        }
    ]

    ListView {
        implicitHeight: Math.max(contentHeight, Kirigami.Units.gridUnit * 4)
        model: Library.folders

        delegate: QQC2.ItemDelegate {
            required property string modelData
            width: ListView.view.width
            hoverEnabled: false
            down: false

            contentItem: RowLayout {
                Kirigami.Icon {
                    source: "folder"
                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    text: modelData
                    elide: Text.ElideMiddle
                }
                QQC2.ToolButton {
                    icon.name: "list-remove"
                    text: i18nc("@action:button", "Remove")
                    display: QQC2.AbstractButton.IconOnly
                    QQC2.ToolTip.text: i18nc("@info:tooltip", "Remove from the library. The files themselves aren't touched.")
                    QQC2.ToolTip.visible: hovered
                    onClicked: Library.removeFolder(modelData)
                }
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 2
            visible: parent.count === 0
            text: i18nc("@info:placeholder", "No folders yet")
        }
    }
}
