import QtQuick

import Player.Browser
import Player.LocalLibrary
import Player.MediaTypes
import Player.MediaTransforms
import Player.Primitives
import Player.Listings

TabPage {
    id: root

    name: "tracks"
    title: qsTr("Tracks")
    iconName: "library-music-symbolic"

    required property SearchBar searchBarItem

    property list<track> displayedTracks

    placeholderText: qsTr("No tracks in your library.")

    model: displayedTracks
    distribution: MediaCollection.VerticalGrid
    heading: searchBarItem.clearable ? qsTr("Search results") : title

    // libraryChanges.enabled opens once the initial refresh is done
    pullToRefresh: libraryChanges.enabled && !refreshing
    onRefreshRequested: refreshLibrary()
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
}
