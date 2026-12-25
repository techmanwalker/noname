pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

import Player.Primitives

// A ListView that follows one row (the "focus" row): whenever focusIndex
// changes it scrolls that row to a fixed spot, unless the user is driving the
// view. Autoscroll stays suspended while they interact and for a cooldown
// after they let go; a change that happened meanwhile is applied once the
// cooldown ends.
//
// Empty space before the first row / after the last one (header, footer) is
// the owner's business: the destination is always resolved by Qt, so it is
// clamped when there is no such space and reaches the exact spot when there is.
ListView {
    id: root

    readonly property bool horizontal: orientation === ListView.Horizontal

    // Row to follow. -1 means "no row": rest at the very beginning of the
    // content, header included.
    property int focusIndex: -1

    // Where the focus row lands. Any ListView.PositionMode that
    // positionViewAtIndex() understands.
    property int focusPosition: ListView.Center

    // Gap between the viewport's edge and the focus row, as a fraction of that row's own
    // height: from the top edge with ListView.Beginning, from the bottom edge with ListView.End.
    property real focusMarginRatio: 0

    // Duration and curve of the scroll transition; owners animating alongside it reuse them
    property int autoscrollDurationMs: Animations.scroll.lyrics.transition
    property int autoscrollEasing: Easing.InOutCubic

    // Idle time after the last user interaction before autoscroll resumes
    property int autoscrollCooldownMs: Animations.scroll.lyrics.cooldown

    property bool autoscrollEnabled: false

    // While the focus changes faster than the scroll transition, don't chase it: the running
    // transition finishes, the focus walks the rows in view, and the view scrolls only when it
    // leaves them. Once the focus has been still for a full transition, it goes back to its spot.
    property bool autoscrollPaged: false

    // The focus is running ahead of the view (paged following)
    property bool racing: false

    // true while the user drives the view (flick, wheel, drag or scrollbar)
    // a two-finger gesture doesn't set `moving` until the fingers lift
    readonly property bool userInteracting:
        moving || trackpadScroll.active
        || ((horizontal ? root.ScrollBar.horizontal : root.ScrollBar.vertical)?.pressed ?? false)

    KineticWheel { id: trackpadScroll; flickable: root; orientation: root.orientation }
    readonly property alias wheel: trackpadScroll

    readonly property bool autoscrollAllowed:
        autoscrollEnabled && !userInteracting && !cooldownTimer.running

    // Scrolls to the focus row regardless of cooldown and interaction. For
    // programmatic jumps (seek, click) that are not autoscroll events.
    // animated = false jumps instead: for when the view appears or is resized,
    // where the previous contentY is stale and must never be seen
    function scrollToFocus(animated = true) : void {
        scrollToFocusAt(focusPosition, animated)
    }

    function scrollToFocusAt(position : int, animated = true) : void {
        if (focusIndex >= count)
            return

        racing = false

        // Row sizes may have just changed (a highlight moved); resolve against settled geometry
        forceLayout()

        const from = horizontal ? contentX : contentY

        // No focus row: rest at the very top, so whatever the header holds is
        // what's on screen.
        if (focusIndex < 0)
            positionViewAtBeginning()
        else
            positionViewAtIndex(focusIndex, position)

        // Qt resolved (and clamped) the destination: read it back
        let to = horizontal ? contentX : contentY

        // The margin is the only thing Qt can't resolve. Next to either end
        // with no empty space left to scroll into, Qt's clamped position is
        // already the right one and the margin can't be honored. Anywhere
        // else, including ends padded by a header/footer, offset the row by
        // a fraction of its own extent. positionViewAtIndex() instantiates the
        // target delegate, so it can be queried right after.
        const atEitherEnd = horizontal ? atXBeginning || atXEnd : atYBeginning || atYEnd
        if (focusMarginRatio > 0 && focusIndex >= 0 && !atEitherEnd) {
            const item = itemAtIndex(focusIndex)
            const extent = item ? (horizontal ? item.width : item.height) : 0
            if (position === ListView.Beginning)
                to -= focusMarginRatio * extent
            else if (position === ListView.End)
                to += focusMarginRatio * extent
        }

        if (!animated) {
            scrollAnimation.stop()
            setScrollPosition(to)
            return
        }

        setScrollPosition(from)

        scrollAnimation.to = to
        scrollAnimation.restart()
    }

    function setScrollPosition(position : real) : void {
        if (horizontal)
            contentX = position
        else
            contentY = position
    }

    // Scrolls to the focus row only if autoscroll is currently allowed
    function autoscroll() : void {
        if (autoscrollAllowed)
            scrollToFocus()
    }

    NumberAnimation {
        id: scrollAnimation
        target: root
        property: root.horizontal ? "contentX" : "contentY"
        duration: root.autoscrollDurationMs
        easing.type: root.autoscrollEasing

        onFinished: if (root.racing) Qt.callLater(root.settleFocus)
    }

    // Applies the scroll deferred while the user was interacting, once they
    // have been idle long enough.
    Timer {
        id: cooldownTimer
        interval: root.autoscrollCooldownMs
        onTriggered: if (root.autoscrollEnabled) root.scrollToFocus()
    }

    onUserInteractingChanged: {
        if (userInteracting) {
            // yield to the user immediately, and make sure the timer can't
            // fire a scroll in the middle of their gesture
            scrollAnimation.stop()
            cooldownTimer.stop()
        } else {
            cooldownTimer.restart()
        }
    }

    // Toggling restarts the cooldown, so the view settles (e.g. after the
    // owner adds or removes header/footer space) before it scrolls.
    onAutoscrollEnabledChanged: cooldownTimer.restart()

    // Emitted in the turn the view acts on a focus change, right before any scroll starts.
    // Owners animating alongside the scroll start theirs here, so both begin on the same frame.
    signal focusFollowed()

    function followFocus() : void {
        focusFollowed()

        if (!autoscrollPaged) {
            autoscroll()
            return
        }

        settleTimer.restart()
        if (scrollAnimation.running)
            racing = true       // let it finish; settleFocus takes over from there

        if (racing)
            settleFocus()
        else
            autoscroll()
    }

    // Whether the focus row is entirely out of the viewport
    function focusOffscreen() : bool {
        const item = itemAtIndex(focusIndex)
        if (!item)
            return true
        return horizontal
            ? item.x + item.width <= contentX || item.x >= contentX + width
            : item.y + item.height <= contentY || item.y >= contentY + height
    }

    // The row in the middle of the viewport, or the one after the gap that is there
    function middleIndex() : int {
        const x = horizontal ? contentX + width / 2 : 0
        const y = horizontal ? 0 : contentY + height / 2
        const index = indexAt(x, y)
        return index >= 0 ? index : indexAt(x + (horizontal ? spacing : 0), y + (horizontal ? 0 : spacing))
    }

    // What a racing focus gets: nothing while it stays in view, a scroll when it leaves
    // it, its spot once it has been still for a full transition
    function settleFocus() : void {
        if (!racing || !autoscrollAllowed || scrollAnimation.running)
            return              // a finishing scroll calls back

        const still = !settleTimer.running
        if (!still && !focusOffscreen())
            return

        // Back at its spot, or paged to the side it left through: a focus that left upwards
        // lands at the bottom margin, so it has rows above it to walk through
        if (still)
            scrollToFocus()
        else
            scrollToFocusAt(focusIndex < middleIndex() ? ListView.End : focusPosition)

        racing = !still         // left the view mid-race, or back at its spot
    }

    Timer {
        id: settleTimer
        interval: root.autoscrollDurationMs
        onTriggered: root.settleFocus()
    }

    onFocusIndexChanged: Qt.callLater(followFocus)

    Component.onCompleted: Qt.callLater(autoscroll)
}
