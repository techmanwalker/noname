import QtQuick

// Two-finger trackpad scrolling that behaves like dragging the content with one finger:
// the content follows the fingers 1:1 and, once they lift, glides with the Flickable's own
// flick physics. Mouse-wheel notches are left to the Flickable untouched.
//
// Declared inside the view it serves: KineticWheel { flickable: root }
MouseArea {
    id: root

    required property Flickable flickable

    // Qt.Horizontal: the dominant axis of the gesture drives contentX
    property int orientation: Qt.Vertical

    // Content pixels per pixel of travel as reported by the platform
    property real gain: 1

    // Silence after which the fingers count as lifted
    property int releaseDelayMs: 80

    // How far back the fingers' speed at release is read from
    property int velocityWindowMs: 100

    // Glide speed (px/s) gained per px of the stroke at full engagement. The stroke is the
    // run of travel since the fingers last set off or turned round: the further and faster
    // it was pushed, the more energy it stores for the glide.
    property real glideEnergy: 1

    // Finger speed (px/s) at which half of that stored energy is released
    property real glideKnee: 800

    // Absolute ceiling for the glide speed, whatever the stroke stored
    property real maxGlideVelocity: 10000

    // Speed (px/s) towards the edge at which the spring-back takes half as long
    property real reboundBoost: 1500

    // Fraction of the finger travel the content moves while being pulled past an edge
    property real edgeStretch: 0.5

    // Logs every wheel event
    property bool trace: false

    // true from the first two-finger event until the fingers lift and any spring-back ends
    readonly property bool active: releaseTimer.running || rebound.running

    // true only while the fingers are down: not through the glide or spring-back
    readonly property bool fingersDown: gesture.down

    readonly property bool horizontal: orientation === Qt.Horizontal

    // Over the viewport, not inside the scrolling content
    parent: flickable
    anchors.fill: parent

    // Wheel only: presses and hovers go through to the delegates
    acceptedButtons: Qt.NoButton

    onWheel: wheel => root.handleWheel(wheel)

    Timer {
        id: releaseTimer
        interval: root.releaseDelayMs
        onTriggered: root.release()
    }

    // Spring back from beyond an edge, shaped like Flickable's own fixup, which
    // ListView/GridView skip for programmatic moves
    SequentialAnimation {
        id: rebound

        property real mid: 0
        property real end: 0
        property real scale: 1

        NumberAnimation {
            target: root.flickable
            property: root.horizontal ? "contentX" : "contentY"
            to: rebound.mid
            duration: Math.round(100 * rebound.scale)
            easing.type: Easing.InQuad
        }
        NumberAnimation {
            target: root.flickable
            property: root.horizontal ? "contentX" : "contentY"
            to: rebound.end
            duration: Math.round(300 * rebound.scale)
            easing.type: Easing.OutExpo
        }
    }

    QtObject {
        id: gesture

        // Recent finger offsets of the stroke (px along the axis, signed like the deltas)
        // and their timestamps
        property var times: []
        property var offsets: []

        property real offset: 0   // finger travel since the gesture began
        property real anchor: 0   // offset where the current stroke began
        property real extreme: 0  // farthest offset reached in the stroke's direction
        property real extremeMs: 0
        property int direction: 0
        property bool down: false // Timer.restart() makes `running` flicker, so it can't stand in
    }

    function position(): real {
        return horizontal ? flickable.contentX : flickable.contentY
    }

    function minPosition(): real {
        return horizontal ? flickable.originX - flickable.leftMargin
                          : flickable.originY - flickable.topMargin
    }

    // Content shorter than the view pins it at the start: both limits coincide
    function maxPosition(): real {
        const max = horizontal
            ? flickable.originX + flickable.contentWidth + flickable.rightMargin - flickable.width
            : flickable.originY + flickable.contentHeight + flickable.bottomMargin - flickable.height
        return Math.max(max, minPosition())
    }

    // A view allowed to flick along the axis still stretches at its edges when its content
    // is shorter than the view, as a finger drag does
    function scrollable(): bool {
        return maxPosition() > minPosition()
            || (flickable.flickableDirection & (horizontal ? Flickable.HorizontalFlick
                                                           : Flickable.VerticalFlick)) !== 0
    }

    // Content position after the fingers ask for `move` more. Past an edge the content is
    // pulled at a fraction of the finger travel on the way out, and follows 1:1 on the way back.
    // Views that don't allow dragging over bounds clamp instead.
    function advance(pos: real, move: real, min: real, max: real): real {
        if (!(flickable.boundsBehavior & Flickable.DragOverBounds))
            return Math.min(Math.max(pos + move, min), max)

        let p = pos
        let m = move
        if (m > 0) {
            if (p < min) {
                const back = Math.min(m, min - p)
                p += back
                m -= back
            }
            if (m > 0 && p < max) {
                const run = Math.min(m, max - p)
                p += run
                m -= run
            }
            p += m * edgeStretch
        } else if (m < 0) {
            if (p > max) {
                const back = Math.min(-m, p - max)
                p -= back
                m += back
            }
            if (m < 0 && p > min) {
                const run = Math.min(-m, p - min)
                p -= run
                m += run
            }
            p += m * edgeStretch
        }
        return p
    }

    // Follows the stroke: travel in one direction, anchored where it began. Turning round
    // anchors a new stroke at the farthest point and forgets what the old direction
    // contributed, so a flick back is judged on its own.
    function track(now: real, delta: real): void {
        const reversalPx = 8
        if (gesture.direction === 0)
            gesture.direction = delta > 0 ? 1 : -1

        const beyond = (gesture.offset - gesture.extreme) * gesture.direction
        if (beyond > 0) {
            gesture.extreme = gesture.offset
            gesture.extremeMs = now
        } else if (-beyond > reversalPx) {
            gesture.direction = -gesture.direction
            gesture.anchor = gesture.extreme
            while (gesture.times.length > 2 && gesture.times[0] < gesture.extremeMs) {
                gesture.times.shift()
                gesture.offsets.shift()
            }
            gesture.extreme = gesture.offset
            gesture.extremeMs = now
        }

        while (gesture.times.length > 2 && now - gesture.times[0] > velocityWindowMs) {
            gesture.times.shift()
            gesture.offsets.shift()
        }
    }

    // Speed of the fingers at the moment they lifted, px/s. A quadratic through the recent
    // samples keeps their acceleration in the estimate, which an average always lags behind.
    function fingerSpeed(): real {
        const ts = gesture.times
        const ps = gesture.offsets
        const n = ts.length
        if (n < 2)
            return 0
        const span = ts[n - 1] - ts[0]
        if (span < 8)
            return 0

        const linear = (ps[n - 1] - ps[0]) / span * 1000
        if (n < 6 || span < 45)
            return linear

        const last = ts[n - 1]
        const end = ps[n - 1]
        let s1 = 0, s2 = 0, s3 = 0, s4 = 0, r0 = 0, r1 = 0, r2 = 0
        for (let i = 0; i < n; ++i) {
            const t = (ts[i] - last) / 1000
            const p = ps[i] - end
            const t2 = t * t
            s1 += t
            s2 += t2
            s3 += t2 * t
            s4 += t2 * t2
            r0 += p
            r1 += p * t
            r2 += p * t2
        }
        const det = n * (s2 * s4 - s3 * s3) - s1 * (s1 * s4 - s3 * s2) + s2 * (s1 * s3 - s2 * s2)
        if (Math.abs(det) < 1e-12)
            return linear

        const slope = (n * (r1 * s4 - s3 * r2) - r0 * (s1 * s4 - s3 * s2) + s2 * (s1 * r2 - r1 * s2)) / det

        // A fit that says the fingers had stopped or turned back means no glide; otherwise it
        // may sharpen the estimate but not run far from the plain average
        if (slope * linear <= 0)
            return 0
        return Math.sign(linear) * Math.min(Math.abs(slope), 2.5 * Math.abs(linear))
    }

    // Finger speed plus what the stroke stored: speeds add in quadrature, like the kinetic
    // and spring energy of a released spring. Slow strokes store next to nothing. The
    // Flickable's own speed ceiling holds for a short push; a long one raises it by what
    // it stored.
    function glideVelocity(v: real): real {
        const speed = Math.abs(v)
        const tension = Math.abs(gesture.offset - gesture.anchor)
        const engaged = speed * speed / (speed * speed + glideKnee * glideKnee)
        const stored = glideEnergy * tension * engaged
        const glide = Math.min(Math.sqrt(speed * speed + stored * stored),
                               flickable.maximumFlickVelocity + stored)
        return Math.sign(v) * Math.min(glide, maxGlideVelocity)
    }

    function handleWheel(wheel: WheelEvent): void {
        const angle = wheel.angleDelta
        const pixel = wheel.pixelDelta

        if (trace)
            console.log("wheel angle", angle.x, angle.y, "pixel", pixel.x, pixel.y)

        // Gestures are bracketed by empty events. They end a running gesture, but are never
        // handed to the Flickable: its ScrollBegin handling would stop a glide dead, so the
        // glide only gives way once the fingers actually move.
        if (angle.x === 0 && angle.y === 0 && pixel.x === 0 && pixel.y === 0) {
            wheel.accepted = flickable.interactive
            if (releaseTimer.running) {
                releaseTimer.stop()
                release()
            }
            return
        }

        // A mouse notch is a whole multiple of 120; fingers report fine-grained deltas.
        // Once a gesture is under way everything belongs to it.
        const notch = angle.x % 120 === 0 && angle.y % 120 === 0
        const fingersDown = releaseTimer.running
        if (!flickable.interactive || (notch && !fingersDown)) {
            if (rebound.running) {
                rebound.stop()
                flickable.returnToBounds()
            }
            wheel.accepted = false
            return
        }
        wheel.accepted = true

        const now = Date.now()
        if (!fingersDown) {
            rebound.stop()
            flickable.cancelFlick()
            gesture.times = []
            gesture.offsets = []
            gesture.offset = 0
            gesture.anchor = 0
            gesture.extreme = 0
            gesture.extremeMs = now
            gesture.direction = 0
            gesture.down = true
        }

        let delta
        if (horizontal) {
            const dx = pixel.x !== 0 ? pixel.x : angle.x / 8
            const dy = pixel.y !== 0 ? pixel.y : angle.y / 8
            delta = Math.abs(dx) >= Math.abs(dy) ? dx : dy
        } else {
            delta = pixel.y !== 0 ? pixel.y : angle.y / 8
        }
        delta *= gain

        if (delta !== 0) {
            const min = minPosition()
            const max = maxPosition()
            if (scrollable()) {
                const target = advance(position(), -delta, min, max)
                if (horizontal)
                    flickable.contentX = target
                else
                    flickable.contentY = target
            }

            gesture.offset += delta
            gesture.times.push(now)
            gesture.offsets.push(gesture.offset)
            track(now, delta)
        }

        releaseTimer.restart()
    }

    // Same entry point a finger release takes: the Flickable applies its own deceleration
    // and bounds handling
    function release(): void {
        gesture.down = false
        const v = fingerSpeed()
        const min = minPosition()
        const max = maxPosition()
        const pos = position()
        if (scrollable() && (pos < min || pos > max)) {
            const bound = pos < min ? min : max

            // Fingers moving back towards the edge when they lift shorten the spring-back
            const towards = Math.max(0, pos < min ? -v : v)
            rebound.scale = Math.max(0.2, 1 / (1 + towards / reboundBoost))
            rebound.mid = (pos + bound) / 2
            rebound.end = bound
            rebound.restart()
            return
        }

        const glide = glideVelocity(v)
        const cap = flickable.maximumFlickVelocity
        flickable.maximumFlickVelocity = Math.max(cap, Math.abs(glide))
        if (horizontal)
            flickable.flick(glide, 0)
        else
            flickable.flick(0, glide)
        flickable.maximumFlickVelocity = cap
    }
}
