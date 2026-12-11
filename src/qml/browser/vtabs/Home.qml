import QtQuick
import QtQuick.Layouts

import Player.Listings
import Player.LocalLibrary
import Player.Primitives
import Player.Presenter

ColumnLayout {
    id: root

    SectionHeading {
        id: shortcutsHeading

        text: qsTr("Shortcuts")

        Layout.bottomMargin: shortcutsList.shortcutCoverHeight / 16
    }

    Shortcuts {
        id: shortcutsList
        model: ShortcutsList

        Layout.fillWidth: true

        onTrackClicked: (track) => {
            PlayerPresenter.switchTo(track.source)
        }
    }

    // absorb spacer
    Item {
        Layout.fillHeight: true
    }
}
