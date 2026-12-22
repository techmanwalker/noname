import QtQuick

import Player.LocalLibrary

TabPage {
    name: "folders"
    title: qsTr("Folders")
    iconName: "folder-symbolic"

    model: LocalLibrary
    itemAt: (row) => LocalLibrary.itemAt(row)

    placeholderText: qsTr("No music directories set up. List your music directories paths in file %1")
        .arg(LocalLibrary.knownMusicDirectoriesListPath())
    openedPlaceholderText: qsTr("This directory does not contain any track.")
}
