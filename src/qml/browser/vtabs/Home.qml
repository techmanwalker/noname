import QtQuick

import Player.Listings
import Player.LocalLibrary

TabPage {
    name: "home"
    title: qsTr("Home")
    iconName: "user-home-symbolic"

    heading: qsTr("Shortcuts")

    model: ShortcutsList
    distribution: MediaCollection.Row

    itemAt: (row) => ShortcutsList.itemAt(row)
}
