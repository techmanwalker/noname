import QtQuick
import QtQuick.Layouts

import Player.Browser
import Player.Theater
import Player.Presenter
import Player.PlayQueue
import Player.Primitives

RowLayout {
    id: root

    required property SearchBar searchBar

    property alias activeVtab: activeView.currentIndex

    signal backButtonClicked_r () // notify, don't drive directly
    signal requestTheaterMode ()

    readonly property alias vtabsColWidth: vtabsCol.width

    // name -> stack index, generated from the TabPages in activeView: vtabs.<name>
    readonly property alias vtabs: vtabList.indices

    readonly property bool aPlaylistIsOpen:  activeVtab === vtabs.playlists && playlistsitem.aPlaylistIsOpen
    readonly property bool aDirectoryIsOpen: activeVtab === vtabs.folders   && foldersitem.aDirectoryIsOpen
    readonly property bool anArtistIsOpen:   activeVtab === vtabs.artists   && artistsitem.anArtistIsOpen
    readonly property bool anAlbumIsOpen:    activeVtab === vtabs.albums    && albumsitem.anAlbumIsOpen

    readonly property alias searching: tracksitem.searching

    // anything the navbar should show its spinner for
    readonly property bool loading: tracksitem.searching || tracksitem.refreshing

    // tracks are being dragged out of the Tracks grid; Esc cancels that (see Main)
    readonly property bool isDraggingTracks: tracksitem.isDragging || playlistsitem.isDragging

    // tracks are being carried out of the Tracks grid, until their drop was delivered
    readonly property bool isCarryingTracks: tracksitem.isCarrying || playlistsitem.isCarrying

    // Vertical tabs switch and window decorations for bigscreen
    ColumnLayout {
        id: vtabsCol

        Layout.minimumHeight: 0

        Layout.bottomMargin: nowplayingbar.Layout.bottomMargin

        ArrangementList {
            id: vtabList

            Layout.alignment: Qt.AlignTop

            Layout.minimumHeight: 0

            stack: activeView
        }

        Item {
            Layout.fillHeight: true
        }

        Column {
            Layout.alignment: Qt.AlignBottom

            VTabButton {
                iconName: "view-fullscreen"
                text: qsTr("Theater mode")

                onClicked: root.requestTheaterMode()
            }
        }
    }

    // This page heading and browsing
    ColumnLayout {
        id: rightCol

        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 0

        StackLayout {
            id: activeView

            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 0
            clip: true

            Component.onCompleted: currentIndex = root.vtabs.tracks

            TabPage {
                name: "home"
                title: qsTr("Home")
                iconName: "user-home-symbolic"

                Home {
                    id: homeitem
                    anchors.fill: parent
                }
            }

            TabPage {
                name: "artists"
                title: qsTr("Artists")
                iconName: "view-media-artist"

                Artists {
                    id: artistsitem
                    anchors.fill: parent
                }
            }

            TabPage {
                name: "albums"
                title: qsTr("Albums")
                iconName: "media-album-cover"

                Albums {
                    id: albumsitem
                    anchors.fill: parent
                }
            }

            TabPage {
                name: "playlists"
                title: qsTr("Playlists")
                iconName: "view-media-playlist"

                Playlists {
                    id: playlistsitem
                    anchors.fill: parent
                }
            }

            TabPage {
                name: "folders"
                title: qsTr("Folders")
                iconName: "folder-symbolic"

                Folders {
                    id: foldersitem
                    anchors.fill: parent
                }
            }

            TabPage {
                name: "tracks"
                title: qsTr("Tracks")
                iconName: "library-music-symbolic"

                Tracks {
                    id: tracksitem
                    anchors.fill: parent
                    searchBarItem: root.searchBar
                }
            }

            Connections {
                target: root
                function onBackButtonClicked_r () {
                    switch (root.activeVtab) {
                        case root.vtabs.playlists:
                            playlistsitem.backButtonClicked_r();
                            break;
                        case root.vtabs.folders: {
                            foldersitem.backButtonClicked_r();
                            break
                        }
                        case root.vtabs.artists: {
                            artistsitem.backButtonClicked_r();
                            break
                        }
                        case root.vtabs.albums: {
                            albumsitem.backButtonClicked_r();
                            break
                        }
                    }

                }
            }
        }

        // The only place that takes a drop of tracks: it owns its DropArea. Anywhere else
        // there is none, so the drop reports Qt.IgnoreAction and the ghosts play "rejected".
        MinibarPlayer {
            id: nowplayingbar

            Layout.topMargin: 10
            Layout.bottomMargin: Layout.topMargin

            Layout.fillWidth: true
            Layout.rightMargin: Theme.sizes.scrollBarWidth * 6

            // this match may explain why this drifts below the window when it is too small
            Layout.preferredHeight: implicitHeight

            stateModel: PlayerPresenter

            dropKeys: [tracksitem.dragKey, playlistsitem.dragKey]

            // Up while tracks are carried (so there is a target even with nothing loaded, and
            // it stays until the drop was delivered) and until a drop into an empty queue
            // has its tracks on it (batchAppend is asynchronous).
            visible: stateModel.isMediaLoaded
                || PlayQueue.count > 0
                || root.isCarryingTracks
                || nowplayingbar.isAcceptingADrop

            showDropHereBanner: root.isCarryingTracks || containsDrag

            onMetadataClicked: root.requestTheaterMode() // clicking cover and metadata also opens theater mode
        }

    }
}
