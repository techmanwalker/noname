import QtQuick
import QtQuick.Templates as T

import Player.LocalLibrary
import Player.PlayQueue
import Player.Presenter

TabPage {
    id: root

    name: "playlists"
    title: qsTr("Playlists")
    iconName: "view-media-playlist"

    model: PlaylistsList
    itemAt: (row) => PlaylistsList.itemAt(row)

    placeholderText: qsTr("No saved playlists. Create one by saving your current play queue as a playlist.")
    openedPlaceholderText: qsTr("This playlist is empty.")

    renamable: true
    onRenameRequested: (oldName, newName) => PlaylistsList.renamePlaylist(oldName, newName)

    pullToRefresh: !refreshing
    onRefreshRequested: refreshPlaylists()

    // a refresh asked for by pulling the list is in flight
    property bool refreshing: false

    function refreshPlaylists() {
        if (refreshing)
            return;
        refreshing = true;
        PlaylistsList.refresh(); // QML can't await the QFuture; completion is refreshFinished
    }

    Connections {
        target: PlaylistsList
        enabled: root.refreshing

        function onRefreshFinished() { root.refreshing = false }
    }

    // a click on a track plays its playlist from there, not just the track
    playTrack: (track, siblings) => {
        PlayQueue.respawnQueue(siblings)
        PlayerPresenter.switchToRow(PlayQueue.findBySource(track.source).row)
    }

    menuActions: [
        T.Action {
            text: qsTr("Delete playlist(s)", "in the tab that displays your Playlists", root.selectedItems.length)

            onTriggered: {
                PlaylistsList.deletePlaylists(root.selectedItems.map(playlist => playlist.title))

                // the model resets after the refresh, so the selected rows no longer mean anything
                root.clearSelection()
            }
        }
    ]
}
