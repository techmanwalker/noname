import QtQuick
import QtQuick.Layouts

import Player.Listings
import Player.LocalLibrary
import Player.Presenter

TabPage {
    name: "home"
    title: qsTr("Home")
    iconName: "user-home-symbolic"

    heading: qsTr("Shortcuts")
    headingGap: shortcutsList.trackCoverHeight / 16

    MediaCollection {
        id: shortcutsList
        model: ShortcutsList

        distribution: MediaCollection.Row
        draggable: false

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
