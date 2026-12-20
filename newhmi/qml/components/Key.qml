// One key of PasswordKeyboard: raised, radius-md, hairline-strong top edge. `label` (30 px), or `text2` for
// function keys (control style, text-dim), or an `icon`; `on` = accent (shift held). Width in key units.
// While the finger is down the key fills with accent-glow and gets an accent edge (pressed feedback); on release
// it fades back in 120 ms.
import QtQuick 2.5
import ".."

Rectangle {
    id: k
    property string label
    property string text2
    property string icon
    property bool on: false
    property int units: 1
    property real unit: 100
    signal tapped()
    width: units * unit - 10
    radius: Theme.radiusMd
    color: ma.pressed ? Theme.accentGlow : Theme.raised
    border.color: ma.pressed ? Theme.accent : Theme.hairlineStrong
    // pressed shows at once; only the return fades (small motion)
    Behavior on color { enabled: !ma.pressed; ColorAnimation { duration: 120 } }
    Behavior on border.color { enabled: !ma.pressed; ColorAnimation { duration: 120 } }
    border.width: 1
    Text {
        anchors.centerIn: parent
        visible: k.icon === ""
        text: k.label !== "" ? k.label : k.text2
        font.family: Theme.fontFamily
        font.pixelSize: k.label !== "" ? 30 : 22
        font.letterSpacing: k.label !== "" ? 0 : 1.8
        color: k.on || ma.pressed ? Theme.accent : k.label !== "" ? Theme.text : Theme.textDim
    }
    // only the key with an icon makes one (each Icon is a shader effect; 40 of them made the keyboard slow)
    Loader {
        anchors.centerIn: parent
        active: k.icon !== ""
        sourceComponent: Icon { name: k.icon; size: 34; color: ma.pressed ? Theme.accent : Theme.textDim }
    }
    MouseArea { id: ma; anchors.fill: parent; onClicked: k.tapped() }
}
