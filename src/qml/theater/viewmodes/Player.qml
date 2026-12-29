import QtQuick
import QtQuick.Layouts

import Player.Theater
import Player.LyricsManifest
import Player.Primitives
import Player.PlayQueue
import Player.Presenter

Item {
    id: root

    property Background background // to adapt the contents to the current lighting

    property bool immersive: false // hide all controls and buttons, leave you only with the music

    property alias playerLyrics: stack.currentIndex // 0 = player, 1 = lyrics

    // readonly, to set the background light anchors
    readonly property rect playerGlobalBounds: stack.currentIndex === 0 ? theaterBounds.bounds      : lyrics.contentBounds
    readonly property rect coverGlobalBounds:  stack.currentIndex === 0 ? theater.coverGlobalBounds : lyrics.focusBounds

    readonly property alias coverSize: theater.coverSize

    signal backToBrowser()
    signal backButtonClicked_r()

    onBackButtonClicked_r: {
        // if it is in the lyrics view
        if (playerLyrics === 1) {
            playerLyrics = 0;
        } else {
            backToBrowser()
        }
    }

    Connections {
        target: PlayerPresenter

        function onTrackChanged () {
            if (!PlayerPresenter.isMediaLoaded) {
                root.immersive = false;
            }
        }
    }

    Connections {
        target: PlayQueue

        function onCountChanged () {
            if (PlayQueue.count === 0) {
                root.immersive = false;
            }
        }
    }

    StackLayout {
        id: stack

        // anchors.margins: 20 // leave space for the handles

        anchors.fill: parent

        onCurrentIndexChanged: if (currentIndex === 1) lyrics.scrollToHighlightRequested_r()

        Item {
            TapHandler {
                onTapped: (eventPoint, button) => {
                    // eventPoint.position is in delegateRoot coordinates
                    const onPlayer = theater.contains(theater.mapFromItem(parent, eventPoint.position))

                    if (!onPlayer)
                        root.backToBrowser()
                }
            }

            Theater {
                id: theater

                anchors.centerIn: parent

                background: root.background
                immersive: root.immersive
                availableHeight: root.height

                onSwitchToLyricsViewRequested: stack.currentIndex = 1

                // can always leave immersive, can only enter it with media loaded
                onImmersiveToggleRequested: root.immersive = !root.immersive && PlayerPresenter.isMediaLoaded
            }
        }

        Lyrics {
            id: lyrics

            model: LyricsManifest

            onSwitchToPlayerViewRequested: stack.currentIndex = 0

            background: root.background
            immersive: root.immersive
        }
    }

    SceneRect {
        id: theaterBounds
        target: theater
    }
}
