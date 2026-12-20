// On/off switch for settings that are not climate (design: README "Switches", SettingsScreen): a 104 x 56 pill;
// off raised with a text-dim knob, on accent with an on-accent knob and an accent-glow halo. `checked` follows
// the car's state; a tap only emits clicked. `enabled: false` dims it and ignores taps. Knob and track move in
// 150 ms (small motion, 25 fps).
import QtQuick 2.5
import QtGraphicalEffects 1.0
import ".."

Item {
    id: s
    property bool checked: false
    property bool pending: false  // tapped, the car has not answered yet: the knob is already there, the colours grey
    signal clicked()
    width: 104
    height: 56
    // dims the moment the finger lands (README "Pressed"), fades back on release
    opacity: !enabled ? 0.4 : touch.pressed ? 0.7 : 1
    layer.enabled: !enabled  // faded as one picture: part by part the knob showed through the track as dark blue
    Behavior on opacity { enabled: !touch.pressed; NumberAnimation { duration: 120 } }

    Loader {  // the glow only exists while lit: most buttons never are, and each glow is a shader item
        anchors.fill: track
        active: s.checked && !s.pending
        sourceComponent: RectangularGlow {
            glowRadius: 12
            spread: 0.1
            color: Theme.accentGlow
            cornerRadius: track.radius + glowRadius
        }
    }
    Rectangle {
        id: track
        anchors.fill: parent
        radius: height / 2
        color: s.pending ? (s.checked ? Theme.pending : Theme.raised) : s.checked ? Theme.accent : Theme.raised
        border.color: !s.pending && s.checked ? Theme.accent : Theme.hairlineStrong
        border.width: 1
        Behavior on color { ColorAnimation { duration: 150; easing.type: Easing.OutCubic } }  // small motion
    }
    Rectangle {
        width: 44
        height: 44
        radius: 22
        y: 6
        x: s.checked ? parent.width - width - 6 : 6
        color: s.checked && !s.pending ? Theme.onAccent : Theme.textDim
        Behavior on x { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
        Behavior on color { ColorAnimation { duration: 150; easing.type: Easing.OutCubic } }
    }
    // a touch target of its own: reaches touch-min around the 56 px pill
    MouseArea {
        id: touch
        anchors.centerIn: parent
        width: parent.width + 16
        height: Math.max(parent.height, Theme.touchMin)
        enabled: s.enabled
        onClicked: s.clicked()
    }
}
