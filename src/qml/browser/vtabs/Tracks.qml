import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

import Player.Browser
import Player.Listings
import Player.LocalLibrary
import Player.MediaTypes
import Player.MediaTransforms
import Player.Presenter
import Player.PlayQueue
import Player.Primitives

ColumnLayout {
    id: root

    required property SearchBar searchBarItem

    property list<track> displayedTracks
    property real searchHighScore: -1

    // Id of the latest request, 0 once it has been answered
    property real pendingSearch: 0
    readonly property bool searching: pendingSearch !== 0

    // a refresh asked for by pulling the grid is in flight
    property bool refreshing: false

    function requestSearch(query: string) {
        if (searching)
            MediaTransforms.cancelSearch(pendingSearch)
        pendingSearch = MediaTransforms.search(query, LocalLibrary)
    }

    function refreshLibrary() {
        if (refreshing)
            return;
        refreshing = true;
        LocalLibrary.refresh(); // QML can't await the QFuture; completion is refreshFinished
    }

    Connections {
        target: MediaTransforms

        function onSearchFinished(requestId, response) {
            if (requestId !== root.pendingSearch) return
            root.searchHighScore = response.highScore
            root.pendingSearch = 0
            root.displayedTracks = response.items
        }
    }

    Connections {
        target: LocalLibrary

        function onRefreshFinished() {
            root.requestSearch("");
            libraryChanges.enabled = true; // start reacting to dataChanged from now on
            target = null; // one-shot: stop listening after the first refresh completes
        }
    }

    // Refreshes asked for by the pull; the initial one is handled above
    Connections {
        target: LocalLibrary
        enabled: root.refreshing

        function onRefreshFinished() {
            root.requestSearch(root.searchBarItem.text);
            root.refreshing = false;
        }
    }

    Connections {
        id: libraryChanges
        target: LocalLibrary
        enabled: false // gated closed until the initial refresh finishes, above

        function onDataChanged() {
            if (root.searchBarItem.text === "") {
                root.requestSearch("");
            }
        }
    }


    SectionHeading {
        id: shortcutsHeading

        text: !root.searchBarItem.clearable ? qsTr("Tracks") : qsTr("Search results")

        Layout.bottomMargin: grid.trackCoverHeight / 16
    }

    Connections {
        target: root.searchBarItem

        function onTextChanged() {
            root.requestSearch(root.searchBarItem.text);
        }
    }

    // soft threshold
    BigThinLabel {
        text: qsTr("The track you are looking for is likely not in your Library.")
        visible: root.searchHighScore > 0 && root.searchHighScore < 85
        opacity: root.searching ? 0 : 1
        topPadding: 5
        bottomPadding: 10
    }

    // true while tracks are being dragged out of the grid (see MediaGrid)
    readonly property alias isDragging: grid.isDragging
    readonly property alias isCarrying: grid.isCarrying

    // what the drag of tracks is tagged with, for a DropArea to listen for
    readonly property alias dragKey: grid.dragKey

    MediaGrid {
        id: grid

        model: root.displayedTracks

        Layout.fillWidth: true
        Layout.fillHeight: true

        reuseItems: true

        // libraryChanges.enabled opens once the initial refresh is done
        pullToRefreshEnabled: libraryChanges.enabled && !root.refreshing
        onRefreshRequested: root.refreshLibrary()

        onTrackClicked: function(clicked_track: track) {
            PlayerPresenter.switchTo(clicked_track.source)
        }

        additionalMenuActions: [
            T.Action {
                text: qsTr("Play all")
                onTriggered: () => PlayQueue.respawnQueue(root.displayedTracks)
            }
        ]
    }
}
