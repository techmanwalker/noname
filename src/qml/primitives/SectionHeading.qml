import QtQuick
import QtQuick.Controls

import Player.Primitives

Loader {
    id: root

    property string text
    property bool editable: false
    property bool editing: false

    signal commit(string oldText, string newText)

    readonly property bool isEditing: root.editable && root.editing

    focus: root.isEditing
    sourceComponent: root.isEditing ? edit : display

    onEditableChanged: {
        if (!root.editable) {
            root.editing = false
        }
    }

    Component {
        id: display

        Label {
            text: root.text
            font.pointSize: Application.font.pointSize * 2.4
            font.bold: true

            TapHandler {
                enabled: root.editable
                onDoubleTapped: {
                    if (root.editable) {
                        root.editing = true
                    }
                }
            }
        }
    }

    Component {
        id: edit

        TextField {
            text: root.text
            font.pointSize: Application.font.pointSize * 2.4
            font.bold: true

            leftPadding: 0
            rightPadding: 0
            topPadding: 0
            bottomPadding: 4

            implicitWidth: Math.max(contentWidth + leftPadding + rightPadding, 40)

            background: Item {
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: Theme.dark.texts.secondaryText
                }
            }

            Component.onCompleted: {
                forceActiveFocus()
                selectAll()
            }

            onAccepted: {
                const oldText = root.text
                const newText = text
                root.editing = false
                root.commit(oldText, newText)
            }

            Keys.onEscapePressed: root.editing = false
        }
    }
}
