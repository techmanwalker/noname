import QtQuick

import Player.Presenter

TabPage {
    name: "playbackhistory"
    title: qsTr ("Recent")
    iconName: "folder-recent-symbolic"

    model: PlaybackHistory

    heading: qsTr("Recently Played")
    itemAt: (row) => PlaybackHistory.itemAt(row)

    placeholderText: qsTr("Each played track will show up here.")
}
