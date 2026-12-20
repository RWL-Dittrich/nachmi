// Performance (design PerformanceScreen / PerformanceSlider): G-meter, speed and timed runs, from `perf`
// (src/car/Performance). The ball shows the force you feel: it goes down when speeding up (pushed into the seat), up
// when braking, and outwards in a turn. Without lateral G (no gyro) the circle is a vertical slider.
// perf polls the car every 50 ms only while this screen shows.
import QtQuick 2.5
import QtQuick.Window 2.2
import ".."
import "../components"

Item {
    id: root
    readonly property real pxPerG: 200
    readonly property var pk: perf.peaks

    Binding { target: perf; property: "active"; value: root.visible && win.warming !== "Performance" }

    function num(x, d) { return x < 0 ? "—" : x.toFixed(d) }
    function kmh(x) { return Math.round(win.miles ? x / 1.609344 : x) }
    readonly property string unit: win.miles ? "mph" : "km/h"
    // the G-meter (PerformanceSettings: Auto, Circle, Slider); Auto = the circle once the gyro answers
    readonly property bool circle: perf.meter === 1 || (perf.meter === 0 && perf.lateral)
    // The speed bar glides to each sample over 50 ms, which redraws our whole window every frame (~25 ms each on the
    // unit). Not on the car (main.qml fxWindows): there it steps with the samples and our window redraws only with the
    // data (20 Hz; 10 Hz during a launch, perf.slow). The ball glides in a window of its own (ballOwn, below).
    readonly property bool glide: !win.fxWindows
    // The G-ball in its own window over the meter (car; owner, 2026-11-06): only that window redraws as the ball glides.
    // Shown while this screen is fully on: not while the startup screen prepares it (owner: the ball flashed up there),
    // no screen change running, no settings page, volume drawer, projection,
    // camera or call over it; otherwise the ball in our window (the meter's GBall) takes over.
    readonly property bool ballOwn: win.fxWindows && visible && win.warming !== "Performance" && !settingsShown && win.largeMotion === 0 && !win.projShown
                                    && !win.cameraShown && !win.callShown && !volumeDrawer.visible
    property var ballWindow: null
    readonly property int ballMargin: 20  // the glow at a ball at the edge reaches past the meter
    onBallOwnChanged: {
        if (ballOwn && !ballWindow) {
            var p = meter.mapToItem(null, -ballMargin, -ballMargin)
            ballWindow = ballWindowC.createObject(root, { baseX: Math.round(p.x), baseY: Math.round(p.y) })
        }
        if (ballWindow)
            ivi.show("nachmi-ball", ballOwn)
    }
    Component {
        id: ballWindowC
        Window {
            id: bw
            property int baseX
            property int baseY
            width: 440 + 2 * root.ballMargin; height: width
            color: "transparent"
            GBall { x: root.ballMargin; y: root.ballMargin; circle: root.circle; live: root.ballOwn }
            Component.onCompleted: { ivi.addWindow(bw, "nachmi-ball", baseX, baseY, 15); frameCounter.watch(bw, "ball") }
        }
    }

    // the screen and its settings page: a change between them is a screen change (README Motion, large)
    Item {
        id: shift
        width: parent.width; height: parent.height
        Item {
            id: main
            anchors.fill: parent
            visible: !root.settingsShown
            // G card
            Card {
                id: gcard
                width: 600
                height: parent.height
                Label { text: "G-force" }
                Row {
                    id: gHead
                    anchors { right: parent.right; rightMargin: 56 + 20 }
                    spacing: 6
                    Text { id: gNow; text: Math.sqrt(perf.gLong * perf.gLong + perf.gLat * perf.gLat).toFixed(2); font.family: Theme.fontFamily; font.pixelSize: Theme.fontTitle; color: Theme.text }
                    Text { anchors.baseline: gNow.baseline; text: root.circle ? "g" : perf.gLong < -0.02 ? "g brake" : perf.gLong > 0.02 ? "g accel" : "g"; font.family: Theme.fontFamily; font.pixelSize: 20; color: Theme.textDim }
                }
                // the settings button (design PerformanceScreen): opens PerformanceSettings
                Rectangle {
                    anchors { right: parent.right; verticalCenter: gHead.verticalCenter }
                    width: 56; height: 56; radius: 28
                    color: Theme.raised
                    border.color: Theme.hairlineStrong; border.width: 1
                    opacity: setArea.pressed ? 0.7 : 1
                    Behavior on opacity { enabled: !setArea.pressed; NumberAnimation { duration: 120 } }
                    Icon { anchors.centerIn: parent; name: "settings"; size: 28 }
                    MouseArea { id: setArea; anchors.centerIn: parent; width: Theme.touchMin; height: Theme.touchMin; onClicked: win.perfSettings = true }
                }

                Item {
                    id: meter
                    width: 440; height: 440
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 44

                    // Circle: rings at 0.5 and 1.0 g, crosshair, BRAKE above, ACCEL below; the shape = this drive's peaks.
                    Item {
                        anchors.fill: parent
                        visible: root.circle
                        Rectangle { anchors.centerIn: parent; width: 400; height: 400; radius: 200; color: "transparent"; border.color: Theme.hairlineStrong; border.width: 2 }
                        Rectangle { anchors.centerIn: parent; width: 200; height: 200; radius: 100; color: "transparent"; border.color: Theme.hairlineStrong; border.width: 1 }
                        Rectangle { x: 20; y: 219; width: 400; height: 2; color: Theme.hairline }
                        Rectangle { x: 219; y: 20; width: 2; height: 400; color: Theme.hairline }
                        Text { x: 294; y: 136; text: "0.5"; font.family: Theme.fontFamily; font.pixelSize: 14; color: Theme.textDim }
                        Text { x: 364; y: 66; text: "1.0 g"; font.family: Theme.fontFamily; font.pixelSize: 14; color: Theme.textDim }
                        Label { anchors.horizontalCenter: parent.horizontalCenter; y: 36; text: "Brake"; font.pixelSize: 15 }
                        Label { anchors.horizontalCenter: parent.horizontalCenter; y: 386; text: "Accel"; font.pixelSize: 15 }
                        Canvas {
                            id: envelope
                            anchors.fill: parent
                            // repainted only when a peak grows
                            readonly property string key: [root.pk.accel, root.pk.brake, root.pk.left, root.pk.right].map(function (x) { return x.toFixed(2) }).join()
                            onKeyChanged: requestPaint()
                            onPaint: {
                                var ctx = getContext("2d"), c = 220, s = root.pxPerG
                                ctx.reset()
                                var up = Math.min(1.05, root.pk.brake) * s, down = Math.min(1.05, root.pk.accel) * s
                                var left = Math.min(1.05, root.pk.right) * s, right = Math.min(1.05, root.pk.left) * s
                                if (up + down + left + right < 4)
                                    return
                                // four quarter ellipses through the peaks (felt: right turns push left)
                                ctx.beginPath()
                                var q = [[right, up, -Math.PI / 2, 0], [right, down, 0, Math.PI / 2], [left, down, Math.PI / 2, Math.PI], [left, up, Math.PI, 1.5 * Math.PI]]
                                for (var i = 0; i < 4; ++i)
                                    for (var a = q[i][2]; a <= q[i][3] + 0.001; a += Math.PI / 24)
                                        ctx.lineTo(c + Math.max(q[i][0], 1) * Math.cos(a), c + Math.max(q[i][1], 1) * Math.sin(a))
                                ctx.closePath()
                                ctx.fillStyle = Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.13)
                                ctx.fill()
                                ctx.strokeStyle = Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.5)
                                ctx.lineWidth = 1.5
                                ctx.stroke()
                            }
                        }
                    }

                    // Slider (no lateral G): a vertical track, 0 g in the middle, BRAKE above, ACCEL below.
                    Item {
                        anchors.fill: parent
                        visible: !root.circle
                        Rectangle { x: 192; y: 20; width: 56; height: 400; radius: 28; color: Theme.raised }
                        Rectangle { x: 176; y: 219; width: 88; height: 2; color: Theme.textDim }
                        Repeater {
                            model: [[-0.5, "0.5"], [0.5, "0.5"], [-1, "1.0 g"], [1, "1.0 g"]]
                            Item {
                                y: 220 + modelData[0] * root.pxPerG
                                Rectangle { x: 180; y: -1; width: 12; height: 1.5; color: Theme.textDim; visible: Math.abs(modelData[0]) < 1 }
                                Text { x: 170 - width; y: -height / 2; text: modelData[1]; font.family: Theme.fontFamily; font.pixelSize: 14; color: Theme.textDim }
                            }
                        }
                        Label { x: 280; y: 28; text: "Brake"; font.pixelSize: 15 }
                        Label { x: 280; y: 394; text: "Accel"; font.pixelSize: 15 }
                        Repeater {  // this drive's peaks: brake above, accel below
                            model: [[-root.pk.brake], [root.pk.accel]]
                            Item {
                                visible: modelData[0] !== 0
                                y: 220 + Math.max(-1.05, Math.min(1.05, modelData[0])) * root.pxPerG
                                Rectangle { x: 186; y: -1.5; width: 68; height: 3; radius: 1.5; color: Theme.accent }
                                Text { x: 266; y: -height / 2; text: Math.abs(modelData[0]).toFixed(2); font.family: Theme.fontFamily; font.pixelSize: 18; color: Theme.accent }
                            }
                        }
                    }

                    // the ball (and the trail or the slider's fill): here unless its own window shows it
                    GBall { anchors.fill: parent; circle: root.circle; live: !root.ballOwn; visible: live }
                }

                Rectangle { anchors { left: parent.left; right: parent.right; bottom: peaks.top; bottomMargin: 14 } height: 1; color: Theme.hairline }
                Row {
                    id: peaks
                    anchors.bottom: parent.bottom
                    width: parent.width
                    Repeater {
                        model: root.circle ? [["Accel", "accel"], ["Brake", "brake"], ["Left", "left"], ["Right", "right"]] : [["Accel", "accel"], ["Brake", "brake"]]
                        Column {
                            width: peaks.width / (root.circle ? 4 : 2)
                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: root.pk[modelData[1]].toFixed(2); font.family: Theme.fontFamily; font.pixelSize: 36; font.weight: Font.Light; color: Theme.text }
                            Label { anchors.horizontalCenter: parent.horizontalCenter; text: modelData[0]; font.pixelSize: 15 }
                        }
                    }
                }
            }

            // Speed and the run
            Card {
                id: speedCard
                x: gcard.width + Theme.gap
                width: parent.width - x
                height: 300
                Label { text: "Speed" }
                Row {
                    y: 26
                    spacing: 12
                    Text { id: spd; text: perf.speed < 0 ? "--" : "" + root.kmh(perf.speed); font.family: Theme.fontFamily; font.pixelSize: 168; font.weight: Font.Light; color: Theme.text }
                    Text { anchors.baseline: spd.baseline; text: root.unit; font.family: Theme.fontFamily; font.pixelSize: 40; color: Theme.textDim }
                }
                Column {
                    anchors.right: parent.right
                    y: 8
                    spacing: 6
                    Row {
                        anchors.right: parent.right
                        spacing: 10
                        readonly property bool on: perf.state === "running" || perf.state === "ready"
                        Rectangle { visible: parent.on; width: 10; height: 10; radius: 5; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
                        Text {
                            text: ({ idle: "Stop to start", ready: "Ready", running: "Running", done: "Done" })[perf.state]
                            font.family: Theme.fontFamily; font.pixelSize: 22; font.letterSpacing: 2; font.capitalization: Font.AllUppercase
                            color: parent.on ? Theme.accent : Theme.textDim
                        }
                    }
                    Row {
                        anchors.right: parent.right
                        spacing: 6
                        Text { id: timer; text: perf.state === "idle" ? "—" : perf.elapsed.toFixed(2); font.family: Theme.fontFamily; font.pixelSize: 72; font.weight: Font.Light; color: Theme.text }
                        Text { anchors.baseline: timer.baseline; text: "s"; font.family: Theme.fontFamily; font.pixelSize: 28; color: Theme.textDim }
                    }
                    Text {  // two lines when done: on one line it ran into a 3-digit speed on the left
                        anchors.right: parent.right
                        horizontalAlignment: Text.AlignRight
                        visible: perf.state === "running" || perf.state === "done"
                        text: Math.round(perf.distance) + " m" + (perf.state === "done" ? "\ntop " + root.kmh(perf.top) + " " + root.unit : "")
                        font.family: Theme.fontFamily; font.pixelSize: 24; color: Theme.textDim
                    }
                }
                // speed bar, 0..160 km/h, ticks at the run targets
                Item {
                    anchors.bottom: parent.bottom
                    width: parent.width; height: 40
                    Rectangle { width: parent.width; height: 10; radius: 5; color: Theme.raised }
                    Rectangle {
                        width: Math.max(height, parent.width * Math.min(1, Math.max(0, perf.speed) / 160)); height: 10; radius: 5
                        color: Theme.accent
                        Behavior on width { enabled: root.glide; NumberAnimation { duration: 50 } }
                        Rectangle { anchors.centerIn: parent; width: parent.width + 12; height: 22; radius: 11; color: Theme.accentGlow; z: -1 }
                    }
                    Repeater {
                        model: [50, 80, 100, 120]
                        Item {
                            x: parent.width * modelData / 160
                            Rectangle { x: -1; y: -4; width: 2; height: 18; radius: 1; color: Theme.textDim }
                            Text { x: -width / 2; y: 18; text: modelData; font.family: Theme.fontFamily; font.pixelSize: 16; color: Theme.textDim }
                        }
                    }
                }
            }

            // Times: this run and the best
            Card {
                x: speedCard.x
                y: speedCard.height + Theme.gap
                width: speedCard.width
                height: parent.height - y
                Item {
                    id: head
                    width: parent.width; height: 26
                    Label { text: "Times" }
                    Label { x: parent.width - 170 - width; text: "This run" }
                    Label { anchors.right: parent.right; text: "Best" }
                }
                Column {
                    id: rows
                    y: head.height + 4
                    width: parent.width
                    readonly property real rowH: (parent.height - y) / 5
                    readonly property var times: perf.times  // read once for all 5 rows
                    Repeater {
                        model: 5  // fixed rows reading perf.times, so 20 updates a second rebuild nothing
                        Item {
                            readonly property var r: rows.times[index]
                            readonly property bool dist: r.metres > 0
                            readonly property bool pend: r.time < 0
                            width: rows.width; height: rows.rowH
                            Rectangle { width: parent.width; height: 1; color: Theme.hairline }
                            Row {
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 12
                                Rectangle { visible: r.live; width: 8; height: 8; radius: 4; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
                                Text { text: r.name; font.family: Theme.fontFamily; font.pixelSize: 28; color: r.live ? Theme.accent : Theme.text }
                            }
                            Row {
                                anchors { right: parent.right; rightMargin: 170; verticalCenter: parent.verticalCenter }
                                spacing: 6
                                Rectangle {
                                    visible: r.newBest
                                    width: bestText.width + 20; height: 28; radius: 14; color: Theme.accent
                                    anchors.verticalCenter: parent.verticalCenter
                                    Text { id: bestText; anchors.centerIn: parent; text: "BEST"; font.family: Theme.fontFamily; font.pixelSize: 15; font.weight: Font.DemiBold; font.letterSpacing: 2; color: Theme.onAccent }
                                }
                                Item { visible: r.newBest; width: 8; height: 1 }
                                Text {
                                    id: val
                                    text: !pend ? r.time.toFixed(2)
                                          : perf.state === "done" ? "not reached"
                                          : perf.state === "running" && dist ? Math.round(perf.distance) + " / " + Math.round(r.metres) + " m"
                                          : "—"
                                    font.family: Theme.fontFamily; font.pixelSize: pend ? 24 : 28
                                    color: r.live ? Theme.accent : pend ? Theme.textDim : Theme.text
                                }
                                Text {
                                    visible: !pend
                                    anchors.baseline: val.baseline
                                    text: "s" + (r.trap >= 0 ? " · " + root.kmh(r.trap) + " " + root.unit : "")
                                    font.family: Theme.fontFamily; font.pixelSize: 20; color: Theme.textDim
                                }
                            }
                            Text {
                                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                                text: root.num(r.best, 2)
                                font.family: Theme.fontFamily; font.pixelSize: 24; color: Theme.textDim
                            }
                        }
                    }
                }
            }
        }
        PerformanceSettings { anchors.fill: parent; visible: root.settingsShown }
    }
    property bool settingsShown: false  // follows win.perfSettings when the swap reaches it
    Connections { target: win; onPerfSettingsChanged: root.visible ? swap.restart() : root.settingsShown = win.perfSettings }
    onVisibleChanged: if (!visible) win.perfSettings = false  // the screen opens on its main view again
    SequentialAnimation {
        id: swap
        onRunningChanged: win.motion(running)
        NumberAnimation { target: shift; property: "opacity"; to: 0; duration: 120; easing.type: Easing.InQuad }
        ScriptAction { script: { root.settingsShown = win.perfSettings; shift.y = 24 } }
        ParallelAnimation {
            NumberAnimation { target: shift; property: "opacity"; to: 1; duration: 220; easing.type: Easing.OutCubic }
            NumberAnimation { target: shift; property: "y"; to: 0; duration: 220; easing.type: Easing.OutCubic }
        }
    }
}
