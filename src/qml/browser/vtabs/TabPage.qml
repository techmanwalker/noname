import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

import Player.Listings
import Player.MediaTypes
import Player.PlayQueue
import Player.Presenter
import Player.Primitives

// A vtab of Browser's stack. It lists `model` in the tab's `distribution`. A click on
// a container (artist, album, playlist, folder) opens a second page with its tracks; a click
// on a track plays it. Heading, selection, drag, "Play all" and the scrollbars live here, so
// a tab only says what it lists. Without a model it is a plain page: the heading, then
// whatever is declared inside.
ColumnLayout {
    id: root

    // Key in Browser.vtabs (browser.vtabs.<name>): stable, never translated
    required property string name

    // Button label. Must be a qsTr("literal") at the declaration site,
    // lupdate only extracts string literals
    required property string title

    property string iconName

    // What the first page lists: media values (a JS list) or an item model
    property var model
    readonly property bool listsModel: model !== undefined && model !== null

    // How a row becomes its media value. Item models override it, like MediaSelection.trackAt
    property var itemAt: (row) => root.model[row]

    property int distribution: MediaCollection.Column

    // Shown on the first and second page when it has nothing to list
    property string placeholderText
    property string openedPlaceholderText

    // The first page's heading. Follows the tab's title unless the tab says otherwise
    property string heading: title
    property real headingGap: Theme.sizes.cardCoverHeight / 16

    // What a click on a track does, given the list it was clicked in
    property var playTrack: (track, siblings) => PlayerPresenter.switchTo(track.source)

    // Entries for the context menu of the first page's rows, after "Play all"
    property list<T.Action> menuActions

    // The open container's name can be edited in the heading; renaming it is the tab's job
    property bool renamable: false
    signal renameRequested(string oldName, string newName)

    // Opt-in: pulling past the start of the first page and letting go
    property bool pullToRefresh: false
    signal refreshRequested()

    // Tags this page's drags, for the minibar's DropArea
    readonly property string dragKey: "noname/tracks"

    // Ghosts of a drag are cut to this many items; the whole selection still travels
    readonly property real maxDraggedItems: distribution === MediaCollection.Column ? 5 : Infinity

    // The container whose tracks the second page lists
    property var opened: null
    property string openedTitle // plain state, so that the heading's `text` stays a binding
    readonly property bool secondPageOpen: opened !== null

    readonly property bool isDragging: firstPage.drag.armed  || secondPage.drag.armed
    readonly property bool isCarrying: firstPage.drag.active || secondPage.drag.active

    // First page's selection, as media values
    readonly property alias selectedItems: firstPage.selectedItems
    function clearSelection(): void { firstPage.selection.clear() }

    function open(container): void {
        openedTitle = MediaPresentation.title(container)
        opened = container
    }

    // What the back button does, wherever the tab is: leave the second page
    function back(): void {
        opened = null
        secondPage.selection.clear()
    }

    default property alias content: extras.data

    RowLayout {
        Layout.fillWidth: true
        Layout.bottomMargin: root.headingGap

        SectionHeading {
            editable: root.renamable && root.secondPageOpen
            text: root.secondPageOpen ? root.openedTitle : root.heading

            onCommit: (oldName, newName) => {
                if (oldName === newName)
                    return
                root.renameRequested(oldName, newName)
                root.openedTitle = newName
            }
        }

        Item { Layout.fillWidth: true }

        /*
        ResizableButton {
            visible: root.listsModel
            readonly property bool column: root.distribution === MediaCollection.Column
            iconName: column ? "view-grid" : "view-list-details"
            text: column ? qsTr("Grid") : qsTr("List")
            onClicked: root.distribution = column ? MediaCollection.VerticalGrid : MediaCollection.Column
            }*/
    }

    // what a tab puts between its heading and its pages (Home's shortcuts, a search hint)
    ColumnLayout {
        id: extras
        visible: children.length > 0
        Layout.fillWidth: true
        Layout.fillHeight: !root.listsModel
    }

    StackLayout {
        visible: root.listsModel
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true

        currentIndex: root.secondPageOpen ? 1 : 0

        Listing {
            id: firstPage
            items: root.model
            itemAt: root.itemAt
            placeholderText: root.placeholderText
            extras: root.menuActions
            refreshable: true
        }

        Listing {
            id: secondPage
            items: root.opened ? root.opened.tracks : []
            itemAt: (row) => root.opened.tracks[row]
            placeholderText: root.openedPlaceholderText
            open: root.secondPageOpen // a fresh view, scrolled to the top, on every opening
        }
    }

    // One page: a list or a grid of `items`, with the gestures that go with it
    component Listing: Item {
        id: listing

        required property var items
        required property var itemAt
        property string placeholderText
        property list<T.Action> extras
        property bool refreshable: false
        property bool open: true

        readonly property bool hasItems: items !== undefined && items !== null
        readonly property alias selection: sel
        readonly property alias drag: dragger
        readonly property var selectedItems: sel.indices.map(row => listing.itemAt(row))

        function activate(row: int): void {
            const item = listing.itemAt(row)
            if (item.tracks !== undefined)
                root.open(item)
            else
                root.playTrack(item, listing.items)
        }

        // every track of the page, containers flattened; typed, so respawnQueue's overload is unambiguous
        function allTracks(): var {
            const rows = []
            for (let row = 0; row < view.item.count; ++row)
                rows.push(listing.itemAt(row))
            return MediaType.tracksOf(rows)
        }

        MediaSelection {
            id: sel
            model: listing.items
            trackAt: listing.itemAt

            // a container stands for all of its tracks, flattened in order
            sourcesOf: (row) => {
                const out = []
                MediaType.tracksOf([listing.itemAt(row)]).forEach(t => out.push(t.source))
                return out
            }

            extraActions: {
                const actions = [playAll]
                for (let i = 0; i < listing.extras.length; ++i)
                    actions.push(listing.extras[i])
                return actions
            }
        }

        T.Action {
            id: playAll
            text: qsTr("Play all")
            onTriggered: PlayQueue.respawnQueue(listing.allTracks())
        }

        SelectionDrag {
            id: dragger
            view: view.item
            selection: sel
            maxSelectedItems: root.maxDraggedItems
            cancelSequences: [StandardKey.Cancel]
        }

        Loader {
            id: view
            anchors.fill: parent
            active: listing.open && listing.hasItems
            sourceComponent: MediaCollection {
                distribution: root.distribution
                model: listing.items
                selection: sel
                drag: dragger
                dragKey: root.dragKey
                reuseItems: root.distribution === MediaCollection.VerticalGrid

                // only a column autoscrolls
                autoscrollEnabled: root.distribution === MediaCollection.Column && !dragger.armed

                onTrackRowClicked: (row) => listing.activate(row)
            }
        }

        BigThinLabel {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter

            visible: view.item?.count === 0
            text: listing.placeholderText
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
        }

        // Lays itself over the view (see its `parent`); the views know nothing of refreshing
        PullToRefresh {
            flickable: view.item
            wheel: view.item ? view.item.wheel : null
            enabled: listing.refreshable && root.pullToRefresh
            onRefreshRequested: root.refreshRequested()
        }
    }
}
