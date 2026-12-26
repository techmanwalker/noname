pragma ComponentBehavior: Bound

import QtQuick

import Player.Primitives

// Keeps one item (the "focus" one) of a ListView or GridView at a fixed spot: whenever
// focusIndex changes it scrolls there, unless the user is driving the view. It stays
// suspended while they interact and for a cooldown after they let go; a change that
// happened meanwhile is applied once the cooldown ends.
// (An Item only so that it can hold children; it has no geometry and draws nothing itself.)
Item {
    id: root

    required property Flickable view
    required property bool horizontal       // the axis the view scrolls along
    required property bool userInteracting  // only the view's owner knows all its inputs

    property bool active: false

    // -1: rest at the very beginning of the content, header included
    property int focusIndex: -1

    // Any PositionMode that positionViewAtIndex() understands
    property int focusPosition: ListView.Center

    // Gap between the viewport's leading/trailing edge and the focus item, as a fraction
    // of that item's extent, with ListView.Beginning/End
    property real focusMarginRatio: 0

    property int duration: Animations.scroll.lyrics.transition
    property int easing: Easing.InOutCubic
    property int cooldownMs: Animations.scroll.lyrics.cooldown

    // While the focus changes faster than the transition, don't chase it: the focus walks
    // the items in view and the view scrolls only when it leaves them
    property bool paged: false
    property bool racing: false

    // Also jump back to the focus when the view itself is resized, populated or first shown
    property bool pinned: false

    readonly property bool allowed: active && !userInteracting && !cooldownTimer.running

    // Emitted right before acting on a focus change, so owners can animate alongside
    signal focusFollowed()

    // Regardless of cooldown and interaction; animated = false jumps
    function scrollToFocus(animated = true) : void {
        scrollToFocusAt(focusPosition, animated)
    }

    function scrollToFocusAt(position : int, animated = true) : void {
        if (focusIndex >= view.count)
            return

        racing = false
        view.forceLayout()

        const from = horizontal ? view.contentX : view.contentY

        if (focusIndex < 0)
            view.positionViewAtBeginning()
        else
            view.positionViewAtIndex(focusIndex, position)

        // Qt resolved (and clamped) the destination: read it back
        let to = horizontal ? view.contentX : view.contentY

        // The margin is the only thing Qt can't resolve, and only away from the ends
        const atEitherEnd = horizontal ? view.atXBeginning || view.atXEnd
                                       : view.atYBeginning || view.atYEnd
        if (focusMarginRatio > 0 && focusIndex >= 0 && !atEitherEnd) {
            const item = view.itemAtIndex(focusIndex)
            const extent = item ? (horizontal ? item.width : item.height) : 0
            if (position === ListView.Beginning)
                to -= focusMarginRatio * extent
            else if (position === ListView.End)
                to += focusMarginRatio * extent
        }

        if (!animated) {
            animation.stop()
            setScrollPosition(to)
            return
        }

        setScrollPosition(from)
        animation.to = to
        animation.restart()
    }

    // The owner jumped somewhere on purpose (e.g. a seek): follow, despite any cooldown
    function followJump() : void {
        cooldownTimer.stop()
        autoscroll()
    }

    // The view itself changed, not the focus: jump back into place
    function reposition() : void {
        if (pinned && active)
            scrollToFocus(false)
    }

    function setScrollPosition(position : real) : void {
        if (horizontal)
            view.contentX = position
        else
            view.contentY = position
    }

    function autoscroll() : void {
        if (allowed)
            scrollToFocus()
    }

    function followFocus() : void {
        focusFollowed()

        if (!paged) {
            autoscroll()
            return
        }

        settleTimer.restart()
        if (animation.running)
            racing = true       // let it finish; settleFocus takes over from there

        if (racing)
            settleFocus()
        else
            autoscroll()
    }

    function focusOffscreen() : bool {
        const item = view.itemAtIndex(focusIndex)
        if (!item)
            return true
        return horizontal
            ? item.x + item.width <= view.contentX || item.x >= view.contentX + view.width
            : item.y + item.height <= view.contentY || item.y >= view.contentY + view.height
    }

    function firstVisibleIndex() : int {
        const inset = (view.spacing ?? 0) + 1 // past a ListView's gap; a GridView has none
        return view.indexAt(view.contentX + inset, view.contentY + inset)
    }

    function settleFocus() : void {
        if (!racing || !allowed || animation.running)
            return              // a finishing scroll calls back

        const still = !settleTimer.running
        if (!still && !focusOffscreen())
            return

        // Back at its spot, or paged to the side it left through
        if (still)
            scrollToFocus()
        else
            scrollToFocusAt(focusIndex < firstVisibleIndex() ? ListView.End : focusPosition)

        racing = !still
    }

    readonly property real viewExtent: horizontal ? view.width : view.height
    readonly property bool viewPopulated: view.count > 0
    readonly property bool viewVisible: view.visible
    property bool viewWasShown: false
    property bool completed: false

    onViewExtentChanged: if (view.visible) reposition()
    onViewPopulatedChanged: if (viewPopulated) Qt.callLater(reposition)

    // Only the first time: later ones must keep where the user left it
    onViewVisibleChanged: {
        if (!viewVisible || viewWasShown)
            return

        viewWasShown = true
        reposition()
    }

    NumberAnimation {
        id: animation
        target: root.view
        property: root.horizontal ? "contentX" : "contentY"
        duration: root.duration
        easing.type: root.easing

        onFinished: if (root.racing) Qt.callLater(root.settleFocus)
    }

    Timer {
        id: cooldownTimer
        interval: root.cooldownMs
        onTriggered: if (root.active) root.scrollToFocus()
    }

    Timer {
        id: settleTimer
        interval: root.duration
        onTriggered: root.settleFocus()
    }

    onUserInteractingChanged: {
        if (userInteracting) {
            animation.stop()
            cooldownTimer.stop()
        } else {
            cooldownTimer.restart()
        }
    }

    // Toggling (not the initial value) restarts the cooldown, so the view settles first
    onActiveChanged: if (completed) cooldownTimer.restart()

    onFocusIndexChanged: Qt.callLater(followFocus)

    Component.onCompleted: {
        completed = true
        Qt.callLater(autoscroll)
    }
}
