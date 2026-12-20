// Climate: temperature dial, airflow card and the toggle bar; values from main.qml. Buttons with an `order` send
// it to the car when writes allow that id (ADR-0009); the rest stay "Not implemented". Signal mapping per
// control: the design system's ClimateScreen.
import QtQuick 2.5
import QtQuick.Window 2.2
import ".."
import "../components"

Item {
    readonly property real cardW: (width - Theme.gap) / 2
    readonly property real barH: 112

    // Temperature: 270° dial from LO to HI between round steppers.
    Card {
        id: temp
        width: parent.cardW
        height: parent.height - parent.barH - Theme.gap
        Row {
            spacing: 16
            Label { text: "Temperature" }
            NotImplemented { anchors.verticalCenter: parent.verticalCenter; visible: !win.canWrite(253) }
        }
        HmiButton {
            anchors.verticalCenter: dial.verticalCenter
            width: Theme.stepperSize; height: width; radius: width / 2
            icon: "minus"; notice: "Temperature"; order: 254; caption: false
        }
        // 270° dial as in the design system's ClimateScreen: LO..HI = the car's own range (14..28 °C around a 21 °C
        // centre, car-controls/climate-endpoints.md §2.1), value arc accent -> heat, glowing knob.
        Canvas {
            id: dial
            readonly property string t: win.car.online ? "" + win.car.tempLeft : ""
            readonly property real lo: 14
            readonly property real hi: 28
            // share of the sweep, NaN = no data or off
            readonly property real frac: t === "LO" ? 0 : t === "HI" ? 1 : t === "" || t === "-1" || t === "undefined" ? NaN
                                         : Math.max(0, Math.min(1, (parseFloat(t) - lo) / (hi - lo)))
            anchors.centerIn: parent
            anchors.verticalCenterOffset: 16
            width: 340
            height: 340
            onFracChanged: requestPaint()
            onPaint: {
                var ctx = getContext("2d"), c = width / 2, r = width * 150 / 360, a0 = 0.75 * Math.PI
                ctx.reset()
                // Qt 5.15 paints a Canvas 1/ratio too large when the device-pixel ratio is below 1 (laptop with
                // QT_SCALE_FACTOR < 1); undo that. Ratio 1 on the unit: no change.
                var k = Screen.devicePixelRatio < 1 ? Screen.devicePixelRatio : 1
                ctx.scale(k, k)
                ctx.lineWidth = 12
                ctx.lineCap = "round"
                ctx.strokeStyle = "" + Theme.raised
                ctx.beginPath(); ctx.arc(c, c, r, a0, a0 + 1.5 * Math.PI, false); ctx.stroke()
                if (isNaN(frac))
                    return
                var a = a0 + 1.5 * Math.PI * frac
                var g = ctx.createLinearGradient(c - r, 0, c + r, 0)
                g.addColorStop(0, "" + Theme.accent)
                g.addColorStop(1, "" + Theme.heat)
                ctx.strokeStyle = g
                ctx.beginPath(); ctx.arc(c, c, r, a0, a, false); ctx.stroke()
                ctx.shadowColor = "" + Theme.accent
                ctx.shadowBlur = 10
                ctx.fillStyle = "" + Theme.text
                ctx.beginPath(); ctx.arc(c + r * Math.cos(a), c + r * Math.sin(a), 14, 0, 2 * Math.PI); ctx.fill()
            }
            Text {
                x: dial.width * 74 / 360 - width / 2; y: dial.height * 316 / 360
                text: "LO"; font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; color: Theme.textDim
            }
            Text {
                x: dial.width * 286 / 360 - width / 2; y: dial.height * 316 / 360
                text: "HI"; font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; color: Theme.textDim
            }
            Column {
                id: centre
                anchors.centerIn: parent
                Label { anchors.horizontalCenter: parent.horizontalCenter; text: "Cabin" }
                Row {
                    id: numberRow
                    anchors.horizontalCenter: parent.horizontalCenter
                    Text {
                        id: setTemp
                        text: win.tempText(win.car.tempLeft)
                        font.family: Theme.fontFamily; font.pixelSize: Theme.fontDisplay; font.weight: Font.Light; color: Theme.text
                    }
                    Text {
                        anchors.top: setTemp.top; anchors.topMargin: 14
                        visible: win.tempIsNumber(win.car.tempLeft)
                        text: "°"; font.family: Theme.fontFamily; font.pixelSize: 40; color: Theme.textDim
                    }
                }
            }
            // AUTO sits apart from the centred value (so nothing moves when it toggles), as far below the number as
            // CABIN is above it: 23 px between glyphs in Peugeot, + AUTO's 14 px cap height = 37 below the baseline.
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                y: centre.y + numberRow.y + setTemp.baselineOffset + 37 - baselineOffset
                visible: win.autoOn
                text: "AUTO"; font.family: Theme.fontFamily; font.pixelSize: 20; font.letterSpacing: 2.8; color: Theme.accent
            }
        }
        HmiButton {
            anchors { verticalCenter: dial.verticalCenter; right: parent.right }
            width: Theme.stepperSize; height: width; radius: width / 2
            icon: "plus"; notice: "Temperature"; order: 253; caption: false
        }
    }

    // Airflow: fan level bars between steppers, then air distribution.
    Card {
        x: temp.width + Theme.gap
        width: parent.cardW
        height: temp.height
        Row {
            spacing: 16
            Label { text: "Fan" }
            NotImplemented { anchors.verticalCenter: parent.verticalCenter; visible: !win.canWrite(257) }
        }
        Text {
            anchors.right: parent.right
            text: win.fanText === "AUTO" ? "AUTO" : win.fanText + " / 8"
            font.family: Theme.fontFamily; font.pixelSize: Theme.fontTitle; color: win.fanText === "AUTO" ? Theme.accent : Theme.textDim
        }
        HmiButton {
            anchors.verticalCenter: bars.verticalCenter
            width: Theme.stepperSize; height: width; radius: width / 2
            icon: "minus"; notice: "Fan"; order: 258; caption: false
        }
        Row {
            id: bars
            anchors.horizontalCenter: parent.horizontalCenter
            y: 80
            height: 150
            spacing: 12
            Repeater {
                model: 8
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: 26
                    height: 150 * (0.22 + 0.78 * index / 7)
                    radius: 13
                    color: index < win.fanSpeed ? Theme.accent : Theme.raised
                }
            }
        }
        HmiButton {
            anchors { verticalCenter: bars.verticalCenter; right: parent.right }
            width: Theme.stepperSize; height: width; radius: width / 2
            icon: "plus"; notice: "Fan"; order: 257; caption: false
        }
        Row {
            anchors.bottom: parent.bottom
            spacing: Theme.gap
            readonly property real w: (parent.width - 2 * Theme.gap) / 3
            // the car's Head is the windscreen, Body the face, Feet the feet (owner, 2026-11-01); icons as in other cars
            HmiButton { width: parent.w; height: 96; icon: "air-windscreen"; iconSize: 52; notice: "Windscreen"; active: win.airTo([4, 6, 7, 8]); order: 261 }
            HmiButton { width: parent.w; height: 96; icon: "air-face"; iconSize: 52; notice: "Face"; active: win.airTo([3, 5, 7, 8]); order: 260 }
            HmiButton { width: parent.w; height: 96; icon: "air-feet"; iconSize: 52; notice: "Feet"; active: win.airTo([2, 5, 6, 8]); order: 259 }
        }
    }

    // Toggle bar with the vendor's dot separators.
    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: parent.barH
        radius: height / 2
        color: Theme.surface
        border.color: Theme.hairline
        // Buttons first (A/C, AUTO), then the car's states that only its own keys change (OFF, Recirculate, A/C MAX):
        // status lights, not buttons (owner, 2026-11-01): a dot and the name, lit accent when on, no pill, no press.
        Row {
            id: pills
            anchors.centerIn: parent
            readonly property var names: ["A/C", "AUTO"]  // Pre-condition and Seats left out: no write ids / physical key only (owner, 2026-10-31, 2026-11-01)
            readonly property var orders: [265, 266]
            spacing: 8
            Repeater {
                model: pills.names
                Row {
                    spacing: 8
                    Rectangle {
                        visible: index > 0
                        width: 6; height: 6; radius: 3
                        color: Theme.accent
                        opacity: 0.7
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    HmiButton {
                        width: 220; height: Theme.touchMin; radius: height / 2
                        text: modelData; fontSize: 22; flat: true; order: pills.orders[index]
                        active: [win.acOn, win.autoOn][index]
                    }
                }
            }
            Rectangle { width: 1; height: 44; color: Theme.hairline; anchors.verticalCenter: parent.verticalCenter }
            Item { width: 28; height: 1 }
            Repeater {
                id: lightRows
                // a fixed count: changed values update the rows in place instead of rebuilding them
                readonly property var rows: [ { name: "OFF", on: win.climateOff }, { name: "Recirculate", on: win.recircOn }, { name: "A/C MAX", on: win.acMaxOn } ]
                model: 3
                Row {
                    spacing: 12
                    height: Theme.touchMin
                    Item { width: index > 0 ? 28 : 0; height: 1 }
                    Rectangle {
                        width: 10; height: 10; radius: 5
                        anchors.verticalCenter: parent.verticalCenter
                        color: lightRows.rows[index].on ? Theme.accent : Theme.raised
                        border.color: lightRows.rows[index].on ? "transparent" : Theme.hairlineStrong
                        Behavior on color { ColorAnimation { duration: 150 } }
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: lightRows.rows[index].name
                        font.family: Theme.fontFamily
                        font.pixelSize: 18  // the label style: status, not a control
                        font.weight: Font.Medium
                        font.capitalization: Font.AllUppercase
                        font.letterSpacing: 2.5
                        color: lightRows.rows[index].on ? Theme.accent : Theme.textDim
                    }
                }
            }
        }
    }
}
