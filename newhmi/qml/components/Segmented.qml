// A segmented strip (design: SoundScreen ambiance, distribution): `raised` pill with equal parts; the current one
// filled `accent` with `on-accent` text. `current` follows the car; a tap only emits picked(index).
import QtQuick 2.5
import ".."

Rectangle {
    id: seg
    property var model: []
    property int current: -1
    property int pending: -1  // tapped, the car has not answered yet: this part is filled grey instead of the current one
    readonly property int shown: pending >= 0 ? pending : current
    property int fontSize: 17
    property bool upper: true  // false: labels keep their case (units: kWh)
    signal picked(int index)
    height: 72
    radius: height / 2
    color: Theme.raised
    Row {
        anchors { fill: parent; margins: 6 }
        spacing: 4
        Repeater {
            model: seg.model
            Rectangle {
                width: (parent.width - parent.spacing * (seg.model.length - 1)) / seg.model.length
                height: parent.height
                radius: height / 2
                color: index !== seg.shown ? "transparent" : seg.pending >= 0 ? Theme.pending : Theme.accent
                Behavior on color { ColorAnimation { duration: 150; easing.type: Easing.OutCubic } }  // small motion
                opacity: part.pressed ? 0.6 : 1  // the press shows at once, only the return fades
                Behavior on opacity { enabled: !part.pressed; NumberAnimation { duration: 120 } }
                Text {
                    anchors.centerIn: parent
                    text: modelData
                    font.family: Theme.fontFamily; font.pixelSize: seg.fontSize; font.weight: Font.DemiBold
                    font.letterSpacing: seg.fontSize < 17 ? 0.8 : 1.7; font.capitalization: seg.upper ? Font.AllUppercase : Font.MixedCase
                    color: index !== seg.shown ? Theme.textDim : seg.pending >= 0 ? Theme.text : Theme.onAccent
                }
                MouseArea { id: part; anchors.fill: parent; onClicked: seg.picked(index) }
            }
        }
    }
}
