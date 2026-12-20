// The Tyres card on Driving aids (design: CarTyres, CarTyresStates): each tyre's state on the car seen from above, and
// the under-inflation reset. The car gives states, no pressures (src/car/VehicleSettings.h). `host` is Car.qml
// (tyreState, tyreHeader); the reset takes two taps within 4 s and only goes out when stopped.
import QtQuick 2.5
import QtGraphicalEffects 1.0
import ".."
import "../components"

Card {
    id: card
    property var host
    property bool armed: false
    readonly property int general: vehicle.revision >= 0 ? vehicle.raw(664) : -1
    readonly property bool picture: vehicle.revision >= 0 && vehicle.raw(543) >= 1 && vehicle.raw(543) <= 3
    // 539: the car's settings reset; a car without it that shows states gets the push (src/car/VehicleSettings.h)
    readonly property bool resettable: vehicle.revision >= 0 && (vehicle.raw(539) === 1 || picture)
    // 664 = 4 does not block it: the owner's car holds 4 for a whole drive while it wants a reset (notes/tyres.md, 2026-11-26)
    readonly property bool canReset: vehicle.tyreWritable && vehicle.stopped && vehicle.tyreReset !== 1
    onCanResetChanged: if (!canReset) armed = false
    Timer { running: card.armed; interval: 4000; onTriggered: card.armed = false }

    CardTitle { id: head; height: 40; icon: "tyre"; text: "Tyres" }
    StateText {
        readonly property var h: card.host ? card.host.tyreHeader() : { "text": "", "kind": "" }
        anchors { right: parent.right; verticalCenter: head.verticalCenter }
        text: h.text
        ok: h.kind === "ok"
        warn: h.kind === "warn"
    }

    // the car from above, a wheel at each corner, its state beside it
    Item {
        id: car
        visible: card.picture
        width: 132; height: 236
        anchors.horizontalCenter: parent.horizontalCenter
        y: head.height + ((card.resettable ? resetBox.y : parent.height) - head.height - height) / 2
        Icon { name: "car-top"; color: Theme.textDim; width: 132; height: 236; sourceSize: Qt.size(132, 236) }
        Icon { name: "car-top-glass"; color: Theme.hairlineStrong; width: 132; height: 236; sourceSize: Qt.size(132, 236) }
        Repeater {
            model: [{ id: 660, x: 4, y: 34 }, { id: 661, x: 102, y: 34 }, { id: 662, x: 4, y: 150 }, { id: 663, x: 102, y: 150 }]
            Item {
                id: wheel
                readonly property string state_: card.host ? card.host.tyreState(modelData.id) : "off"
                readonly property bool warned: state_ === "low" || state_ === "flat"
                x: modelData.x; y: modelData.y; width: 26; height: 52
                Loader {  // a glow only while warned: each is a shader item
                    anchors.fill: parent
                    active: wheel.warned
                    sourceComponent: RectangularGlow { glowRadius: 8; color: Theme.warningGlow; cornerRadius: 9 + glowRadius }
                }
                Rectangle {
                    anchors.fill: parent
                    radius: 9
                    visible: wheel.state_ === "ok" || wheel.warned
                    color: wheel.state_ === "flat" ? Theme.warning : wheel.state_ === "low" ? Theme.surface : Theme.raised
                    border.color: wheel.warned ? Theme.warning : Theme.hairlineStrong
                    border.width: wheel.state_ === "low" ? 3 : 2.5
                    Behavior on color { ColorAnimation { duration: 150 } }
                    Behavior on border.color { ColorAnimation { duration: 150 } }
                }
                Icon {  // learning or not monitored: a dashed outline
                    visible: wheel.state_ === "learn" || wheel.state_ === "off"
                    x: -2; y: -2; width: 30; height: 56; sourceSize: Qt.size(30, 56)
                    name: "wheel-dashed"
                    color: wheel.state_ === "learn" ? Theme.accent : Theme.textDim
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.right: modelData.x < 50 ? parent.left : undefined
                    anchors.left: modelData.x < 50 ? undefined : parent.right
                    anchors.margins: 16 + 4
                    text: ({ ok: "OK", low: "Low", flat: "Flat" })[wheel.state_] || "—"
                    font.family: Theme.fontFamily; font.pixelSize: 26
                    font.weight: wheel.state_ === "flat" ? Font.DemiBold : Font.Normal
                    color: wheel.warned ? Theme.warning : wheel.state_ === "ok" ? Theme.text : wheel.state_ === "learn" ? Theme.accent : Theme.textDim
                }
            }
        }
    }

    Column {
        id: resetBox
        visible: card.resettable
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        spacing: 14
        HmiButton {
            width: parent.width; height: Theme.touchMin
            radius: height / 2
            icon: "reset"
            fontSize: 20
            text: vehicle.tyreReset === 1 ? "Reset sent" : card.armed ? "Tap again to reset"
                : vehicle.tyreWritable && !vehicle.stopped ? "Stop the car to reset" : "Reset tyre pressures"
            fill: card.armed ? Theme.warning : "transparent"
            tint: card.armed ? Theme.onAccent : Theme.text
            enabled: card.canReset
            opacity: card.canReset ? 1 : 0.45
            onClicked: {
                if (card.armed)
                    vehicle.resetTyres()
                card.armed = !card.armed
            }
        }
        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            font.family: Theme.fontFamily; font.pixelSize: 17; lineHeight: 1.15
            color: Theme.textDim
            text: card.armed ? "The car stores the pressures the tyres have now. Inflate them first."
                : !vehicle.tyreWritable ? "Read only: " + (vehicle.raw(539) === 1 ? 77 : 128) + " is not in nachmi/writes."
                : vehicle.tyreReset === 2 ? "No answer from the car."
                : card.general === 1 ? "The car is not checking the tyres right now. Its own warning light still works."
                : "Inflate all four to the pressures on the door label first. The car learns them again while you drive."
        }
    }
}
