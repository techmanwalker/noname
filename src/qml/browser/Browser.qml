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

    signal requestTheaterMode ()

    readonly property alias vtabsColWidth: vtabsCol.width

    // name -> stack index, generated from the TabPages in activeView: vtabs.<name>
    readonly property alias vtabs: vtabList.indices

    // the TabPage on screen. Every tab is a TabPage, so none needs to be named below
    readonly property var activePage: activeView.children[activeView.currentIndex] ?? null

    // the second page of the active vtab is open
    readonly property bool secondPageOpen: activePage?.secondPageOpen ?? false

    function goBack () { activePage?.back() }

    readonly property alias searching: tracksitem.searching

    // anything the navbar should show its spinner for
    readonly property bool loading: tracksitem.searching || tracksitem.refreshing

    // tracks are being dragged out of the Tracks grid; Esc cancels that (see Main)
    readonly property bool isDraggingTracks: activePage?.isDragging ?? false

    // tracks are being carried out of the Tracks grid, until their drop was delivered
    readonly property bool isCarryingTracks: activePage?.isCarrying ?? false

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

            // each one is a TabPage: declaring it here is all it takes to get its vtab
            Home {}
            Artists {}
            Albums {}
            Playlists {}
            Folders {}
            RecentlyPlayed {}

            Tracks {
                id: tracksitem
                searchBarItem: root.searchBar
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

            dropKeys: root.activePage ? [root.activePage.dragKey] : []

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
