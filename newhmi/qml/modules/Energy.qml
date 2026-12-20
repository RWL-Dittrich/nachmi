// Energy (design EnergyScreen): this trip's consumption, energy used, distance, average speed and battery; a bar per
// 10 km, the range trend and the last trips. From `energy` (src/car/Energy): the car's 5-minute consumption history
// (battery % before its first bar), odometer, range and speed.
// Opened from the range card on Home. One control: the details button in the trip card opens EnergyStats.
import QtQuick 2.5
import ".."
import "../components"

Item {
    id: root
    readonly property var t: energy.trip
    readonly property bool has: t.km !== undefined
    readonly property real mi: 1.609344
    readonly property string distUnit: win.miles ? "mi" : "km"
    readonly property string consUnit: win.miles ? "kWh/100 mi" : "kWh/100 km"
    function cons(per100) { return !(per100 >= 0) ? "--" : (win.miles ? per100 * mi : per100).toFixed(1) }
    function dist(km, d) { return (win.miles ? km / mi : km).toFixed(d) }
    // per 10 km bars, the newest 16
    readonly property var bins: energy.bins
    readonly property int binFrom: Math.max(0, bins.length - 16)
    // trips: the last finished ones, then this one ("Now") once it has a consumption
    readonly property var tripRows: {
        var rows = energy.trips.map(function (r) { return { per100: r.per100, label: dist(r.km, 0) } })
        if (has && t.per100 >= 0)
            rows.push({ per100: t.per100, label: "Now", now: true })
        return rows.slice(-6)
    }

    // the screen and its details page: a change between them is a screen change (README Motion, large)
    property bool statsShown: false  // follows stats when the swap reaches it
    property bool stats: false
    onStatsChanged: visible ? swap.restart() : statsShown = stats
    onVisibleChanged: if (!visible) stats = false  // the screen opens on its main view again
    SequentialAnimation {
        id: swap
        onRunningChanged: win.motion(running)
        NumberAnimation { target: shift; property: "opacity"; to: 0; duration: 120; easing.type: Easing.InQuad }
        ScriptAction { script: { root.statsShown = root.stats; shift.y = 24 } }
        ParallelAnimation {
            NumberAnimation { target: shift; property: "opacity"; to: 1; duration: 220; easing.type: Easing.OutCubic }
            NumberAnimation { target: shift; property: "y"; to: 0; duration: 220; easing.type: Easing.OutCubic }
        }
    }
    Item {
    id: shift
    width: parent.width; height: parent.height
    EnergyStats { anchors.fill: parent; visible: root.statsShown; onBack: root.stats = false }
    Item {
    anchors.fill: parent
    visible: !root.statsShown
    Card {
        id: trip
        width: 520
        height: parent.height
        Rectangle {  // soft accent glow from the top, fading out by the middle (design: the corner glow)
            x: -Theme.gutter + 1; y: -Theme.gutter + 1
            width: trip.width - 2; height: trip.height * 0.6
            radius: Theme.radiusLg - 1
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.10) }
                GradientStop { position: 1; color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0) }
            }
        }
        Label { id: tripLabel; text: "This trip" }
        // the details button (design EnergyScreen): opens EnergyStats
        Rectangle {
            id: detailsBtn
            anchors { right: parent.right; verticalCenter: tripLabel.verticalCenter }
            width: 56; height: 56; radius: 28
            color: Theme.raised
            border.color: Theme.hairlineStrong; border.width: 1
            opacity: detailsArea.pressed ? 0.7 : 1
            Behavior on opacity { enabled: !detailsArea.pressed; NumberAnimation { duration: 120 } }
            Icon { anchors.centerIn: parent; name: "about"; size: 28 }
            MouseArea { id: detailsArea; anchors.centerIn: parent; width: Theme.touchMin; height: Theme.touchMin; onClicked: root.stats = true }
        }
        Text {
            anchors { right: detailsBtn.left; rightMargin: 20; verticalCenter: tripLabel.verticalCenter }
            text: has ? "since " + Qt.formatTime(new Date(t.start), "hh:mm") : "No car data yet"
            font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim
        }
        Column {
            y: 70
            Text { text: has ? cons(t.per100) : "--"; font.family: Theme.fontFamily; font.pixelSize: 160; font.weight: Font.Light; color: Theme.text }
            Text { text: consUnit; font.family: Theme.fontFamily; font.pixelSize: Theme.fontTitle; color: Theme.textDim }
        }
        Grid {
            anchors.bottom: parent.bottom
            width: parent.width
            columns: 2
            Repeater {
                id: tripFacts
                // a fixed count: changed values update the rows in place instead of rebuilding them
                readonly property var rows: [
                    { v: has ? t.kwh.toFixed(1) : "--", u: "kWh", l: "Energy used" },
                    { v: has ? dist(t.km, 1) : "--", u: distUnit, l: "Distance" },
                    { v: has && t.kmh >= 0 ? dist(t.kmh, 0) : "--", u: win.miles ? "mph" : "km/h", l: "Average speed" },
                    { v: has ? t.socStart + " → " + t.soc : "--", u: "%", l: "Battery" }
                ]
                model: 4
                Item {
                    width: trip.width / 2 - Theme.gutter
                    height: 104
                    Rectangle { width: parent.width; height: 1; color: Theme.hairline }
                    Row {
                        y: 18
                        spacing: 6
                        Text { id: sv; text: tripFacts.rows[index].v; font.family: Theme.fontFamily; font.pixelSize: 44; font.weight: Font.Light; color: Theme.text }
                        Text { anchors.baseline: sv.baseline; text: tripFacts.rows[index].u; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim }
                    }
                    Label { y: 72; text: tripFacts.rows[index].l; font.pixelSize: 15 }
                }
            }
        }
    }

    Item {
        x: trip.width + Theme.gap
        width: parent.width - x
        height: parent.height

        Card {
            id: per10
            width: parent.width
            height: 300
            Label { text: win.miles ? "Per 10 km (6.2 mi)" : "Per 10 km" }
            Row {
                anchors.right: parent.right
                spacing: 6
                visible: has && t.per100 >= 0
                Text { id: avg; text: cons(t.per100); font.family: Theme.fontFamily; font.pixelSize: Theme.fontTitle; color: Theme.text }
                Text { anchors.baseline: avg.baseline; text: consUnit + " average"; font.family: Theme.fontFamily; font.pixelSize: 20; color: Theme.textDim }
            }
            BarChart {
                y: 54
                width: parent.width; height: parent.height - y
                max: win.miles ? 40 : 25
                grid: win.miles ? [10, 20, 30] : [10, 20]
                values: bins.slice(binFrom).map(function (v) { return win.miles ? v * mi : v })
                labels: bins.slice(binFrom).map(function (v, i) { return (binFrom + i + 1) * 10 })
                average: has && t.per100 >= 0 ? (win.miles ? t.per100 * mi : t.per100) : -1
            }
            Text {
                anchors.centerIn: parent
                visible: bins.length === 0
                text: "First bar after 10 km"
                font.family: Theme.fontFamily; font.pixelSize: Theme.fontControl; color: Theme.textDim
            }
        }

        Card {
            id: rangeCard
            y: per10.height + Theme.gap
            width: (parent.width - Theme.gap) / 2
            height: parent.height - y
            readonly property bool known: has && t.rangeStart >= 0
            Label { text: "Range" }
            Row {
                anchors.right: parent.right
                spacing: 6
                visible: rangeCard.known
                Text { id: lost; text: rangeCard.known ? "−" + win.distance(t.rangeStart - t.range) : ""; font.family: Theme.fontFamily; font.pixelSize: Theme.fontTitle; color: Theme.text }
                Text { anchors.baseline: lost.baseline; text: distUnit + " for " + (has ? win.distance(t.km) : 0) + " " + distUnit; font.family: Theme.fontFamily; font.pixelSize: 20; color: Theme.textDim }
            }
            // The car's range (accent) against a dashed line that loses 1 km per km driven: above it = beating the estimate.
            Canvas {
                id: rangePlot
                y: 54
                width: parent.width; height: parent.height - y
                readonly property var pts: energy.rangeTrend
                readonly property real w: width - 44
                readonly property real h: height - 30
                // scale: x from 0 to the next 20 km, y in 50 km steps around the range and the dashed line
                readonly property real kmMax: has ? Math.max(20, Math.ceil(t.km / 20) * 20) : 20
                readonly property var span: {
                    if (!rangeCard.known)
                        return [0, 100]
                    var lo = t.rangeStart - t.km, hi = t.rangeStart
                    for (var i = 0; i < pts.length; ++i) { lo = Math.min(lo, pts[i][1]); hi = Math.max(hi, pts[i][1]) }
                    return [Math.floor((lo - 10) / 50) * 50, Math.ceil((hi + 10) / 50) * 50]
                }
                readonly property var gridKm: {
                    var step = span[1] - span[0] > 150 ? 100 : 50, l = []
                    for (var g = span[0] + step; g <= span[1]; g += step) l.push(g)
                    return l
                }
                function xAt(km) { return w * km / kmMax }
                function yAt(r) { return h - h * (r - span[0]) / (span[1] - span[0]) }
                onPtsChanged: if (visible) requestPaint()  // Energy is hidden while driving; onVisibleChanged catches up
                onKmMaxChanged: if (visible) requestPaint()
                onSpanChanged: if (visible) requestPaint()
                onVisibleChanged: if (visible) requestPaint()
                onPaint: {
                    var ctx = getContext("2d"), p = pts
                    ctx.reset()
                    if (!rangeCard.known || p.length === 0)
                        return
                    var r0 = t.rangeStart
                    ctx.strokeStyle = Theme.hairline
                    ctx.lineWidth = 2
                    for (var i = 0; i < gridKm.length; ++i) { ctx.beginPath(); ctx.moveTo(0, yAt(gridKm[i])); ctx.lineTo(w, yAt(gridKm[i])); ctx.stroke() }
                    ctx.strokeStyle = Theme.textDim  // expected: 1 km of range per km, dashed
                    for (var d = 0; d < t.km; d += kmMax / 40) {
                        var e = Math.min(t.km, d + kmMax / 80)
                        ctx.beginPath(); ctx.moveTo(xAt(d), yAt(r0 - d)); ctx.lineTo(xAt(e), yAt(r0 - e)); ctx.stroke()
                    }
                    ctx.strokeStyle = Theme.accent
                    ctx.lineWidth = 3
                    ctx.lineJoin = "round"; ctx.lineCap = "round"
                    ctx.shadowColor = Theme.accent; ctx.shadowBlur = 6
                    ctx.beginPath()
                    ctx.moveTo(xAt(p[0][0]), yAt(p[0][1]))
                    for (var j = 1; j < p.length; ++j)
                        ctx.lineTo(xAt(p[j][0]), yAt(p[j][1]))
                    ctx.lineTo(xAt(t.km), yAt(t.range))
                    ctx.stroke()
                    ctx.shadowBlur = 8
                    ctx.fillStyle = Theme.text
                    ctx.beginPath(); ctx.arc(xAt(t.km), yAt(t.range), 7, 0, 2 * Math.PI); ctx.fill()
                }
                // axis values as Text: Canvas text ignores our font
                Repeater {
                    model: rangeCard.known ? rangePlot.gridKm : []
                    Text { x: rangePlot.w + 8; y: rangePlot.yAt(modelData) - height / 2; text: win.distance(modelData); font.family: Theme.fontFamily; font.pixelSize: 15; color: Theme.textDim }
                }
                Text { visible: rangeCard.known; y: rangePlot.h + 6; text: "0"; font.family: Theme.fontFamily; font.pixelSize: 15; color: Theme.textDim }
                Text { visible: rangeCard.known; x: rangePlot.w - width; y: rangePlot.h + 6; text: win.distance(rangePlot.kmMax) + " " + distUnit; font.family: Theme.fontFamily; font.pixelSize: 15; color: Theme.textDim }
            }
        }

        Card {
            x: rangeCard.width + Theme.gap
            y: rangeCard.y
            width: rangeCard.width
            height: rangeCard.height
            Label { text: "Trips" }
            Text { anchors.right: parent.right; text: consUnit; font.family: Theme.fontFamily; font.pixelSize: 20; color: Theme.textDim }
            BarChart {
                y: 54
                width: parent.width; height: parent.height - y
                slots: 6
                max: win.miles ? 40 : 25
                grid: win.miles ? [10, 20, 30] : [10, 20]
                values: tripRows.map(function (r) { return win.miles ? r.per100 * mi : r.per100 })
                labels: tripRows.map(function (r) { return r.label })
                lastLive: tripRows.length > 0 && tripRows[tripRows.length - 1].now === true
            }
            Text {
                anchors.centerIn: parent
                visible: tripRows.length === 0
                text: "No trips yet"
                font.family: Theme.fontFamily; font.pixelSize: Theme.fontControl; color: Theme.textDim
            }
        }
    }
    }
    }
}
