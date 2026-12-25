import QtQuick

import Player.Listings
import Player.Primitives

MediaLinear {
    id: root

    orientation: ListView.Horizontal
    spacing: trackCoverWidth / 12

    rowSize: Qt.size(dummycard.width, dummycard.height)
    implicitHeight: count > 0 ? rowSize.height : 0

    draggable: false
    autoscrollEnabled: false // otherwise it rewinds to the start after the user scrolls

    TallestDummyCard {
        id: dummycard
        visible: false

        coverWidth: root.trackCoverWidth
        coverHeight: root.trackCoverHeight
    }
}
