pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

import Player.Browser
import Player.Theater
import Player.Listings
import Player.MediaTypes
import Player.Presenter
import Player.PlayQueue
import Player.Primitives

Row {
    id: root

    required property bool immersive
    property Background background
    required property real availableHeight // granted by the parent view, never derived from this item's own size

    property PlayerPresenter stateModel: PlayerPresenter

    // ── Gradient ───────────────────────────────────────────────────────────
    property real gradientMargin: 50

    readonly property alias coverGlobalBounds: nowplaying_cover_bounds.bounds

    // ── Cover sizing ───────────────────────────────────────────────────────

    // Ideal cover size — large enough to look great on 4K
    readonly property real coverIdealSize: 600

    // Vertical space consumed by controls and margins
    // Reactive: recalculates if controls change height
    readonly property real controlsHeight:  controls.implicitHeight + 40
    readonly property real verticalPadding: 80  // top + bottom breathing room


    // Actual size: shrinks when the window is too small, floats freely otherwise
    readonly property real coverSize: Math.max(0, Math.min(
        coverIdealSize,
        availableHeight - controlsHeight - verticalPadding
    ))

    // request
    signal switchToLyricsViewRequested ()
    signal immersiveToggleRequested ()

    // ── Layout ─────────────────────────────────────────────────────────────

    property real trackCoverWidth: 48
    property real trackCoverHeight: trackCoverWidth
    property real trackInnerSpacing: 8
    property real trackFadePadding: 20

    spacing: root.trackCoverWidth

    // Left column: cover + controls
    ColumnLayout {
        id: leftCol
        spacing: controls.basicControlsHeight

        height: nowplaying_cover.height + controls.height + spacing

        anchors.verticalCenter: parent.verticalCenter

        HoverHandler {
            id: leftCol_hover
        }

        Cover {
            id: nowplaying_cover
            source: root.stateModel.cover

            Layout.preferredWidth:  root.coverSize
            Layout.preferredHeight: root.coverSize
            Layout.alignment: Qt.AlignHCenter

            TapHandler {
                onTapped: root.switchToLyricsViewRequested ()
            }

            mipmap: true
            smooth: true

            // bind to maximum possible size to avoid flicker on resizing
            sourceSize: Qt.size(root.coverIdealSize, root.coverIdealSize)
        }

        SceneRect {
            id: nowplaying_cover_bounds
            target: nowplaying_cover
        }

        PlaybackControls {
            id: controls

            lightMode: Light.lightModeWithPrior(controlsBounds.bounds, root.background, PlayerPresenter, playQueuePane.lightMode)

            visible: !root.immersive || leftCol_hover.hovered

            widthCap: Math.min(nowplaying_cover.width * .75 + 2 * buttonPadding, nowplaying_cover.width)
            Layout.alignment: Qt.AlignBottom | Qt.AlignHCenter
        }

        SceneRect {
            id: controlsBounds
            target: controls

            /*
            onBoundsChanged: console.log("controls backing lightness: " + root.stateModel.backdropLightnessForRect(controlsBounds.bounds) + ", "
                + " ring lightness: " + root.stateModel.ringLightnessForRect(controlsBounds.bounds))
            */
        }
    }

    // Right column: metadata + upcoming queue
    PlayQueuePane {
        id: playQueuePane

        // + scrollbar padding
        width: (leftCol.width * .6) + (scrollBarWidth * 6)
        height: leftCol.height
        spacing: root.trackCoverHeight * .2

        immersive: root.immersive
        background: root.background
        stateModel: root.stateModel

        onImmersiveToggleRequested: root.immersiveToggleRequested()
    }
}
