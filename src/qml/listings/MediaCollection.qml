pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

import Player.Listings
import Player.MediaTypes
import Player.Primitives

// A container of MediaDelegates. `distribution` says how they are laid out, `card` which
// form they take; the two are independent.
GridView {
    id: root

    enum Distribution { Row, Column, HorizontalGrid, VerticalGrid }

    property int distribution: MediaCollection.Column
    property bool card: distribution !== MediaCollection.Column

    // the axis that scrolls
    readonly property bool horizontal: distribution === MediaCollection.Row
        || distribution === MediaCollection.HorizontalGrid
    // consecutive items sit next to each other, not one below the other
    readonly property bool sideBySide: distribution === MediaCollection.Row
        || distribution === MediaCollection.VerticalGrid

    // ── Metrics ────────────────────────────────────────────────────────────
    property real trackCoverWidth:  card ? Theme.sizes.cardCoverWidth  : Theme.sizes.rowTrackCoverWidth
    property real trackCoverHeight: card ? Theme.sizes.cardCoverHeight : Theme.sizes.rowTrackCoverHeight

    readonly property real trackLateralPadding: Theme.sizes.rowTrackLateralPadding // inside a row-form item

    property real cellSpacing: card ? trackCoverWidth / 12 : 0
    // none across a single line
    readonly property real columnSpacing: distribution === MediaCollection.Column ? 0 : cellSpacing
    readonly property real rowSpacing:    distribution === MediaCollection.Row    ? 0 : cellSpacing

    // Width of a row-form item where the view's width doesn't decide it
    property real rowWidth: 30 * Qt.application.font.pointSize

    readonly property real itemWidth: card ? dummycard.width
        : distribution === MediaCollection.Column ? Math.max(width - rightMargin, 120)
        : rowWidth
    readonly property real itemHeight: card ? dummycard.height : 80

    // A single line is one cell across the whole view
    cellWidth: recountNudge + (distribution === MediaCollection.Column
        ? Math.max(width - rightMargin, itemWidth)
        : itemWidth + columnSpacing)
    cellHeight: distribution === MediaCollection.Row
        ? Math.max(height, itemHeight)
        : itemHeight + rowSpacing

    flow: horizontal ? GridView.FlowTopToBottom : GridView.FlowLeftToRight
    implicitHeight: horizontal && count > 0 ? itemHeight : 0

    // the trailing gutter is cancelled here; the right side also reserves the scrollbar
    rightMargin: (horizontal ? 0 : scrollbar.logicalWidth) - columnSpacing
    bottomMargin: -rowSpacing

    // GridView counts cells per line inside its margins, but a margin change alone doesn't
    // make it count again (forceLayout() neither). A cell size change does
    property int recountNudge: 0
    function recount() : void {
        recountNudge = 1
        recountNudge = 0
    }
    onRightMarginChanged: recount()
    onBottomMarginChanged: recount()

    clip: true

    // Reduce frame drops while scrolling
    displayMarginBeginning: 1000
    displayMarginEnd: 1000

    // ── Appearance ─────────────────────────────────────────────────────────
    property bool lightMode: false
    property bool trackLeftLightMode:  lightMode
    property bool trackRightLightMode: lightMode

    property real scrollBarWidth: Theme.sizes.scrollBarWidth

    // ── Behaviour ──────────────────────────────────────────────────────────
    property int playheadRowIdx: -1
    property bool autoscrollEnabled: false
    property bool draggable: true    // items can be picked up and carried
    property bool reorderable: false // a lone carried item can be moved within the view

    signal trackClicked(var clicked_track) // a container too, when a page lists containers
    signal trackRowClicked(int row)
    signal moveRequested(int from, int to) // committing it is the consumer's job

    property real maxDraggedTracks: 1
    property string dragKey

    property MediaSelection selection: ownSelection
    property SelectionDrag drag: ownDrag

    property alias selectedIndices: ownSelection.indices
    property alias additionalMenuActions: ownSelection.extraActions
    property alias trackAt: ownSelection.trackAt

    readonly property bool isDragging: drag.armed
    readonly property bool isCarrying: drag.active

    readonly property alias wheel: kineticWheel
    readonly property alias autoscroller: scrolling

    KineticWheel {
        id: kineticWheel
        flickable: root
        orientation: root.horizontal ? Qt.Horizontal : Qt.Vertical
    }

    Autoscroller {
        id: scrolling
        view: root
        horizontal: root.horizontal
        // a two-finger gesture doesn't set `moving` until the fingers lift
        userInteracting: root.moving || kineticWheel.active || scrollbar.pressed

        active: root.autoscrollEnabled
        focusIndex: root.playheadRowIdx
        focusPosition: ListView.Beginning
        focusMarginRatio: 0.4
        cooldownMs: Animations.scroll.playlist.cooldown
        paged: true

        // A glide is never restarted mid-way; it finishes and then re-aims
        onFocusFollowed: if (!playheadGlide.running) playheadGlide.start()
    }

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

    SingleMediaItemMove {
        id: rowMove
        view: root
        selectionDrag: root.drag
        enabled: root.reorderable
        lightMode: root.lightMode

        onMoveRequested: (from, to) => {
            root.selection.clear() // selected model rows are raw ints, stale after a move
            root.moveRequested(from, to)
        }
    }

    GhostSpawner {
        selectionDrag: root.drag
        cards: root.card
        dragKey: root.dragKey
        metadataOf: MediaPresentation.metadata
        acceptsDrop: rowMove.willMove

        lightMode: root.lightMode
        leftLightMode:  root.trackLeftLightMode
        rightLightMode: root.trackRightLightMode

        coverWidth: root.trackCoverWidth
        coverHeight: root.trackCoverHeight
        rowWidth: root.itemWidth
        cardColumnSpacing: root.cellSpacing
        cardRowSpacing: root.cellSpacing
    }

    MediaDelegateBackground {
        id: playheadBackground

        parent: root.contentItem // scrolls with the items

        width:  root.itemWidth
        height: root.itemHeight
        visible: root.playheadRowIdx >= 0

        // Where the highlight is, as a model row (fractional while gliding). Its position
        // comes from the view's geometry
        property real row: 0

        // counted as GridView does, inside the margins
        readonly property int perLine: Math.max(1, Math.floor(root.horizontal
            ? (root.height - root.topMargin - root.bottomMargin) / root.cellHeight
            : (root.width - root.leftMargin - root.rightMargin) / root.cellWidth))
        readonly property real fadePadding: root.card ? 0 : Theme.sizes.rowTrackFadePadding

        function cell(index: int): point {
            const along = Math.floor(index / perLine)
            const across = index % perLine
            return root.horizontal ? Qt.point(along * root.cellWidth, across * root.cellHeight)
                                   : Qt.point(across * root.cellWidth, along * root.cellHeight)
        }

        // between two items, so a glide that wraps to another row or column goes diagonally
        readonly property point from: cell(Math.floor(row))
        readonly property point to:   cell(Math.ceil(row))
        readonly property real  part: row - Math.floor(row)

        x: root.originX + (root.horizontal && root.headerItem ? root.headerItem.width : 0)
           + from.x + (to.x - from.x) * part
        y: root.originY + (!root.horizontal && root.headerItem ? root.headerItem.height : 0)
           + from.y + (to.y - from.y) * part

        Component.onCompleted: row = Math.max(root.playheadRowIdx, 0)

        NumberAnimation {
            id: playheadGlide
            target: playheadBackground
            property: "row"
            to: Math.max(root.playheadRowIdx, 0)
            duration: scrolling.duration
            easing.type: scrolling.easing

            onFinished: if (playheadBackground.row !== to) restart()
        }

        playing: true
        lightMode: root.lightMode

        inner_leftstop:   fadePadding           / Math.max(1, width)
        inner_rightstop: (width - fadePadding) / Math.max(1, width)
    }

    delegate: Item {
        id: cell

        required property var model
        required property int index

        width: root.cellWidth
        height: root.cellHeight

        MediaDelegate {
            x: LayoutMirroring.enabled ? root.columnSpacing : 0
            width:  root.itemWidth
            height: root.itemHeight

            item: MediaPresentation.itemOf(root.model, cell.index, cell.model)

            card: root.card
            coverWidth:  root.trackCoverWidth
            coverHeight: root.trackCoverHeight

            lightMode:      root.lightMode
            leftLightMode:  root.trackLeftLightMode
            rightLightMode: root.trackRightLightMode

            showSeparator: !root.card
            selected: root.selection.isSelected(cell.index)
            opacity: root.drag.carries(cell.index) ? 0.4 : 1

            SelectionDrag.Arm   { controller: root.drag; row: cell.index; enabled: root.draggable }
            SelectionDrag.Track { controller: root.drag; row: cell.index; enabled: root.draggable }

            onClicked: {
                root.selection.clear() // a plain click drops the multi-selection
                root.trackClicked(cell.model)
                root.trackRowClicked(cell.index)
            }
            onCtrlClicked: root.selection.toggle(cell.index)
            onRightClicked: root.selection.openMenuFor(cell.index)
        }
    }

    TallestDummyCard {
        id: dummycard
        visible: false

        coverWidth: root.trackCoverWidth
        coverHeight: root.trackCoverHeight
    }

    ScrollBar.vertical: AccessibleScrollBar {
        id: scrollbar
        visible: !root.horizontal && size < 1
        policy: ScrollBar.AsNeeded

        lightMode: root.trackRightLightMode
    }

    // The vertical grid's wider scrollbar; elsewhere it keeps its own defaults
    Binding {
        target: scrollbar
        property: "barWidth"
        value: root.scrollBarWidth
        when: root.distribution === MediaCollection.VerticalGrid
    }
    Binding {
        target: scrollbar
        property: "logicalWidth"
        value: root.scrollBarWidth * 12
        when: root.distribution === MediaCollection.VerticalGrid
    }
}
