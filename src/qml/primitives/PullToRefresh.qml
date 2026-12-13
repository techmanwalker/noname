import QtQuick
import QtQuick.Layouts

import Player.Primitives

// Pull-to-refresh for a Flickable. Pulling past one of its edges slides the indicator out
// from that edge in step with the pull; far enough arms a refresh, which fires only if the
// fingers lift while still armed, so pushing back disarms it.
//
// Declared by whoever manages the refresh, not by the view: PullToRefresh { flickable: view.item }
// `flickable` is null while that view does not exist yet.
Item {
    id: root

    required property Flickable flickable

    // Trackpad gestures move the view without making it `dragging`; its orientation must
    // match the edge
    property KineticWheel wheel: null

    // Edge the pull starts from: Qt.TopEdge, Qt.BottomEdge, Qt.LeftEdge or Qt.RightEdge
    property int edge: Qt.TopEdge

    // Pull (px past the edge) that arms the refresh
    property real threshold: 80

    property bool lightMode: false

    signal refreshRequested()

    readonly property bool vertical: edge === Qt.TopEdge || edge === Qt.BottomEdge
    readonly property bool atEnd: edge === Qt.BottomEdge || edge === Qt.RightEdge

    // px the content is pulled past the edge, 0 while it is within its bounds
    readonly property real pull: {
        const f = flickable
        if (!f)
            return 0
        const pos = vertical ? f.contentY : f.contentX
        const min = vertical ? f.originY - f.topMargin : f.originX - f.leftMargin
        const max = Math.max(min, vertical ? f.originY + f.contentHeight + f.bottomMargin - f.height
                                           : f.originX + f.contentWidth + f.rightMargin - f.width)
        return Math.max(0, atEnd ? pos - max : min - pos)
    }

    readonly property bool gripped: flickable !== null
                                    && (flickable.dragging || (wheel !== null && wheel.fingersDown))

    // Whether the pull in progress may show the indicator. Follows `enabled` while the
    // fingers are down and freezes at release, so the spring-back of a pull that started
    // a refresh carries the indicator away instead of snapping it off
    property bool engaged: false

    // Last state seen while gripped. Read at release, before the spring-back moves anything
    property bool armed: false

    // Over the viewport, not inside the scrolling content
    parent: flickable
    anchors.fill: parent
    clip: true

    onPullChanged: {
        if (gripped)
            armed = engaged && pull >= threshold
    }

    onEnabledChanged: {
        if (gripped)
            engaged = enabled
    }

    onGrippedChanged: {
        if (gripped) {
            engaged = enabled
            return
        }
        const fire = armed && enabled
        armed = false
        if (fire)
            refreshRequested()
    }

    RowLayout {
        id: indicator

        // px between the edge and the indicator's near side. It comes out from just beyond
        // the edge riding the content 1:1 until it is fully in view, then keeps centred in
        // the band the pull uncovers
        readonly property real inset: {
            const d = root.pull - (root.vertical ? height : width)
            return d < 0 ? d : d / 2
        }

        visible: root.engaged && root.pull > 0
        spacing: 12

        x: root.vertical ? (root.width - width) / 2
                         : (root.atEnd ? root.width - width - inset : inset)
        y: root.vertical ? (root.atEnd ? root.height - height - inset : inset)
                         : (root.height - height) / 2

        LoadingIndicator {
            Layout.preferredWidth:  implicitWidth  * .7
            Layout.preferredHeight: implicitHeight * .7
            lightMode: root.lightMode

            opacity: releaseToRefresh.opacity
        }

        BigThinLabel {
            id: releaseToRefresh

            font.pointSize: 24

            Layout.alignment: Qt.AlignVCenter
            text: qsTr("Release to refresh")
            color: root.lightMode ? Theme.light.loadingColor : Theme.dark.loadingColor
        }
    }
}
