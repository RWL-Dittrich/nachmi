// Energy details (design EnergyStats), opened by the details button in Energy's trip card: the learned battery capacity
// and what it is learned from, and this trip's consumption from the car and from the battery %. Reads only: all of it
// is `energy.stats` (src/car/Energy). One control: Reset (two taps, as on About) forgets the learned capacity.
import QtQuick 2.5
import ".."
import "../components"

Item {
    id: es
    signal back()
    readonly property var s: energy.stats
    readonly property real mi: 1.609344
    readonly property string consUnit: win.miles ? "kWh/100 mi" : "kWh/100 km"
    function cons(per100) { return !(per100 >= 0) ? "--" : (win.miles ? per100 * mi : per100).toFixed(1) }
    function dist(km) { return (win.miles ? km / mi : km).toFixed(0) + (win.miles ? " mi" : " km") }
    readonly property var vals: (s.barValues || []).slice(-12)
    // The row values live here, not in the Repeater models: a model that changes rebuilds every row.
    // 46 kWh: the e-208 2019-2023's usable capacity when new
    readonly property var capVals: [s.capacity ? Math.round(s.capacity / 46 * 100) : "--", s.capacity ? (s.capacity / 100).toFixed(2) : "--"]
    readonly property var winVals: [s.windowTrips !== undefined ? String(s.windowTrips) : "--",
                                    s.windowKwh !== undefined ? s.windowKwh.toFixed(1) + " kWh" : "--",
                                    s.windowPct !== undefined ? s.windowPct.toFixed(1) + " %" : "--"]
    readonly property var tripVals: [cons(s.carPer100), cons(s.batteryPer100)]
    property bool armed: false
    Timer { id: disarm; interval: 4000; onTriggered: es.armed = false }
    onVisibleChanged: armed = false

    SectionHeader {
        id: header
        width: parent.width
        icon: "charge"
        title: "Energy details"
        hint: "From the car's 5-minute consumption and the battery %"
        onBack: es.back()
    }

    Row {
        id: cards
        y: header.height + Theme.gap
        width: parent.width
        height: parent.height - y
        spacing: Theme.gap
        readonly property real cardW: (width - 2 * spacing) / 3

        Card {
            width: cards.cardW; height: parent.height
            Column {
                width: parent.width
                spacing: 10
                CardTitle { height: 40; icon: "charge"; text: "Battery capacity" }
                Text { text: s.capacity !== undefined ? s.capacity.toFixed(1) : "--"; font.family: Theme.fontFamily; font.pixelSize: 120; font.weight: Font.Light; color: Theme.text; height: 124 }
                Text { text: "kWh usable"; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim }
                Text {
                    width: parent.width; wrapMode: Text.WordWrap
                    text: s.learnedKm > 0 ? "Learned from " + dist(s.learnedKm)
                                          : "Default until " + dist(s.minKm || 100) + " are learned · " + dist(s.windowKm || 0) + " so far"
                    font.family: Theme.fontFamily; font.pixelSize: 18; color: Theme.textDim
                }
                Rectangle { width: parent.width; height: 1; color: Theme.hairline }
                Row {
                    width: parent.width
                    Repeater {
                        model: [{ u: "%", l: "Health vs new" }, { u: "kWh", l: "Per 1 % battery" }]
                        Column {
                            width: parent.width / 2
                            Row {
                                spacing: 6
                                Text { id: hv; text: es.capVals[index]; font.family: Theme.fontFamily; font.pixelSize: 44; font.weight: Font.Light; color: Theme.text }
                                Text { anchors.baseline: hv.baseline; text: modelData.u; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim }
                            }
                            Label { text: modelData.l; font.pixelSize: 15 }
                        }
                    }
                }
                Label { text: "Each trip"; font.pixelSize: 15 }
                BarChart {
                    width: parent.width; height: 96
                    slots: 10
                    min: 35; max: 50
                    grid: [40, 45]
                    values: s.legCaps || []
                    lastLive: true
                    average: s.capacity !== undefined ? s.capacity : -1
                }
            }
        }

        Card {
            width: cards.cardW; height: parent.height
            Column {
                width: parent.width
                spacing: 8
                CardTitle { height: 40; icon: "ruler"; text: "Learning window" }
                Item {
                    width: parent.width; height: 40
                    Text { anchors.verticalCenter: parent.verticalCenter; text: "Distance"; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim }
                    Text {
                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        text: dist(s.windowKm || 0) + " <font color='" + Theme.textDim + "'>of " + dist(s.learnKm || 1000) + "</font>"
                        textFormat: Text.StyledText
                        font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.text
                    }
                }
                Rectangle {
                    width: parent.width; height: 16; radius: 8
                    color: Theme.raised
                    Rectangle {
                        width: Math.max(16, parent.width * Math.min(1, (s.windowKm || 0) / (s.learnKm || 1000)))
                        height: parent.height; radius: 8
                        color: Theme.accent
                        visible: (s.windowKm || 0) > 0
                        Behavior on width { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }  // a bar filling: small motion
                    }
                }
                Repeater {
                    model: ["Trips", "Car's energy", "Battery used"]
                    Item {
                        width: parent.width; height: 44
                        Rectangle { width: parent.width; height: 1; color: Theme.hairline; visible: index > 0 }
                        Text { anchors.verticalCenter: parent.verticalCenter; text: modelData; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim }
                        Text { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; text: es.winVals[index]; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.text }
                    }
                }
                Item {
                    width: parent.width; height: Theme.touchMin
                    Text { anchors.verticalCenter: parent.verticalCenter; text: "Learn again"; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.text }
                    HmiButton {
                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        width: 150; height: Theme.touchMin; radius: height / 2; fill: "transparent"; fontSize: 20
                        tint: Theme.heat
                        text: es.armed ? "Tap again" : "Reset"
                        onClicked: {
                            if (!es.armed) { es.armed = true; disarm.restart(); return }
                            es.armed = false
                            energy.resetCapacity()
                            win.notify("Learned capacity reset")
                        }
                    }
                }
            }
            Text {
                id: windowNote
                anchors.bottom: parent.bottom
                width: parent.width; wrapMode: Text.WordWrap; lineHeight: 1.2
                text: "Capacity = car's energy ÷ battery used, newest " + dist(s.learnKm || 1000) + ". Trips with charging left out."
                font.family: Theme.fontFamily; font.pixelSize: 18; color: Theme.textDim
            }
        }

        Card {
            width: cards.cardW; height: parent.height
            Column {
                width: parent.width
                spacing: 10
                CardTitle { height: 40; icon: "speed"; text: "This trip" }
                Row {
                    width: parent.width
                    Repeater {
                        model: [{ l: "Car", c: Theme.text }, { l: "Battery %", c: Theme.textDim }]
                        Column {
                            width: parent.width / 2
                            Text { text: es.tripVals[index]; font.family: Theme.fontFamily; font.pixelSize: 72; font.weight: Font.Light; color: modelData.c }
                            Label { text: modelData.l; font.pixelSize: 15 }
                        }
                    }
                }
                Text { text: consUnit; font.family: Theme.fontFamily; font.pixelSize: 18; color: Theme.textDim }
                Label { text: "5-minute values"; font.pixelSize: 15 }
                Item {
                    width: parent.width; height: 130
                    BarChart {
                        anchors.fill: parent
                        slots: 12
                        max: es.vals.some(function (v) { return v > 25 }) ? 40 : 30
                        grid: max > 30 ? [10, 20, 30] : [10, 20]
                        values: es.vals.map(function (v) { return win.miles ? v * mi : v })
                        lastLive: true
                    }
                    Text {
                        anchors.centerIn: parent
                        visible: es.vals.length === 0
                        text: "First value after 5 minutes of driving"
                        font.family: Theme.fontFamily; font.pixelSize: 18; color: Theme.textDim
                    }
                }
            }
            Text {
                anchors.bottom: parent.bottom
                width: parent.width; wrapMode: Text.WordWrap; lineHeight: 1.2
                text: "The car's figure is used once it has one; the battery % only before that."
                font.family: Theme.fontFamily; font.pixelSize: 18; color: Theme.textDim
            }
        }
    }
}
