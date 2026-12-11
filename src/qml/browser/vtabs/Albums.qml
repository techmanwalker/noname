pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Templates as T

import Player.Primitives
import Player.Listings
import Player.Presenter
import Player.LocalLibrary
import Player.PlayQueue
import Player.MediaTypes

ColumnLayout {
    id: root
    property var albums

    // expose to Theater
    property real trackInnerSpacing: Theme.sizes.rowTrackCoverWidth / 8
    property real trackFadePadding: 10
    property real trackLateralPadding: 15

    // to display the tracklist, title and more
    property album selectedAlbum

    signal backButtonClicked_r () // from top to down in the hierarchy, marked

    function refresh () : void {
        root.albums = LocalLibrary.albums()
    }

    onBackButtonClicked_r: {
        al_stack.currentIndex = 0
    }

    readonly property bool anAlbumIsOpen: al_stack.currentIndex === 1

    Component.onCompleted: { root.refresh() }

    Connections {
        target: LocalLibrary

        function onRefreshFinished () : void {
            root.refresh()
        }
    }

    SectionHeading {
        id: shortcutsHeading

        text: al_stack.currentIndex === 0
              ? qsTr("Albums")
              : (root.selectedAlbum.title.length > 0
                 ? root.selectedAlbum.title
                 : qsTr("Unknown Album"))
    }


    StackLayout {
        id: al_stack
        Layout.fillWidth: true
        Layout.fillHeight: true

        // playlist of playlists
        MediaGrid {
            id: albums_grid

            model: root.albums

            Layout.fillWidth: true
            Layout.fillHeight: true

            reuseItems: true

            // libraryChanges.enabled opens once the initial refresh is done
            // pullToRefreshEnabled: libraryChanges.enabled && !root.refreshing
            onRefreshRequested: root.refresh()

            onTrackClicked: function(clicked_album: album) {
                root.selectedAlbum = clicked_album
                al_stack.currentIndex = 1
            }

            /*
            additionalMenuActions: [
                T.Action {
                    text: qsTr("Play all")
                    onTriggered: () => PlayQueue.respawnQueue(root.displayedTracks)
                }
            ]
            */
        }

        MediaGrid {
            id: grid
            model: root.selectedAlbum.tracks

            reuseItems: true

            onTrackClicked: function(clicked_track: track) {
                PlayerPresenter.switchTo(clicked_track.source)
            }

            additionalMenuActions: [
                T.Action {
                    text: qsTr("Play all")
                    onTriggered: () => PlayQueue.respawnQueue(grid.model)
                }
            ]
        }
    }
}
