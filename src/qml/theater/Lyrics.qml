pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

import Player.Presenter
import Player.Primitives
import Player.Theater
import Player.LyricsManifest

ColumnLayout {
    id: root

    required property bool immersive // fed from Player
    required property Background background
    property PlayerPresenter stateModel: PlayerPresenter

    required property LyricsManifest model
    property int highlightedRowIndex: LyricsManifest.indexOfLyricAt(controls.position_ms)

    // whether to follow the lyrics by scrolling the list
    // warning: this is NOT vsynced, wished it was
    property bool autoscrollEnabled: true

    // also enable first and last rows to be centered too
    property bool centerEdgeLines: true

    // Space taken below the stack by the controls; mirrored above it so the
    // stack is centered on Lyrics. Keyed on `immersive`, not controls.visible,
    // which is also false whenever an ancestor hides us.
    readonly property real controlsFootprint: immersive ? 0
        : controls.implicitHeight + controls.Layout.topMargin + controls.Layout.bottomMargin + spacing

    signal switchToPlayerViewRequested ()
    signal clickedOnEmptySpace ()
    signal scrollToHighlightRequested_r ()

    onClickedOnEmptySpace: root.switchToPlayerViewRequested()
    onScrollToHighlightRequested_r: lyricsRows_c.scrollToHighlighted(false)

    StackLayout {
        id: stack

        currentIndex: lyricsRows_c.count > 0 ? 1 : 0
        clip: true

        onCurrentIndexChanged: if (currentIndex === 1) Qt.callLater(lyricsRows_c.scrollToHighlighted, false)

        Layout.topMargin: root.controlsFootprint

        BigThinLabel {
            id: lyricsRows_p
            text: qsTr("No lyrics available.")

            // SceneRect returns the item’s rect.
            // lyricsRows_p is a BigThinLabel placed in a StackLayout,
            // so the item is the whole cell, roughly the full window.
            // The glyphs are only a contentWidth × contentHeight box
            // in the middle, because of AlignHCenter and AlignVCenter.
            property rect inkBounds: Qt.rect(
                lyricsRows_pBounds.x + (lyricsRows_pBounds.width  - contentWidth)  / 2,
                lyricsRows_pBounds.y + (lyricsRows_pBounds.height - contentHeight) / 2,
                contentWidth, contentHeight)

            color: Light.lightModeForBounds (inkBounds, root.background, root.stateModel)
                    ? Theme.light.texts.upcomingLyric
                    : Theme.dark.texts.upcomingLyric

            TapHandler {
                onTapped: root.clickedOnEmptySpace()
            }
        }

        ListView {
            id: lyricsRows_c

            model: root.model

            // Build every row: with uneven heights, a ListView only estimates where
            // unbuilt ones are, and a far jump then misses its target
            cacheBuffer: 1000000

            KineticWheel {
                id: wheel
                flickable: lyricsRows_c
            }

            Autoscroller {
                id: scrolling
                view: lyricsRows_c
                horizontal: false
                userInteracting: lyricsRows_c.moving || wheel.active

                active: root.autoscrollEnabled
                focusIndex: root.highlightedRowIndex

                Binding on duration {
                    value: 0
                    when: LyricsManifest.noLyricsTransitions
                }
            }

            // The layout resizes us in its polish pass, after any Qt.callLater
            // has already run, so recentering has to follow the actual resize.
            onHeightChanged: if (visible) scrollToHighlighted(false)

            readonly property bool lightMode: Light.lightModeForBounds(
                Qt.rect(lyricsRows_cBounds.x + (lyricsRows_cBounds.width - interactiveWidth) / 2,
                        lyricsRows_cBounds.y, interactiveWidth, lyricsRows_cBounds.height),
                root.background, root.stateModel)

            // Extra scroll room so row 0 / the last row can reach dead
            // center too, same as any line in the middle of the list.

            header: Item {
                height: Math.max(
                    (autoscrollEnabled ? Window.height / 2 : 0) - root.controlsFootprint,
                    0
                )
                width: lyricsRows_c.width

                TapHandler {
                    onTapped: root.clickedOnEmptySpace()
                }
            }

            footer: Item {
                height: Math.max(
                    (autoscrollEnabled ? Window.height / 2 : 0) - root.controlsFootprint,
                    0
                )
                width: lyricsRows_c.width

                TapHandler {
                    onTapped: root.clickedOnEmptySpace()
                }
            }

            // Scrolls to the highlighted row regardless of cooldown or
            // interaction (seeks and taps are not autoscroll events).
            function scrollToHighlighted(animated = true) : void {
                if (root.highlightedRowIndex >= count)
                    return

                scrolling.scrollToFocus(animated)
            }

            readonly property int interactiveWidth: root.width * 0.6
            readonly property int wrapWidth: root.width * 0.4

            delegate: Item {
                id: delegateRoot

                width: root.width
                height: delegateWidth.height

                required property lyric modelData
                required property int index

                TapHandler {
                    onTapped: (eventPoint, button) => {
                        // eventPoint.position is in delegateRoot coordinates
                        const onLyric = delegateWidth.contains(delegateWidth.mapFromItem(delegateRoot, eventPoint.position))

                        if (onLyric) {
                            root.stateModel.seekTo(del.model.timestamp)
                            lyricsRows_c.scrollToHighlighted()
                        } else {
                            root.clickedOnEmptySpace()
                        }
                    }
                }

                Item {
                    id: delegateWidth

                    width: lyricsRows_c.interactiveWidth
                    height: del.height

                    anchors.horizontalCenter: parent.horizontalCenter

                    LyricDelegate {
                        id: del

                        model: delegateRoot.modelData

                        // Feeds only the break computation now — the item's
                        // actual on-screen width is implicit, so it's free to
                        // grow past this when highlighted.
                        wrapWidth: lyricsRows_c.wrapWidth
                        topPadding: highlighted ? 22 : 12
                        bottomPadding: topPadding

                        anchors.horizontalCenter: parent.horizontalCenter

                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter

                        lightMode: lyricsRows_c.lightMode

                        lyricRelativePos: root.highlightedRowIndex === delegateRoot.index ? LyricDelegate.Position.Highlighted : (
                            delegateRoot.index < root.highlightedRowIndex ? LyricDelegate.Position.Past : (
                                delegateRoot.index > root.highlightedRowIndex ? LyricDelegate.Position.Upcoming : "#80ff0000" // illegal
                            )
                        )

                    }
                }
            }
        }

        SceneRect {
            id: lyricsRows_pBounds
            target: lyricsRows_p
        }

        SceneRect {
            id: lyricsRows_cBounds
            target: lyricsRows_c
        }
    }

    PlaybackControls {
        id: controls

        lightMode: Light.lightModeForBounds(controlsBounds.bounds, root.background, root.stateModel)

        visible: !root.immersive

        // free poll source
        pollWhileNotVisible: true

        Layout.maximumWidth: lyricsRows_c.wrapWidth * 0.7
        Layout.alignment: Qt.AlignBottom | Qt.AlignHCenter

        Layout.topMargin: 15
        Layout.bottomMargin: Layout.topMargin
    }

    Connections {
        target: root.stateModel

        function onSeekFinished () {lyricsRows_c.scrollToHighlighted() } // this is not an autoscroll event
    }

    SceneRect {
        id: controlsBounds
        target: controls
    }

    // The list is built while hidden and nothing moves it until the next
    // highlight change, so the first open shows the top. Once is enough.
    property bool shownOnce: false

    onVisibleChanged: {
        if (!visible || shownOnce)
            return

        shownOnce = true
        lyricsRows_c.scrollToHighlighted(false)
    }
}
