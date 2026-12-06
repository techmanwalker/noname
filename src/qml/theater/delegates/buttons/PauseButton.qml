import QtQuick

import Player.Primitives
import Player.Presenter

ResizableButton {
    id: root

    icon.name: {
        switch (PlayerPresenter.playbackState) {
            case Playback.State.playing:
                return "media-playback-pause"
            case Playback.State.paused:
            case Playback.State.stopped:
            default:
                return "media-playback-start"
        }
    }

    onClicked: PlayerPresenter.togglePlayPause()
}
