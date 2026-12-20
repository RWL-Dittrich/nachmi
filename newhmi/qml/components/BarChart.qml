// Small bar graph of the Energy screen (design EnergyScreen): rounded accent bars, a label under each, gridlines with
// their values at the right end, an optional dashed average line. With `lastLive` the bars before the last are dimmed
// and the last one's label is accent (the Trips card: finished trips, then "Now").
import QtQuick 2.5
import ".."

Item {
    id: chart
    property var values: []
    property var labels: []
    property int slots: 16
    property real max: 25
    property real min: 0  // the axis start (EnergyStats' capacities: 35)
    property var grid: [10, 20]
    property real average: -1  // dashed line; -1 = none
    property bool lastLive: false
    readonly property real plotW: width - 36  // room for the grid values
    readonly property real plotH: height - 30  // room for the labels
    function yOf(v) { return plotH - plotH * (Math.max(min, Math.min(v, max)) - min) / (max - min) }

    Repeater {
        model: chart.grid
        Item {
            y: chart.yOf(modelData)
            Rectangle { width: chart.plotW; height: 2; y: -1; color: Theme.hairline }
            Text { x: chart.plotW + 8; anchors.verticalCenter: parent.top; text: modelData; font.family: Theme.fontFamily; font.pixelSize: 15; color: Theme.textDim }
        }
    }
    Repeater {
        model: chart.values.length
        Item {
            readonly property real slot: chart.plotW / chart.slots
            readonly property real bw: Math.min(30, slot * 0.6)
            readonly property bool live: chart.lastLive && index === chart.values.length - 1
            // the newest bar grows in; the rest are rebuilt with it and stand still
            property bool grown: !(index === chart.values.length - 1 && chart.visible)
            x: index * slot
            width: slot
            height: chart.height
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: bw
                height: parent.grown ? Math.max(bw, chart.plotH - chart.yOf(chart.values[index])) : bw
                y: chart.plotH - height
                radius: bw / 2
                color: Theme.accent
                opacity: live || !chart.lastLive ? 1 : 0.55
                Behavior on height { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }  // small motion
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                y: chart.plotH + 6
                text: chart.labels[index] !== undefined ? chart.labels[index] : ""
                font.family: Theme.fontFamily; font.pixelSize: 15
                color: live ? Theme.accent : Theme.textDim
            }
            Component.onCompleted: grown = true
        }
    }
    Row {
        visible: chart.average >= 0
        y: chart.yOf(chart.average) - 1
        spacing: 8
        Repeater {
            model: Math.floor(chart.plotW / 14)
            Rectangle { width: 6; height: 2; color: Theme.text; opacity: 0.6 }
        }
    }
}
