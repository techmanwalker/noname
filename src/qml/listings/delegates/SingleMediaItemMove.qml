pragma ComponentBehavior: Bound

import QtQuick

// What a SelectionDrag means in a MediaCollection whose items can be reordered: carrying
// exactly one item and releasing it over another moves it. Carrying any other number of
// items is not a reorder, so nothing is tracked, drawn or reported for it.
//
// This only reports the gesture; committing the move is the consumer's job.
// (An Item only so that it can hold children; it has no geometry and draws nothing itself.)
Item {
    id: root

    required property MediaCollection view
    required property SelectionDrag selectionDrag

    // Colors the drop marker
    property bool lightMode: false

    // Where the item would be put, in model rows: `from` is the carried item's, `to` is
    // that of the item it was released over.
    signal moveRequested(int from, int to)

    // A single item is being dragged
    readonly property bool moving: enabled && selectionDrag.active && selectionDrag.rows.length === 1

    // Model row of the item under the pointer while moving, -1 when none
    readonly property int overRow: {
        if (!moving)
            return -1

        const p = view.mapFromItem(null, selectionDrag.pointer.x, selectionDrag.pointer.y)
        // a single row or column ignores where the pointer is across it
        const x = view.contentX + (view.distribution === MediaCollection.Column ? 0 : p.x)
        const y = view.contentY + (view.distribution === MediaCollection.Row ? 0 : p.y)
        const row = view.indexAt(x, y)
        if (row >= 0)
            return row

        // past the last item is a legal drop: it means "to the end"
        const last = view.itemAtIndex(view.count - 1)
        if (!last)
            return -1
        const past = view.horizontal
            ? x >= last.x + last.width || (x >= last.x && y >= last.y + last.height)
            : y >= last.y + last.height || (y >= last.y && x >= last.x + last.width)
        return past ? view.count - 1 : -1
    }

    // Releasing now would move the item. Also what tells the ghosts the drop is accepted.
    readonly property bool willMove:
        moving && overRow >= 0 && overRow !== (selectionDrag.rows[0] ?? -1)

    Connections {
        target: root.selectionDrag

        function onReleased(): void {
            if (root.willMove)
                root.moveRequested(root.selectionDrag.rows[0], root.overRow)
        }
    }

    // Drop marker. Moving forward lands after the target item, moving back lands before it,
    // matching move_item's "ends up at dest's model row" semantics.
    Rectangle {
        parent: root.view // overlay on the viewport, not inside the scrolling content
        z: 10

        readonly property Item target: root.overRow >= 0 ? root.view.itemAtIndex(root.overRow) : null
        readonly property int from: root.selectionDrag.rows[0] ?? -1

        readonly property bool after: from < root.overRow
        readonly property bool upright: root.view.sideBySide

        visible: target !== null && root.overRow !== from
        width:  upright ? 2 : root.view.itemWidth
        height: upright ? root.view.itemHeight : 2
        x: target
            ? target.x - root.view.contentX + (upright && after ? root.view.itemWidth : 0) - (upright ? width / 2 : 0)
            : 0
        y: target
            ? target.y - root.view.contentY + (!upright && after ? root.view.itemHeight : 0) - (upright ? 0 : height / 2)
            : 0

        color: root.lightMode ? "black" : "white" // swap for your Theme color
    }
}
