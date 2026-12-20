// Flame calibration (design PerformanceCalibration), opened by "Measured pulls" in PerformanceSettings: the car's
// acceleration by speed from the kept hard pulls (faint lines), the line the flames use (perf.gFull) and the e-208
// estimate (dashed), with the pulls listed newest first. All from perf.calibration (src/car/Performance). Static: drawn
// when shown and when a pull is kept or the calibration reset.
import QtQuick 2.5
import ".."
import "../components"

Item {
    id: cal
    signal back()
    readonly property var calib: perf.calibration
    readonly property var pulls: calib.pulls

    SectionHeader {
        id: header
        width: parent.width
        icon: "speed"
        title: "Flame calibration"
        hint: "Full flames at 90 % of the line"
        onBack: cal.back()
    }

    Card {
        id: chartCard
        y: header.height + Theme.gap
        width: parent.width - pullsCard.width - Theme.gap
        height: parent.height - y
        Row {
            spacing: 10
            Label { id: chartLabel; text: "Acceleration by speed" }
            Text { anchors.baseline: chartLabel.baseline; text: "(km/h)"; font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; color: Theme.textDim }
        }
        // the plot: 0-200 km/h across, 0-0.6 g up; the axis labels sit left of it and under it
        Item {
            id: plot
            x: 56; y: 48
            width: parent.width - x - 16
            height: parent.height - y - 30 - legend.height - 18
            function px(kmh) { return kmh / 200 * width }
            function py(g) { return height - Math.max(0, Math.min(0.6, g)) / 0.6 * height }
            Repeater {
                model: [0.2, 0.4, 0.6]
                Item {
                    Rectangle { x: 0; y: plot.py(modelData); width: plot.width; height: 1; color: Theme.hairline }
                    Text {
                        x: -12 - width; y: plot.py(modelData) - height / 2
                        text: modelData.toFixed(1) + " g"; font.family: Theme.fontFamily; font.pixelSize: 16; color: Theme.textDim
                    }
                }
            }
            Rectangle { y: plot.height; width: plot.width; height: 1; color: Theme.hairlineStrong }
            Repeater {
                model: [0, 50, 100, 150, 200]
                Text {
                    x: plot.px(modelData) - width / 2; y: plot.height + 8
                    text: modelData; font.family: Theme.fontFamily; font.pixelSize: 16; color: Theme.textDim
                }
            }
            Canvas {
                id: canvas
                anchors.fill: parent
                function line(ctx, values, dash) {  // values: g per 10 km/h bin (0 = none), drawn at the bin centres
                    var on = true, run = false
                    ctx.beginPath()
                    for (var b = 0; b < values.length; ++b) {
                        if (values[b] <= 0) { run = false; continue }
                        var x = plot.px(b * 10 + 5), y = plot.py(values[b])
                        if (run) ctx.lineTo(x, y); else ctx.moveTo(x, y)
                        run = true
                    }
                    ctx.stroke()
                }
                function dashed(ctx, values) {  // Context2D in Qt 5.5 has no setLineDash: 6 px on, 6 px off by hand
                    ctx.beginPath()
                    var pts = []
                    for (var b = 0; b < values.length; ++b) pts.push([plot.px(b * 10 + 5), plot.py(values[b])])
                    var left = 6, draw = true
                    for (var i = 1; i < pts.length; ++i) {
                        var x0 = pts[i - 1][0], y0 = pts[i - 1][1], dx = pts[i][0] - x0, dy = pts[i][1] - y0
                        var len = Math.sqrt(dx * dx + dy * dy), at = 0
                        while (at < len) {
                            var step = Math.min(left, len - at)
                            var a = at / len, e = (at + step) / len
                            if (draw) { ctx.moveTo(x0 + dx * a, y0 + dy * a); ctx.lineTo(x0 + dx * e, y0 + dy * e) }
                            at += step; left -= step
                            if (left <= 0) { left = 6; draw = !draw }
                        }
                    }
                    ctx.stroke()
                }
                onPaint: {
                    var ctx = getContext("2d")
                    ctx.reset()
                    ctx.lineJoin = "round"; ctx.lineCap = "round"
                    ctx.strokeStyle = Theme.textDim; ctx.lineWidth = 2
                    dashed(ctx, cal.calib.prior)
                    ctx.strokeStyle = Theme.accent; ctx.globalAlpha = 0.35
                    for (var i = 0; i < cal.pulls.length; ++i) line(ctx, cal.pulls[i].g)
                    ctx.globalAlpha = 1
                    ctx.strokeStyle = Theme.accentGlow; ctx.lineWidth = 12
                    line(ctx, cal.calib.curve)
                    ctx.strokeStyle = Theme.accent; ctx.lineWidth = 4
                    line(ctx, cal.calib.curve)
                }
                Connections { target: perf; onCalibrationChanged: canvas.requestPaint() }
                onVisibleChanged: if (visible) requestPaint()
            }
        }
        Row {
            id: legend
            anchors.bottom: parent.bottom
            spacing: 28
            Repeater {
                // name, line width, colour, opacity, dashed
                model: [["Calibration", 4, Theme.accent, 1, false], ["Measured pull", 2, Theme.accent, 0.35, false],
                        ["Estimate", 2, Theme.textDim, 1, true]]
                Row {
                    id: kind
                    readonly property var k: modelData
                    spacing: 10
                    Row {  // a short line of the kind: solid, or three dashes
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 5
                        Repeater {
                            model: kind.k[4] ? 3 : 1
                            Rectangle { width: kind.k[4] ? 6 : 28; height: kind.k[1]; radius: height / 2; color: kind.k[2]; opacity: kind.k[3] }
                        }
                    }
                    Text { text: kind.k[0]; font.family: Theme.fontFamily; font.pixelSize: 17; color: Theme.textDim }
                }
            }
        }
    }

    Card {
        id: pullsCard
        anchors.right: parent.right
        y: chartCard.y
        width: 440
        height: chartCard.height
        Label { text: "Measured pulls" }
        Text {
            anchors.right: parent.right
            text: cal.pulls.length + " of 10"; font.family: Theme.fontFamily; font.pixelSize: 18; color: Theme.textDim
        }
        ListView {
            y: 40
            width: parent.width
            height: parent.height - y - note.height - 12
            clip: true
            model: cal.pulls
            delegate: Item {
                width: parent ? parent.width : 0
                height: 64
                Rectangle { width: parent.width; height: 1; color: Theme.hairline; visible: index > 0 }
                Column {  // when, and the speeds it covered under it
                    anchors.verticalCenter: parent.verticalCenter
                    Text { text: modelData.label; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.text }
                    Text {
                        text: "at " + modelData.bestKmh + " km/h · " + modelData.from + "–" + modelData.to + " km/h"
                        font.family: Theme.fontFamily; font.pixelSize: 17; color: Theme.textDim
                    }
                }
                Text {
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    text: modelData.best.toFixed(2) + " g"; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.text
                }
            }
            Text {
                visible: cal.pulls.length === 0
                width: parent.width; wrapMode: Text.WordWrap; y: 12
                text: "No hard pulls measured yet. Pull hard on the Performance screen; the estimate is used until then."
                font.family: Theme.fontFamily; font.pixelSize: 20; color: Theme.textDim
            }
        }
        Text {
            id: note
            anchors.bottom: parent.bottom; width: parent.width; wrapMode: Text.WordWrap
            text: "The line is the average of the three strongest pulls at each speed."
            font.family: Theme.fontFamily; font.pixelSize: 17; color: Theme.textDim
        }
    }
}
