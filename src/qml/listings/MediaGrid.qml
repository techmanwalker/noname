pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

import Player.Listings
import Player.MediaTypes
import Player.Primitives

GridView {
    id: root

    // model: the current folder model with members name, track
    property real trackCoverWidth:  Theme.sizes.cardCoverWidth
    property real trackCoverHeight: Theme.sizes.cardCoverHeight

    property int  scrollBarWidth:  Theme.sizes.scrollBarWidth

    property bool lightMode: false

    property real trackLateralPadding: (trackCoverWidth / 12)
    property real trackVerticalPadding: (trackCoverWidth / 12)

    cellWidth: dummycard.width + trackLateralPadding
    cellHeight: dummycard.height + trackVerticalPadding

    // a plain click on a row; what it means (play, open) is up to the page
    signal trackRowClicked(int row)

    // opt-in: pulling past the start and letting go asks the page to refresh (PullToRefresh)
    property bool pullToRefreshEnabled: false
    signal refreshRequested()

    // Owned by the page that hosts the grid (TabPage)
    required property MediaSelection selection
    required property SelectionDrag drag

    // Tags this grid's drags, so a DropArea can tell them from other drags (file drops)
    property string dragKey

    clip: true

    KineticWheel {
        id: kineticWheel
        flickable: root
    }

    PullToRefresh {
        flickable: root
        wheel: kineticWheel
        enabled: root.pullToRefreshEnabled
        lightMode: root.lightMode
        onRefreshRequested: root.refreshRequested()
    }

    // Reduce frame drops while scrolling
    displayMarginBeginning: 1000
    displayMarginEnd: 1000

    // Every cell keeps its padding so cards stay uniform; the trailing gutter of
    // the last column/row is cancelled here instead of in the delegate.
    rightMargin: scrollbar.logicalWidth - trackLateralPadding
    bottomMargin: -trackVerticalPadding

    delegate: Item {
        id: delegateRoot

        required property var model
        required property int index

        width: GridView.view.cellWidth
        height: GridView.view.cellHeight

        // track card
        MediaDelegate {
            item: MediaPresentation.itemOf(root.model, delegateRoot.index, delegateRoot.model)

            card: true

            coverWidth: root.trackCoverWidth
            coverHeight: root.trackCoverHeight

            anchors.fill: parent
            anchors.leftMargin: LayoutMirroring.enabled ? root.trackLateralPadding : 0
            anchors.rightMargin: LayoutMirroring.enabled ? 0 : root.trackLateralPadding
            anchors.bottomMargin: root.trackVerticalPadding

            selected: root.selection.isSelected(delegateRoot.index)

            // lifted: the origin of what is being dragged
            opacity: root.drag.carries(delegateRoot.index) ? 0.4 : 1

            SelectionDrag.Arm   { controller: root.drag; row: delegateRoot.index }
            SelectionDrag.Track { controller: root.drag; row: delegateRoot.index }

            onClicked: {
                root.selection.clear() // a plain click drops the multi-selection
                root.trackRowClicked(delegateRoot.index)
            }
            onCtrlClicked: root.selection.toggle(delegateRoot.index)
            onRightClicked: root.selection.openMenuFor(delegateRoot.index)
        }
    }

    GhostSpawner {
        selectionDrag: root.drag
        cards: true
        dragKey: root.dragKey
        metadataOf: MediaPresentation.metadata
        lightMode: root.lightMode

        coverWidth: root.trackCoverWidth
        coverHeight: root.trackCoverHeight
        cardColumnSpacing: root.trackLateralPadding
        cardRowSpacing: root.trackVerticalPadding
    }

    TallestDummyCard {
        id: dummycard
        visible: false

        coverWidth: root.trackCoverWidth
        coverHeight: root.trackCoverHeight
    }

    ScrollBar.vertical: AccessibleScrollBar {
        id: scrollbar
        barWidth: root.scrollBarWidth
        logicalWidth: root.scrollBarWidth * 12

        policy: ScrollBar.AsNeeded

        lightMode: root.lightMode
    }
}
