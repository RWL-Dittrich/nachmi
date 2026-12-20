// One car setting in a Car settings card (design: CarLighting "Rows"): a switch row; a duration as a segmented strip
// or a level as a − n + stepper, indented under its switch; an ambient colour as a row of swatches. Read-only while
// its id is not in nachmi/writes (switch at 45 %). Values come from the car (src/car/VehicleSettings as `vehicle`);
// a tap moves the control at once, greyed (pending), and it takes its normal look when the car confirms it.
import QtQuick 2.5
import ".."
import "../components"

Item {
    id: r
    property var it
    property bool menuOn: false
    readonly property int value: vehicle.revision >= 0 ? vehicle.raw(it.read) : -1
    // a tap shows at once, greyed, until the car confirms it (VehicleSettings::pending)
    readonly property int pend: vehicle.revision >= 0 ? vehicle.pending(it.key) : -1
    readonly property int shown: pend >= 0 ? pend : value
    readonly property bool can: menuOn && vehicle.canWrite(it.key)
    height: it.kind === "color" ? swatches.y + swatches.height + 10 : 72

    OptionRow {
        visible: it.kind === "switch"
        anchors.fill: parent
        title: it.title; detail: it.detail; titleSize: 22
        checked: r.shown === 1
        pending: r.pend >= 0
        available: r.can
        onClicked: vehicle.write(it.key, r.shown === 1 ? 0 : 1)
    }
    Text {
        visible: it.kind !== "switch"
        anchors { left: parent.left; leftMargin: 40; topMargin: 8 }
        anchors.top: it.kind === "color" ? parent.top : undefined
        anchors.verticalCenter: it.kind === "color" ? undefined : parent.verticalCenter
        text: it.title
        font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim
    }
    Segmented {
        visible: it.kind === "choice"
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        width: 260; height: 60; fontSize: 15
        model: it.options
        current: r.value - it.first
        pending: r.pend >= 0 ? r.pend - it.first : -1
        opacity: r.can ? 1 : 0.5
        onPicked: if (r.can) vehicle.write(it.key, index + it.first)
    }
    Row {
        visible: it.kind === "level"
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        spacing: 10
        opacity: r.can ? 1 : 0.5
        HmiButton { width: 56; height: 56; radius: 28; icon: "minus"; iconSize: 20; onClicked: if (r.can && r.shown > it.first) vehicle.write(it.key, r.shown - 1) }
        Text { width: 48; horizontalAlignment: Text.AlignHCenter; anchors.verticalCenter: parent.verticalCenter
               text: r.shown >= 0 && r.shown <= it.max ? r.shown : "–"
               font.family: Theme.fontFamily; font.pixelSize: 28; font.weight: Font.Light; color: r.pend >= 0 ? Theme.textDim : Theme.text }
        HmiButton { width: 56; height: 56; radius: 28; icon: "plus"; iconSize: 20; onClicked: if (r.can && r.shown < it.max) vehicle.write(it.key, r.shown + 1) }
    }
    // ambient colour: one swatch per colour the car offers (it.options), the current one ringed in text
    Flow {
        id: swatches
        visible: it.kind === "color"
        x: 32; y: 44
        width: parent.width - x
        spacing: 10
        opacity: r.can ? 1 : 0.5
        Repeater {
            model: it.kind === "color" ? it.options : []
            Item {
                readonly property bool on: r.shown === it.first + index
                width: 52; height: 52
                opacity: dot.pressed ? 0.6 : 1  // the press shows at once
                Behavior on opacity { enabled: !dot.pressed; NumberAnimation { duration: 120 } }
                Rectangle { anchors.fill: parent; radius: width / 2; color: "transparent"; border.color: r.pend >= 0 ? Theme.textDim : Theme.text; border.width: parent.on ? 3 : 0 }
                Rectangle { anchors.centerIn: parent; width: 38; height: 38; radius: width / 2; color: modelData; border.color: Theme.hairlineStrong; border.width: 1 }
                MouseArea { id: dot; anchors.fill: parent; anchors.margins: -8; onClicked: r.can ? vehicle.write(it.key, it.first + index) : win.notify(it.title + ": read only") }
            }
        }
    }
}
