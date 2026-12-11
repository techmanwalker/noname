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
    property var artists

    // expose to Theater
    property real trackInnerSpacing: Theme.sizes.rowTrackCoverWidth / 8
    property real trackFadePadding: 10
    property real trackLateralPadding: 15

    // to display the tracklist, title and more
    property artist selectedArtist

    signal backButtonClicked_r () // from top to down in the hierarchy, marked

    function refresh () : void {
        root.artists = LocalLibrary.artists()
    }

    onBackButtonClicked_r: {
        al_stack.currentIndex = 0
    }

    readonly property bool anArtistIsOpen: al_stack.currentIndex === 1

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
              ? qsTr("Artists")
              : (root.selectedArtist.title.length > 0
                 ? root.selectedArtist.title
                 : qsTr("Unknown Artist"))
    }


    StackLayout {
        id: al_stack
        Layout.fillWidth: true
        Layout.fillHeight: true

        // playlist of playlists
        MediaGrid {
            id: artists_grid

            model: root.artists

            Layout.fillWidth: true
            Layout.fillHeight: true

            reuseItems: true

            // libraryChanges.enabled opens once the initial refresh is done
            // pullToRefreshEnabled: libraryChanges.enabled && !root.refreshing
            onRefreshRequested: root.refresh()

            onTrackClicked: function(clicked_artist: artist) {
                root.selectedArtist = clicked_artist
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
            model: root.selectedArtist.tracks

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
