// Touch button; callers always set width and height. `implemented: false` dims it, adds a "Not implemented"
// caption and makes a tap only show a notice; `caption: false` leaves the caption to a group label
// (round steppers, chevrons). `flat` drops the fill until the button is active. `order`: a car order id; the
// button then sends it pressed/released like a physical key, and counts as implemented only when writes
// allow that id (main.qml canWrite, ADR-0009). `indicator`: shows `active` from the car, ignores taps (controls this
// car only has as physical keys).
import QtQuick 2.5
import QtGraphicalEffects 1.0
import ".."

Item {
    id: b
    property string text
    property string icon
    property string notice: text  // name in the "not implemented" notice
    property bool active: false
    property int order: 0
    property bool implemented: order > 0 ? win.canWrite(order) : true
    property bool caption: true
    property bool flat: false
    property bool indicator: false
    property real radius: Theme.radiusMd
    property int fontSize: Theme.fontControl
    property int iconSize: 28
    property color fill: Theme.raised
    property color tint: Theme.text  // text and icon when not active (a warning action: Theme.heat)
    // The touch area may reach past the drawn button (README "Big targets"): px added on each side. Callers size them
    // to the free space around the button, so two touch areas never overlap.
    property real touchLeft: 0
    property real touchRight: 0
    property real touchTop: 0
    property real touchBottom: 0
    signal clicked()

    width: Theme.touchMin
    height: Theme.touchMin

    Loader {  // the glow only exists while lit: most buttons never are, and each glow is a shader item
        anchors.fill: bg
        active: b.active
        sourceComponent: RectangularGlow {
            glowRadius: 14
            spread: 0.1
            color: Theme.accentGlow
            cornerRadius: bg.radius + glowRadius
        }
    }
    Rectangle {
        id: bg
        anchors.fill: parent
        radius: b.radius
        visible: !b.flat || b.active
        color: b.active ? Theme.accent : b.fill
        border.color: Theme.hairlineStrong
        border.width: b.active ? 0 : 1
        opacity: mouse.pressed ? 0.7 : 1
        Behavior on opacity { enabled: !mouse.pressed; NumberAnimation { duration: 120 } }  // the return fades
    }
    Column {
        anchors.centerIn: parent
        spacing: 4
        opacity: b.implemented ? 1 : 0.4
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 12
            Icon {
                visible: b.icon !== ""
                name: b.icon
                size: b.iconSize
                color: b.active ? Theme.onAccent : b.tint
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                visible: b.text !== ""
                width: Math.min(implicitWidth, b.width - 24 - (b.icon !== "" ? 40 : 0))
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 14
                text: b.text
                font.family: Theme.fontFamily
                font.pixelSize: b.fontSize
                font.letterSpacing: 1.5
                font.weight: b.active ? Font.DemiBold : Font.Normal
                color: b.active ? Theme.onAccent : b.tint
                anchors.verticalCenter: parent.verticalCenter
            }
        }
        NotImplemented {
            visible: !b.implemented && b.caption
            width: b.width - 16
        }
    }
    MouseArea {
        id: mouse
        anchors { fill: parent; leftMargin: -b.touchLeft; rightMargin: -b.touchRight; topMargin: -b.touchTop; bottomMargin: -b.touchBottom }
        enabled: !b.indicator
        onPressed: if (b.order > 0 && b.implemented) win.sendOrder(b.order, 1)
        onReleased: if (b.order > 0 && b.implemented) win.sendOrder(b.order, 0)
        onCanceled: if (b.order > 0 && b.implemented) win.sendOrder(b.order, 0)
        onClicked: b.implemented ? b.clicked() : win.notImplemented(b.notice)
    }
}
