import QtQuick

import Player.Listings
import Player.LocalLibrary

TabPage {
    id: root

    name: "artists"
    title: qsTr("Artists")
    iconName: "view-media-artist"

    distribution: MediaCollection.VerticalGrid

    placeholderText: qsTr("No artists listed.")
    openedPlaceholderText: qsTr("This artist has no listed tracks in your library.")

    function refresh(): void {
        root.model = LocalLibrary.artists()
    }

    Component.onCompleted: refresh()

    Connections {
        target: LocalLibrary

        function onRefreshFinished(): void {
            root.refresh()
        }
    }
}
