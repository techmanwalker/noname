import QtQuick

import Player.LocalLibrary

TabPage {
    id: root

    name: "artists"
    title: qsTr("Artists")
    iconName: "view-media-artist"

    gridMode: true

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
