import QtQuick

import Player.Primitives
import Player.PlayQueue

ResizableButton {
    id: root

    // Map state -> icon
    function getRepeatIcon(mode : int) : string {
        switch (mode) {
            case PlayQueue.RepeatMode.off: return "media-repeat-none";
            case PlayQueue.RepeatMode.one: return "media-repeat-single";
            case PlayQueue.RepeatMode.all: return "media-repeat-all";
            default:                       return "question";
        }
    }

    // Assign icon dynamically
    icon.name: getRepeatIcon(PlayQueue.repeat)

    // Cyclical rotation logic
    onClicked: PlayQueue.cycleRepeatMode();

    // Hovered tooltip
    Hint {
        visible: root.hovered
        text: {
            switch (PlayQueue.repeat) {
                case PlayQueue.RepeatMode.off: return qsTr("Repeat disabled")
                case PlayQueue.RepeatMode.one: return qsTr("Repeat one")
                case PlayQueue.RepeatMode.all: return qsTr("Repeat all")
            }
        }
    }
}
