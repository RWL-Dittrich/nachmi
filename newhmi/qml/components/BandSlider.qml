// One equalizer band (design: SoundScreen): -7..+7 in whole steps. The value on top (text-dim at 0), an 8px track
// with a tick at 0, the part between 0 and the value in accent, a 44px knob; the label under. The knob follows the
// finger at once; moved(v) goes to the car every 250 ms while held and on release, then `value` (the car's) shows.
import QtQuick 2.5
import ".."

Item {
    id: b
    property string label
    property int value: 0
    property int dragValue: 0
    property int sent: 0
    readonly property int shown: area.pressed ? dragValue : value
    signal moved(int v)
    width: 112

    function sign(v) { return v > 0 ? "+" + v : v < 0 ? "−" + (-v) : "0" }
    function yOf(v) { return (7 - v) / 14 * track.height }

    Text {
        id: num
        anchors.horizontalCenter: parent.horizontalCenter
        text: b.sign(b.shown)
        font.family: Theme.fontFamily; font.pixelSize: 40; font.weight: Font.Light
        color: b.shown === 0 ? Theme.textDim : Theme.text
    }
    Item {
        id: track
        anchors { top: num.bottom; topMargin: 16; bottom: name.top; bottomMargin: 18; horizontalCenter: parent.horizontalCenter }
        width: 84
        Rectangle { x: 38; width: 8; height: parent.height; radius: 4; color: Theme.raised }
        Rectangle { x: 24; width: 36; height: 2; y: b.yOf(0) - 1; color: Theme.hairlineStrong }
        Rectangle {
            x: 38; width: 8; radius: 4; color: Theme.accent
            y: Math.min(b.yOf(0), b.yOf(b.shown)); height: Math.abs(b.yOf(b.shown) - b.yOf(0))
        }
        Rectangle { x: 14; width: 56; height: 56; radius: 28; color: Theme.accentGlow; y: b.yOf(b.shown) - 28 }
        Rectangle { x: 20; width: 44; height: 44; radius: 22; color: Theme.text; y: b.yOf(b.shown) - 22 }
        MouseArea {
            id: area
            anchors { fill: parent; topMargin: -22; bottomMargin: -22 }
            function pick(y) { b.dragValue = Math.max(-7, Math.min(7, Math.round(7 - (y - 22) / track.height * 14))) }
            onPressed: { pick(mouse.y); b.sent = b.value }
            onPositionChanged: pick(mouse.y)
            onReleased: if (b.dragValue !== b.sent) { b.sent = b.dragValue; b.moved(b.dragValue) }
        }
        Timer {
            interval: 250; repeat: true; running: area.pressed
            onTriggered: if (b.dragValue !== b.sent) { b.sent = b.dragValue; b.moved(b.dragValue) }
        }
    }
    Text {
        id: name
        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
        text: b.label
        font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold
        font.letterSpacing: 2.5; font.capitalization: Font.AllUppercase; color: Theme.textDim
    }
}
