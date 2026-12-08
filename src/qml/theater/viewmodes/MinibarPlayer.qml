import QtQuick
import QtQuick.Layouts

import Player.Theater
import Player.Presenter
import Player.Primitives
import Player.PlayQueue
import Player.Listings

// Inline view.
// An Item, not a layout: the DropArea and its marker have to cover the whole bar, and an
// Item declared inside a layout is laid out as one more row instead.
Item {
    id: root

    property PlayerPresenter stateModel: PlayerPresenter

    implicitWidth: content.implicitWidth
    implicitHeight: content.implicitHeight

    readonly property string noTitleText: qsTr("Untitled track")
    readonly property string noArtistText: qsTr("Unknown Artist")

    readonly property alias containsDrag: dropArea.containsDrag

    property bool showDropHereBanner: containsDrag

    // Drags carrying one of these keys can be dropped here. Empty: nothing is accepted
    // (a DropArea without keys would take any drag).
    property var dropKeys: []

    // File/URL drops from outside the app (a file manager, say) are accepted too
    property bool acceptUrls: true

    // From an accepted drop until its tracks are on the queue. batchAppend is asynchronous,
    // so an owner that hides this bar while the queue is empty should keep it up meanwhile.
    // Set by this item; owners only read it.
    property bool isAcceptingADrop: false

    signal metadataClicked () // the box containing the cover, title, album and/or artist

    RowLayout {
        id: content

        anchors.fill: parent

        PlaybackControls {
            id: controls

            Layout.preferredWidth: font.pointSize * 40
            Layout.alignment: Qt.AlignVCenter
        }

        MediaDelegate {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter

            selected: false
            onClicked: root.metadataClicked ()

            cover: root.stateModel.cover
            title: {
                if (root.stateModel.isMediaLoaded) {
                    return root.stateModel.title.length > 0 ? root.stateModel.title : root.noTitleText
                } else {
                    if (PlayQueue.count === 0) {
                        return qsTr("No tracks in queue.");
                    } else {
                        return qsTr("%n track(s) in queue.", "", PlayQueue.count)
                    }
                }
            }
            metadata: {
                if (root.showDropHereBanner) {
                    return qsTr("Drop here to add to the queue…")
                } else {
                    if (root.stateModel.isMediaLoaded) {
                        metadata: (root.stateModel.artist.length > 0 ? root.stateModel.artist : root.noArtistText)
                            + (root.stateModel.album.length > 0 ? " · " + root.stateModel.album : "")
                    } else {
                        return qsTr("Next: %1").arg(PlayQueue.count > 0 ? PlayQueue.itemAt(0).title : "")
                    }
                }
            }
        }
    }

    // Takes the drop of tracks. Takes no mouse input: clicks reach the controls underneath.
    DropArea {
        id: dropArea

        anchors.fill: parent
        keys: root.acceptUrls ? ["text/uri-list"].concat(root.dropKeys) : root.dropKeys
        enabled: keys.length > 0

        onDropped: (drop) => {
            // our own drags expose the playable sources they carry; a drag from outside the
            // app carries URLs
            let sources = drop.source?.sources ?? []
            if (sources.length === 0 && drop.hasUrls)
                sources = drop.urls

            if (sources.length === 0) {
                drop.accepted = false
                return
            }

            root.isAcceptingADrop = PlayQueue.count === 0
            if (root.isAcceptingADrop)
                giveUp.restart()

            PlayQueue.batchAppend(sources)
            drop.acceptProposedAction()
        }
    }

    // nothing valid was appended (unreadable files, say): don't keep the bar up forever
    Timer {
        id: giveUp

        interval: 5000
        onTriggered: root.isAcceptingADrop = false
    }

    Connections {
        target: PlayQueue

        function onCountChanged(): void {
            if (PlayQueue.count > 0) {
                root.isAcceptingADrop = false
                giveUp.stop()
            }
        }
    }

    /*
    // Drop marker: shown while a drag of tracks hovers the bar
    Rectangle {
        anchors.fill: parent
        anchors.topMargin: root.topPadding // don't paint the padding
        z: 10

        radius: 8
        color: Qt.rgba(1, 1, 1, 0.12) // swap for your Theme colors
        border.width: 2
        border.color: Qt.rgba(1, 1, 1, 0.6)

        opacity: dropArea.containsDrag ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 120 } }
    }
    */
}
