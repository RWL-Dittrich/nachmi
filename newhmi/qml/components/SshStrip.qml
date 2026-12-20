// SSH at the bottom of a Developer card (design: SettingsScreen): the command to type and root's password, or
// why it cannot be on yet, the label SSH and a switch. The password is the same in both cards (DevNetwork).
import QtQuick 2.5
import ".."

Rectangle {
    id: strip
    property bool on: false
    property string address
    property bool canTurnOn: false
    property string reason
    property string title
    signal toggled()
    height: 100
    radius: Theme.radiusMd
    color: Theme.raised

    Column {
        anchors { left: parent.left; leftMargin: 24; verticalCenter: parent.verticalCenter; right: label.left; rightMargin: 24 }
        spacing: 6
        Text {
            text: strip.on ? "ssh root@" + strip.address : strip.title
            elide: Text.ElideRight; width: parent.width
            font.family: Theme.fontFamily; font.pixelSize: 26; color: strip.on ? Theme.text : Theme.textDim
        }
        Row {
            spacing: 10
            Text { text: strip.on ? "Password" : strip.canTurnOn ? "Root login with a password made up for this drive" : strip.reason; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim }
            Text { visible: strip.on; text: win.dev.password; font.family: Theme.fontFamily; font.pixelSize: 22; font.weight: Font.DemiBold; font.letterSpacing: 1.3; color: Theme.text }
        }
    }
    Text {
        id: label
        anchors { right: sw.left; rightMargin: 24; verticalCenter: parent.verticalCenter }
        text: "SSH"; font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold; font.letterSpacing: 2.5; color: Theme.textDim
    }
    Switch {
        id: sw
        anchors { right: parent.right; rightMargin: 24; verticalCenter: parent.verticalCenter }
        checked: strip.on
        enabled: strip.on || strip.canTurnOn
        onClicked: strip.toggled()
    }
}
