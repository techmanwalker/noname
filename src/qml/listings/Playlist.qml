pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

import Player.Listings
import Player.MediaTypes
import Player.Primitives

AutoscrollListView {
    id: root

    property size rowSize: Qt.size (Math.max(width - rightMargin, 120), 80)

    property bool lightMode: false

    property bool trackLeftLightMode:  lightMode
    property bool trackRightLightMode: lightMode

    property int playheadRowIdx: -1

    // The playing row rests below the top edge by 0.4x its own height
    focusIndex: playheadRowIdx
    focusPosition: ListView.Beginning
    focusMarginRatio: 0.4
    autoscrollCooldownMs: Animations.scroll.playlist.cooldown
    autoscrollPaged: true

    clip: true

    // a drag never makes the ListView "move", so userInteracting is blind to it,
    // and so is a two-finger gesture until the fingers lift
    autoscrollEnabled: !root.drag.armed && !trackpadScroll.active

    KineticWheel { id: trackpadScroll; flickable: root }

    // opt-in: pulling past the start and letting go asks the page to refresh (PullToRefresh)
    property bool pullToRefreshEnabled: false
    signal refreshRequested()

    PullToRefresh {
        flickable: root
        wheel: trackpadScroll
        enabled: root.pullToRefreshEnabled
        lightMode: root.lightMode
        onRefreshRequested: root.refreshRequested()
    }

    property int scrollBarWidth: Theme.sizes.scrollBarWidth

    // expose to Theater
    readonly property int trackCoverWidth:     Theme.sizes.rowTrackCoverWidth
    readonly property int trackCoverHeight:    Theme.sizes.rowTrackCoverWidth
    readonly property int trackInnerSpacing:   trackCoverWidth / 8
    readonly property int trackFadePadding:    Theme.sizes.rowTrackFadePadding
    readonly property int trackLateralPadding: Theme.sizes.rowTrackLateralPadding

    // Right padding reserves space for the scrollbar so it appears
    // to float outside the list content without overlapping it
    rightMargin: scrollbar.logicalWidth

    signal trackClicked(var clicked_track) // a container row too, when a page lists containers
    signal trackRowClicked (int row)

    // This list only reports the gesture; committing the move is the consumer's job.
    signal moveRequested(int from, int to)

    // Most rows a drag carries. 1: a lone row is a reorder, as in the queue.
    property real maxDraggedTracks: 1

    // Tags this list's drags for a DropArea. Empty: nothing takes them.
    property string dragKey

    // The page that hosts the list (TabPage) passes its own gestures; the queue, which has
    // no such page, leaves these unset and gets the list's own.
    property MediaSelection selection: ownSelection
    property SelectionDrag drag: ownDrag

    // Children, not property values: the menu inside needs a visual parent to open in
    MediaSelection {
        id: ownSelection
        model: root.model
    }

    SelectionDrag {
        id: ownDrag
        view: root
        selection: ownSelection
        maxSelectedItems: root.maxDraggedTracks
        cancelSequences: root.dragKey !== "" ? [StandardKey.Cancel] : []
    }

    readonly property bool isDragging: drag.armed
    readonly property bool isCarrying: drag.active

    // the list's own selection, under the names its owner already uses
    property alias selectedIndices: ownSelection.indices
    property alias additionalMenuActions: ownSelection.extraActions
    property alias trackAt: ownSelection.trackAt

    // A lone dragged row is a move; any other number of rows is not
    SingleRowMove {
        id: rowMove
        view: root
        selectionDrag: root.drag
        lightMode: root.lightMode

        onMoveRequested: (from, to) => {
            root.selection.clear() // selected rows are raw ints, stale after a move
            root.moveRequested(from, to)
        }
    }

    // Several dragged rows travel as a ghost playlist. A lone row is SingleRowMove's, and
    // the Loader below already draws it.
    GhostSpawner {
        selectionDrag: root.drag
        cards: false
        dragKey: root.dragKey
        metadataOf: MediaPresentation.metadata

        // a reorder inside this list is taken by the list itself, no DropArea answers it
        acceptsDrop: rowMove.willMove

        lightMode: root.lightMode
        leftLightMode:  root.trackLeftLightMode
        rightLightMode: root.trackRightLightMode

        rowWidth: root.width - root.rightMargin

        coverWidth: root.trackCoverWidth
        coverHeight: root.trackCoverHeight
    }

    // A glide is never restarted mid-way; it finishes and then re-aims (see onFinished below)
    onFocusFollowed: if (!playheadGlide.running) playheadGlide.start()

    MediaDelegateBackground {
        id: playheadBackground

        // Not a content item by default: parent it there so it scrolls with the rows
        parent: root.contentItem

        width:  root.rowSize.width
        height: root.rowSize.height

        // Rides the playhead row in content space. The focus margin brings the row to
        // the pin; where the scroll can't (cooldown, drag, clamped ends) it stays on the row.
        visible: root.playheadRowIdx >= 0

        // Where the highlight is, in rows. It glides toward the playhead row, so everything
        // below derives its pixel position from the list's real geometry.
        property real row: 0

        // Not row * stride: the ListView lays out lazily from the first visible row, so rows
        // removed above the viewport move originY instead of the visible rows.
        y: root.originY + (root.headerItem ? root.headerItem.height : 0)
           + row * (root.rowSize.height + root.spacing)

        Component.onCompleted: row = Math.max(root.playheadRowIdx, 0)

        // Same transition as the scroll, started by the same call (focusFollowed). While the
        // scroll carries the row to the pin, both move by the same amount and the highlight is still.
        NumberAnimation {
            id: playheadGlide
            target: playheadBackground
            property: "row"
            to: Math.max(root.playheadRowIdx, 0)
            duration: root.autoscrollDurationMs
            easing.type: root.autoscrollEasing

            onFinished: if (playheadBackground.row !== to) restart()
        }

        playing: true
        lightMode: root.lightMode

        inner_leftstop:   Theme.sizes.rowTrackFadePadding                       / Math.max(1, playheadBackground.width)
        inner_rightstop: (playheadBackground.width - Theme.sizes.rowTrackFadePadding) / Math.max(1, playheadBackground.width)
    }

    delegate: MediaDelegate {
        id: track

        required property var model
        required property int index

        item: MediaPresentation.itemOf(root.model, index, model)

        width:  root.rowSize.width
        height: root.rowSize.height

        lightMode:      root.lightMode
        leftLightMode:  root.trackLeftLightMode
        rightLightMode: root.trackRightLightMode

        showSeparator: true

        selected: root.selection.isSelected(index)

        opacity: root.drag.carries(index) ? 0.4 : 1

        SelectionDrag.Arm   { controller: root.drag; row: track.index }
        SelectionDrag.Track { controller: root.drag; row: track.index }

        onClicked: {
            root.selection.clear() // a plain click drops the multi-selection
            root.trackClicked(model)
            root.trackRowClicked(index)
        }
        onCtrlClicked: root.selection.toggle(index)
        onRightClicked: root.selection.openMenuFor(index)
    }

    ScrollBar.vertical: AccessibleScrollBar {
        id: scrollbar
        policy: ScrollBar.AsNeeded

        lightMode: root.trackRightLightMode
    }
}
