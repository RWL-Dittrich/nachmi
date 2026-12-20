// One unit of the big time / date setter (design: CarCharging, SettingsDateTime): a chevron button above and below a
// light number, its label under it. Holding a button repeats every 250 ms. `off`: the number in text-dim, the
// buttons at 35 % and no taps (the value comes from elsewhere, e.g. GPS). Touch areas are touch-min.
import QtQuick 2.5
import ".."

Column {
    id: u
    property string value
    property string label
    property int size: 104
    property bool off: false
    signal up()
    signal down()
    spacing: 6
    Repeater {
        model: 3
        Item {
            width: Math.max(112, num.implicitWidth)
            height: index === 1 ? num.height : 52
            Text { id: num; visible: index === 1; anchors.horizontalCenter: parent.horizontalCenter; text: u.value
                   font.family: Theme.fontFamily; font.pixelSize: u.size; font.weight: Font.Light; color: u.off ? Theme.textDim : Theme.text }
            Rectangle {
                visible: index !== 1
                anchors.centerIn: parent
                width: 112; height: 52; radius: height / 2
                color: Theme.raised
                opacity: u.off ? 0.35 : area.pressed ? 0.7 : 1
                Icon { anchors.centerIn: parent; name: index === 0 ? "chevron-up" : "chevron-down"; size: 28 }
                MouseArea {
                    id: area
                    anchors.centerIn: parent
                    width: 112; height: Theme.touchMin
                    enabled: !u.off
                    onPressed: step()
                    function step() { index === 0 ? u.up() : u.down() }
                    Timer { interval: 250; repeat: true; running: area.pressed; onTriggered: area.step() }
                }
            }
        }
    }
    Text { anchors.horizontalCenter: parent.horizontalCenter; text: u.label; font.family: Theme.fontFamily; font.pixelSize: 15; font.weight: Font.DemiBold
           font.letterSpacing: 2; font.capitalization: Font.AllUppercase; color: Theme.textDim }
}
