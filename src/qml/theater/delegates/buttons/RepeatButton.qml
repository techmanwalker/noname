import QtQuick

import Player.Primitives
import Player.PlayQueue
import Player.Presenter

ResizableButton {
    id: root

    // Map state -> icon
    function getRepeatIcon(mode : int) : string {
        switch (mode) {
            case Repeat.Mode.off: return "media-repeat-none";
            case Repeat.Mode.one: return "media-repeat-single";
            case Repeat.Mode.all: return "media-repeat-all";
            default:              return "question";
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
                case Repeat.Mode.off: return qsTr("Repeat disabled")
                case Repeat.Mode.one: return qsTr("Repeat one")
                case Repeat.Mode.all: return qsTr("Repeat all")
                default:              return ""
            }
        }
    }
}
