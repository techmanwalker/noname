import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

import Player.Browser
import Player.Listings
import Player.LocalLibrary
import Player.MediaTypes
import Player.MediaFilter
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

    function requestSearch(query: string) {
        if (searching)
            MediaFilter.cancelSearch(pendingSearch)
        pendingSearch = MediaFilter.search(query, LocalLibrary)
    }

    Connections {
        target: MediaFilter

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
        visible: !root.searching && root.searchHighScore > 0 && root.searchHighScore < 85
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

        onTrackClicked: function(clicked_track: track) {
            PlayQueue.switchTo(clicked_track.source)
        }

        additionalMenuActions: [
            T.Action {
                text: qsTr("Play all")
                onTriggered: () => PlayQueue.respawnQueue(root.displayedTracks)
            }
        ]
    }
}
