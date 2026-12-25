import QtQuick

import Player.Listings
import Player.LocalLibrary

TabPage {
    id: root

    name: "albums"
    title: qsTr("Albums")
    iconName: "media-album-cover"

    distribution: MediaCollection.VerticalGrid

    placeholderText: qsTr("No albums listed.")
    openedPlaceholderText: qsTr("No tracks belong to this album.")

    function refresh(): void {
        root.model = LocalLibrary.albums()
    }

    Component.onCompleted: refresh()

    Connections {
        target: LocalLibrary

        function onRefreshFinished(): void {
            root.refresh()
        }
    }
}
