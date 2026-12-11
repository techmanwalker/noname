import QtQuick

import Player.LocalLibrary

TabPage {
    name: "folders"
    title: qsTr("Folders")
    iconName: "folder-symbolic"

    model: LocalLibrary
    itemAt: (row) => LocalLibrary.itemAt(row)
}
