import QtQuick

import Player.Primitives
import Player.PlayQueue

ResizableButton {
    id: root

    icon.name: PlayQueue.shuffle ? "media-playlist-shuffle" : "media-playlist-no-shuffle"

    onClicked: PlayQueue.shuffle = !PlayQueue.shuffle

    Hint {
        visible: root.hovered
        text: PlayQueue.shuffle ? qsTr("Shuffle tracks") : qsTr("No shuffle")
    }
}
