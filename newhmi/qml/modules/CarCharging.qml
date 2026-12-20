// Car settings, Charging (design: CarCharging; src/car/VehicleSettings: chargeStart, chargeDelayed, setCharging):
// delayed charging with its start time, and the battery beside it. The setter edits a local time; it is sent once,
// 1 s after the last tap, and the figures then follow the car. Read only without 215 and 216 in nachmi/writes.
import QtQuick 2.5
import ".."
import "../components"

Item {
    id: ch
    readonly property bool present: vehicle.revision >= 0 && (vehicle.chargeStart >= 0 || vehicle.raw(711) >= 0)
    readonly property bool can: vehicle.chargeWritable
    property int edit: -1  // minutes being set, -1 = follow the car
    // the switch shows a tap at once, greyed, until 711 follows (or 5 s pass)
    property int pendingOn: -1
    readonly property bool delayedShown: pendingOn >= 0 ? pendingOn === 1 : vehicle.chargeDelayed
    Connections { target: vehicle; onValuesChanged: if (ch.pendingOn >= 0 && vehicle.chargeDelayed === (ch.pendingOn === 1)) ch.pendingOn = -1 }
    Timer { id: pendingTimeout; interval: 5000; onTriggered: ch.pendingOn = -1 }
    readonly property int start: edit >= 0 ? edit : vehicle.chargeStart >= 0 ? vehicle.chargeStart : 23 * 60 + 30
    function two(n) { return (n < 10 ? "0" : "") + n }
    function clock(m) { return two(Math.floor(m / 60)) + ":" + two(m % 60) }
    function statusText() {
        return !present ? "Not on this car" : vehicle.chargeDelayed ? "<b>Delayed</b> · starts at " + clock(start) : "<b>Not delayed</b> · starts when plugged in"
    }
    function headerText() {
        return !present ? "" : !can ? "Read only: 215 and 216 are not in nachmi/writes"
             : vehicle.chargeDelayed ? "Charging starts at " + clock(start) : "Charging starts when plugged in"
    }
    function bump(step) {
        if (!can || !vehicle.chargeDelayed)
            return
        edit = (start + step + 1440) % 1440
        sendTimer.restart()
    }
    Timer { id: sendTimer; interval: 1000; onTriggered: { vehicle.setCharging(true, ch.edit); ch.edit = -1 } }

    Text {
        visible: !ch.present
        anchors.centerIn: parent
        text: "This car does not report delayed charging"
        font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim
    }

    Row {
        anchors.fill: parent
        spacing: Theme.gap
        visible: ch.present

        Card {
            width: (parent.width - Theme.gap) * 0.555; height: parent.height
            Item {
                width: parent.width; height: 56
                CardTitle {
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "clock"
                    text: "Delayed charging"
                }
                Switch { anchors { right: parent.right; verticalCenter: parent.verticalCenter } checked: ch.delayedShown; pending: ch.pendingOn >= 0; enabled: ch.can
                         onClicked: { var on = !ch.delayedShown; ch.pendingOn = on ? 1 : 0; pendingTimeout.restart(); vehicle.setCharging(on, ch.start) } }
            }
            Row {
                anchors.centerIn: parent
                anchors.verticalCenterOffset: -10
                spacing: 14
                SetterUnit { value: ch.two(Math.floor(ch.start / 60)); label: "Hour"; off: !ch.can || !vehicle.chargeDelayed
                             onUp: ch.bump(60); onDown: ch.bump(-60) }
                Text { text: ":"; font.family: Theme.fontFamily; font.pixelSize: 104; font.weight: Font.Light; color: Theme.textDim
                       anchors.verticalCenter: parent.verticalCenter; anchors.verticalCenterOffset: -20 }
                SetterUnit { value: ch.two(ch.start % 60); label: "Minute"; off: !ch.can || !vehicle.chargeDelayed
                             onUp: ch.bump(5); onDown: ch.bump(-5) }
            }
        }

        Card {
            width: (parent.width - Theme.gap) * 0.445; height: parent.height
            CardTitle {
                id: batHead
                height: 40
                icon: "charge"
                text: "Battery"
            }
            Column {
                y: batHead.height + 16
                width: parent.width
                spacing: 18
                Row {
                    spacing: 12
                    Text { id: soc; text: win.car.online && win.car.soc !== undefined ? win.car.soc : "--"; font.family: Theme.fontFamily
                           font.pixelSize: Theme.fontDisplay; font.weight: Font.Light; color: Theme.text }
                    Text { text: "%"; anchors.baseline: soc.baseline; font.family: Theme.fontFamily; font.pixelSize: 44; color: Theme.textDim }
                }
                Rectangle {
                    width: parent.width; height: 10; radius: 5; color: Theme.raised
                    Rectangle { height: parent.height; radius: 5; color: Theme.accent
                                width: parent.width * (win.car.online && win.car.soc !== undefined ? win.car.soc / 100 : 0)
                                Behavior on width { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } } }
                }
                Column {
                    id: facts
                    width: parent.width
                    Repeater {
                        id: chargeRows
                        // a fixed count: changed values update the rows in place instead of rebuilding them
                        readonly property var rows: [["Range", win.car.online && win.car.range !== undefined ? win.distance(win.car.range) + (win.miles ? " mi" : " km") : "--"],
                                ["Charging", vehicle.chargeDelayed ? "Delayed to " + ch.clock(ch.start) : "When plugged in"]]
                        model: 2
                        Item {
                            width: facts.width; height: 72
                            Rectangle { width: parent.width; height: 1; color: Theme.hairline; visible: index > 0 }
                            Text { anchors.verticalCenter: parent.verticalCenter; text: chargeRows.rows[index][0]; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.text }
                            Text { anchors { right: parent.right; verticalCenter: parent.verticalCenter } text: chargeRows.rows[index][1]
                                   font.family: Theme.fontFamily; font.pixelSize: 22; color: index === 0 ? Theme.text : Theme.textDim }
                        }
                    }
                }
            }
        }
    }
}
