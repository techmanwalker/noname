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
    property int highlightedRowIndex: LyricsManifest.indexOfLyricToHighlight().row

    // whether to follow the lyrics by scrolling the list
    property bool autoscrollEnabled: true

    property real headerHeight: autoscrollEnabled ? Window.height / 2 : 0
    property real footerHeight: autoscrollEnabled ? Window.height / 2 : 0

    // also enable first and last rows to be centered too
    property bool centerEdgeLines: true

    signal switchToPlayerViewRequested ()

    signal clickedOnEmptySpace ()

    onClickedOnEmptySpace: {
        root.switchToPlayerViewRequested()
    }

    StackLayout {
        id: stack

        currentIndex: lyricsRows_c.count > 0 ? 1 : 0

        clip: true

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

        AutoscrollListView {
            id: lyricsRows_c

            model: root.model

            focusIndex: root.highlightedRowIndex
            autoscrollEnabled: root.autoscrollEnabled

            readonly property bool lightMode: Light.lightModeForBounds(
                Qt.rect(lyricsRows_cBounds.x + (lyricsRows_cBounds.width - interactiveWidth) / 2,
                        lyricsRows_cBounds.y, interactiveWidth, lyricsRows_cBounds.height),
                root.background, root.stateModel)

            KineticWheel { flickable: lyricsRows_c }

            // Extra scroll room so row 0 / the last row can reach dead
            // center too, same as any line in the middle of the list.

            header: Item {
                height: root.headerHeight
                width: lyricsRows_c.width

                TapHandler {
                    onTapped: root.clickedOnEmptySpace()
                }
            }

            footer: Item {
                height: root.footerHeight
                width: lyricsRows_c.width

                TapHandler {
                    onTapped: root.clickedOnEmptySpace()
                }
            }

            // Re-queries the row to follow, then scrolls to it regardless of
            // cooldown or interaction (seeks and taps are not autoscroll events).
            function scrollToHighlighted() : void {
                const index = LyricsManifest.indexOfLyricToHighlight().row

                if (index >= count)
                    return

                root.highlightedRowIndex = index
                scrollToFocus()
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
        onPosition_msChanged: root.highlightedRowIndex = LyricsManifest.indexOfLyricToHighlight().row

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
}
