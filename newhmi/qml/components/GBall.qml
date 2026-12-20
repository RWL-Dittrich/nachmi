// The G-meter's moving parts (design PerformanceScreen): the ball, its 1.5 s trail (circle) or the fill from 0 g to the
// ball (slider), in the meter's 440 x 440 coordinates. It takes every car sample (perf.sampled, 20 Hz, also while
// perf.slow halves the rest) and glides 50 ms to each, so it moves smoothly. On the car it lives in a window of its own
// over the meter (modules/Performance), so only that small window redraws while it glides; on the laptop, and while
// that window is hidden, the one in our window is used (`live` says which one follows the car).
import QtQuick 2.5
import ".."

Item {
    id: g
    width: 440; height: 440
    property bool circle: true
    property bool live: true
    readonly property real pxPerG: 200
    // the ball, in px from the centre: felt force = minus the car's acceleration
    property real ballX: 0
    property real ballY: 0
    property var trail: []  // the last 1.5 s of ball positions, [x, y, ...]
    function take() {
        ballX = Math.max(-210, Math.min(210, -perf.gLat * pxPerG))
        ballY = Math.max(-210, Math.min(210, perf.gLong * pxPerG))
        if (perf.speed <= 0)
            return
        var t = trail.slice(-58)
        t.push(ballX, ballY)
        trail = t
    }
    Connections { target: perf; onSampled: if (g.live) g.take() }
    onLiveChanged: if (live) take()

    Repeater {  // trail: every other position of the last 1.5 s, fading out
        model: 15
        Rectangle {
            readonly property int i: g.trail.length - 2 - (14 - index) * 4
            visible: g.circle && i >= 0
            x: 220 + (i >= 0 ? g.trail[i] : 0) - width / 2
            y: 220 + (i >= 0 ? g.trail[i + 1] : 0) - height / 2
            width: 6 + index * 0.4; height: width; radius: width / 2
            color: Theme.accent
            opacity: 0.05 + index * 0.02
        }
    }
    Rectangle {  // slider: the fill from 0 g to the ball, following the gliding ball
        visible: !g.circle
        readonly property real at: ball.y + ball.r - 220
        x: 204; width: 32; radius: 16
        y: 220 + Math.min(0, at)
        height: Math.abs(at)
        color: Theme.accent; opacity: 0.55
    }
    Rectangle {  // the ball, moving linearly to each 50 ms sample
        id: ball
        readonly property real r: g.circle ? 16 : 22
        x: 220 + (g.circle ? g.ballX : 0) - r
        y: 220 + g.ballY - r
        Behavior on x { NumberAnimation { duration: 50 } }
        Behavior on y { NumberAnimation { duration: 50 } }
        width: 2 * r; height: width; radius: r
        color: Theme.text
        Rectangle { anchors.centerIn: parent; width: parent.width + 16; height: width; radius: width / 2; color: Theme.accentGlow; z: -1 }
    }
}
