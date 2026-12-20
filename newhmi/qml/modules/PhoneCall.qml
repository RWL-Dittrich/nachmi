// The call screen (design: PhoneCall incoming, PhoneCallActive): over the centre area while a Bluetooth call goes on
// and the driver has not left it (main.qml callShown). Left: who and how long; right: Decline / Answer while ringing,
// else Mute, Keypad, Phone and Hang up. Values from src/phone/PhoneCalls (`calls`); the contact book is not read yet,
// so the number is the name.
import QtQuick 2.5
import QtGraphicalEffects 1.0
import ".."
import "../components"

Row {
    id: callView
    property int seconds: 0  // main.qml: the call's duration
    property bool keypad: false
    readonly property bool ringing: calls.state === "incoming"
    // the caller from the phone book (src/phone/Contacts), else the number
    // (reading contacts.list makes the binding follow a new phone book; nameFor alone would not)
    readonly property string name: typeof contacts === "undefined" || calls.number === "" || contacts.list.length < 0 ? "" : contacts.nameFor(calls.number)
    spacing: Theme.gap
    onRingingChanged: keypad = false

    function duration(s) {
        var m = Math.floor(s / 60), h = Math.floor(m / 60)
        function two(n) { return (n < 10 ? "0" : "") + n }
        return (h > 0 ? h + ":" + two(m % 60) : two(m)) + ":" + two(s % 60)
    }

    Card {
        width: (parent.width - parent.spacing) / 2
        height: parent.height
        Column {
            anchors.centerIn: parent
            spacing: 18
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 10
                Rectangle {
                    width: 8; height: 8; radius: 4; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter
                    RectangularGlow { anchors.fill: parent; z: -1; glowRadius: 6; color: Theme.accent; cornerRadius: 10 }
                }
                Label {
                    text: (callView.ringing ? "Incoming call" : calls.state === "dialing" || calls.state === "alerting" ? "Calling"
                           : calls.state === "held" ? "On hold" : "On call") + (calls.phoneName !== "" ? " · " + calls.phoneName : "")
                }
            }
            Item {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 200; height: 200
                Loader {  // the halo only while ringing; it grows and shrinks every 700 ms (owner, 2026-11-02), at 50 fps
                    anchors.fill: ring
                    active: callView.ringing
                    sourceComponent: RectangularGlow {
                        glowRadius: 36; spread: 0.2; color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.55)
                        cornerRadius: ring.radius + glowRadius
                        Component.onCompleted: win.motion(true)
                        Component.onDestruction: win.motion(false)
                        // scale and opacity only: the glow is not redrawn, only moved and faded
                        SequentialAnimation on scale {
                            loops: Animation.Infinite
                            NumberAnimation { from: 1; to: 1.3; duration: 350; easing.type: Easing.InOutSine }
                            NumberAnimation { from: 1.3; to: 1; duration: 350; easing.type: Easing.InOutSine }
                        }
                        SequentialAnimation on opacity {
                            loops: Animation.Infinite
                            NumberAnimation { from: 0.6; to: 1; duration: 350; easing.type: Easing.InOutSine }
                            NumberAnimation { from: 1; to: 0.6; duration: 350; easing.type: Easing.InOutSine }
                        }
                    }
                }
                Rectangle { id: ring; anchors.fill: parent; radius: width / 2; color: "transparent"; border.color: Theme.accent; border.width: 2 }
                Rectangle {
                    anchors.centerIn: parent
                    width: 176; height: 176; radius: 88
                    color: Theme.raised; border.color: Theme.hairlineStrong; border.width: 1
                    Text { anchors.centerIn: parent; text: callView.name !== "" ? callView.name.split(" ").map(function(s) { return s[0] }).slice(0, 2).join("").toUpperCase() : "#"
                           font.family: Theme.fontFamily; font.pixelSize: 68; font.weight: Font.Light; color: Theme.text }
                }
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: callView.name !== "" ? callView.name : calls.number !== "" ? calls.number : "Unknown number"
                font.family: Theme.fontFamily; font.pixelSize: 72; font.weight: Font.Light; color: Theme.text
            }
            Text {  // the number under a known name
                anchors.horizontalCenter: parent.horizontalCenter
                visible: callView.name !== ""
                text: calls.number
                font.family: Theme.fontFamily; font.pixelSize: 26; color: Theme.textDim
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: calls.activeSince > 0
                text: callView.duration(callView.seconds)
                font.family: Theme.fontFamily; font.pixelSize: Theme.fontClock; font.weight: Font.Light; font.letterSpacing: 1.5; color: Theme.text
            }
        }
    }

    Card {
        width: (parent.width - parent.spacing) / 2
        height: parent.height

        // ringing: Decline and Answer
        Column {
            visible: callView.ringing
            anchors.centerIn: parent
            spacing: 40
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 72
                Column {
                    spacing: 16
                    HmiButton { width: 136; height: 136; radius: 68; icon: "hang-up"; iconSize: 56; onClicked: calls.decline() }
                    Label { anchors.horizontalCenter: parent.horizontalCenter; text: "Decline"; color: Theme.text }
                }
                Column {
                    spacing: 16
                    HmiButton { width: 136; height: 136; radius: 68; icon: "call"; iconSize: 52; active: true; onClicked: calls.answer() }
                    Label { anchors.horizontalCenter: parent.horizontalCenter; text: "Answer"; color: Theme.text }
                }
            }
        }

        // on a call: Mute, Keypad, Phone, Hang up
        Column {
            visible: !callView.ringing && !callView.keypad
            anchors.centerIn: parent
            spacing: 40
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 56
                Repeater {
                    model: [{ icon: "mic-off", label: "Mute" }, { icon: "keypad", label: "Keypad" }, { icon: "phone", label: "Phone" }]
                    Column {
                        spacing: 16
                        readonly property bool on: index === 0 ? calls.muted : index === 2 ? calls.privacy : false
                        HmiButton {
                            width: 104; height: 104; radius: 52; icon: modelData.icon; iconSize: 44; active: parent.on
                            onClicked: index === 0 ? calls.setMuted(!calls.muted) : index === 1 ? callView.keypad = true : calls.setPrivacy(!calls.privacy)
                        }
                        Label { anchors.horizontalCenter: parent.horizontalCenter; text: index === 0 && parent.on ? "Muted" : modelData.label; color: Theme.text }
                    }
                }
            }
            Column {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 16
                HmiButton { width: 136; height: 136; radius: 68; icon: "hang-up"; iconSize: 56; onClicked: calls.hangUp() }
                Label { anchors.horizontalCenter: parent.horizontalCenter; text: "Hang up"; color: Theme.text }
            }
        }

        // the keypad, for the menus of the number called
        Column {
            visible: !callView.ringing && callView.keypad
            anchors.centerIn: parent
            spacing: 12
            Grid {
                columns: 3
                spacing: 12
                Repeater {
                    model: ["1", "2", "3", "4", "5", "6", "7", "8", "9", "*", "0", "#"]
                    HmiButton { width: 132; height: 84; radius: 42; text: modelData; fontSize: 32; onClicked: calls.dtmf(modelData) }
                }
            }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 12
                HmiButton { width: 204; height: 84; radius: 42; text: "Close"; fontSize: 22; onClicked: callView.keypad = false }
                HmiButton { width: 204; height: 84; radius: 42; icon: "hang-up"; iconSize: 40; text: "Hang up"; fontSize: 22; onClicked: calls.hangUp() }
            }
        }
    }
}
