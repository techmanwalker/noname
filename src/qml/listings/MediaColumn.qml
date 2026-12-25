pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

import Player.Listings
import Player.Primitives

MediaLinear {
    id: root

    rowSize: Qt.size(Math.max(width - rightMargin, 120), 80)

    property int scrollBarWidth: Theme.sizes.scrollBarWidth

    // expose to Theater
    readonly property int trackInnerSpacing:   trackCoverWidth / 8
    readonly property int trackFadePadding:    Theme.sizes.rowTrackFadePadding
    readonly property int trackLateralPadding: Theme.sizes.rowTrackLateralPadding

    // Right padding reserves space for the scrollbar so it appears
    // to float outside the list content without overlapping it
    rightMargin: scrollbar.logicalWidth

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

    // a reorder inside this list is taken by the list itself, no DropArea answers it
    ghost.acceptsDrop: rowMove.willMove

    ScrollBar.vertical: AccessibleScrollBar {
        id: scrollbar
        policy: ScrollBar.AsNeeded

        lightMode: root.trackRightLightMode
    }
}
