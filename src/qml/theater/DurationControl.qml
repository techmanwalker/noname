pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import Player.Primitives
import Player.Presenter

RowLayout {
    id: root

    required property PlayerPresenter stateModel

    property bool hideTimestamps: false

    property bool showMilliseconds: false

    property color accentColor: Theme.dark.slider.accentColor
    property color backgroundColor: Theme.dark.slider.backgroundColor

    // precision is law
    readonly property int pollHz: showMilliseconds ? 60 : 15
    readonly property int pollIntervalMs: Math.round(1000 / pollHz)

    readonly property bool isPlaying: stateModel.playbackState === Playback.State.playing
    property bool pollWhileNotVisible: false // enable sharing the poll with another item even when not visible

    // lastpoll_ms <- poll() -> projection -> { slider, labels, position_ms }

    // Raw: the engine's last accepted report (ms). Written only by poll(), never displayed.
    // The initial value is a one-shot snapshot; the first assignment in poll() replaces that binding.
    property real lastpoll_ms: stateModel.position_ms()

    // Projected: what the slider and the labels show (ms), predicted between polls.
    // Always equal to them, including while the user scrubs. Everything else reads this one.
    property real position_ms: lastpoll_ms

    Connections {
        target: PlayerPresenter

        function onSeekFinished         () { root.poll() }
        function onPlaybackStateChanged () { root.poll() }
    }

    onShowMillisecondsChanged: Qt.callLater(root.poll) // after pollIntervalMs and the sweep bindings have settled

    function poll(): void {
        if (slider.pressed) // the user owns the handle while scrubbing
            return

        const polled = stateModel.position_ms()

        // After a seek the engine keeps reporting the old position until the new audio
        // reaches the output. position_ms still holds the seek target, so keep it until
        // the engine catches up (or the guard expires).
        if (seekGuard.running) {
            if (Math.abs(polled - position_ms) > slider.toleranceMs) {
                console.log("debug: stale poll ignored after seek", polled, position_ms) // temporary
                return
            }
            seekGuard.stop()
        }

        // The engine reports the same position it did last poll while it should be advancing:
        // sweeping from a frozen anchor would only replay the last pollIntervalMs over and over
        const stalled = isPlaying && polled === lastpoll_ms

        lastpoll_ms = polled
        position_ms = polled // the projection re-anchors on every accepted poll

        if (isPlaying && !stalled && polled < stateModel.duration_ms) {
            sweep.restart()
        } else {
            sweep.stop()
            if (polled > stateModel.duration_ms)
                console.log("debug: reported position is greater than track's duration")
        }
    }

    Timer {
        id: pollTimer
        interval: root.pollIntervalMs
        repeat: true
        triggeredOnStart: true // sync immediately when playback/visibility resumes
        running: (root.visible || root.pollWhileNotVisible) && root.isPlaying
        onRunningChanged: if (!running) sweep.stop()
        onTriggered: root.poll()
    }

    // Active between a committed seek and the engine reporting a position near its target.
    // Expiry is the escape hatch if that never happens (seek clamped, track ended, ...).
    Timer {
        id: seekGuard
        interval: 1000
    }

    // The projection: a linear sweep of position_ms from the last poll to where the next
    // poll is expected to land. Runs on the animation driver (vsync), independent of the poll timer.
    NumberAnimation {
        id: sweep
        target: root
        property: "position_ms"
        from: root.lastpoll_ms
        to: root.lastpoll_ms + root.pollIntervalMs
        duration: root.pollIntervalMs
        easing.type: Easing.Linear
    }

    component TapToShowMilliseconds: TapHandler {
        onTapped: root.showMilliseconds = !root.showMilliseconds
    }

    Label {
        id: currentTime
        text: PlayerPresenter.printableTime (root.position_ms, root.showMilliseconds) // passive

        font.weight: Font.Medium

        Layout.preferredWidth: font.pointSize * text.length // stop variable width font shifting the layout
        Layout.alignment: Qt.AlignVCenter

        visible: !root.hideTimestamps

        color: root.accentColor

        TapToShowMilliseconds {}
    }

    AccessibleSlider {
        id: slider

        from: 0
        to: root.stateModel.duration_ms
        value: root.position_ms

        // Minimum distance (ms) from the anchor for a drag to count as a seek.
        readonly property int toleranceMs: 500

        // Reference position: playback position at press, then the last committed value.
        property real anchorValue: 0

        function isWithinTolerance() {
            return Math.abs(value - anchorValue) <= toleranceMs
        }

        function commitPosition() {
            if (isWithinTolerance()) {
                return;
            }
            root.stateModel.seekTo(value)
            root.position_ms = value // the projection adopts the seek target until the engine catches up
            seekGuard.restart()
            anchorValue = value
        }

        // Fires once the handle has been held still for a given time (ms) while pressed.
        // Re-armed by every user-driven movement, so it can fire repeatedly
        // during a single press.
        Timer {
            id: settleTimer
            interval: 50
            repeat: false
            onTriggered: slider.commitPosition()
        }

        onMoved: {
            if (pressed) {
                root.position_ms = value // while scrubbing, the projection follows the handle
                settleTimer.restart()
            }
        }

        onPressedChanged: {
            if (pressed) {
                sweep.stop()
                anchorValue = root.stateModel.position_ms()
            } else {
                settleTimer.stop()

                if (value !== anchorValue) {
                    if (isWithinTolerance()) {
                        // Too small to be a seek: re-anchor the projection on the playback position.
                        root.poll()
                    } else {
                        commitPosition()
                    }
                }
            }
        }

        accentColor: root.accentColor
        backgroundColor: root.backgroundColor

        Layout.alignment: Qt.AlignVCenter
        Layout.fillWidth: true
    }

    Label {
        id: maximumTime
        text: PlayerPresenter.printableTime (root.stateModel.duration_ms, root.showMilliseconds)

        font.weight: Font.Medium

        Layout.preferredWidth: font.pointSize * text.length // stop variable width font shifting the layout
        Layout.alignment: Qt.AlignVCenter

        horizontalAlignment: Text.AlignRight

        visible: !root.hideTimestamps

        color: root.accentColor

        TapToShowMilliseconds {}
    }
}
