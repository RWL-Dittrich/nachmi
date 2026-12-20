// System settings, Bluetooth (design: SettingsBluetooth, BluetoothPairing; src/settings/BluetoothSettings as
// `bluetooth`): the paired phones, the selected one's calls and music, disconnect and forget; the pairing sheet when a
// phone asks to pair (main.qml opens this section then) or after "Pair a phone". States follow the service.
import QtQuick 2.5
import ".."
import "../components"

Item {
    id: bt
    property string selected: ""  // address of the phone shown on the right
    property bool pairingOpen: false
    property bool forgetArmed: false
    readonly property bool sheet: pairingOpen || bluetooth.pairing.address !== undefined || bluetooth.pairResult !== ""

    onVisibleChanged: if (visible && win.warming !== "Settings") bluetooth.refresh()
    function openPairing() { bluetooth.clearPairResult(); pairingOpen = true }
    function closeSheet() {
        if (bluetooth.pairing.address !== undefined)
            bluetooth.answerPairing(false)
        bluetooth.clearPairResult()
        pairingOpen = false
    }
    function phone(addr) {
        var l = bluetooth.devices
        for (var i = 0; i < l.length; ++i)
            if (l[i].address === addr)
                return l[i]
        return l.length ? l[0] : null
    }
    readonly property var current: phone(selected)
    function stateText(p) {
        return p.busy ? "Connecting…" : p.calls && p.music ? "Connected · calls and music" : p.calls ? "Connected · calls"
             : p.music ? "Connected · music" : "Paired"
    }
    Timer { id: pairedClose; interval: 2000; onTriggered: { bluetooth.clearPairResult(); bt.pairingOpen = false } }
    Connections { target: bluetooth; onPairingChanged: if (bluetooth.pairResult === "paired") pairedClose.restart() }

    Row {
        anchors.fill: parent
        spacing: Theme.gap
        visible: !bt.sheet

        // the paired phones
        Card {
            width: (parent.width - Theme.gap) * 0.52
            height: parent.height
            Item {
                id: listHead
                width: parent.width; height: 40
                CardTitle {
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "phone"
                    text: "Phones"
                }
                Text { anchors { right: parent.right; verticalCenter: parent.verticalCenter } text: bluetooth.devices.length + " of 10"
                       font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim }
            }
            Rectangle {
                y: listHead.height + 18
                width: parent.width
                height: Math.min(5, Math.max(1, list.count)) * Theme.touchMin
                radius: Theme.radiusMd
                color: Theme.raised
                clip: true
                visible: list.count > 0
                ListView {
                    id: list
                    ScrollFrames { view: list }
                    anchors.fill: parent
                    model: bluetooth.devices
                    boundsBehavior: Flickable.StopAtBounds
                    delegate: Item {
                        readonly property bool on: modelData.calls || modelData.music
                        readonly property bool sel: bt.current !== null && bt.current.address === modelData.address
                        width: list.width
                        height: Theme.touchMin
                        Rectangle {  // the connected phone: a soft accent sweep from the left
                            visible: parent.on
                            anchors.centerIn: parent
                            width: parent.height; height: parent.width; rotation: -90
                            gradient: Gradient { GradientStop { position: 0; color: Theme.accentGlow } GradientStop { position: 0.7; color: "transparent" } }
                        }
                        Rectangle { anchors.fill: parent; color: "transparent"; radius: Theme.radiusMd; border.color: Theme.accent; border.width: parent.sel ? 2 : 0 }
                        Rectangle { width: parent.width; height: 1; color: Theme.hairline; visible: index > 0 }
                        Row {
                            anchors { left: parent.left; right: parent.right; leftMargin: 24; rightMargin: 24; verticalCenter: parent.verticalCenter }
                            spacing: 18
                            Icon { name: "phone"; size: 32; color: on ? Theme.accent : Theme.textDim; anchors.verticalCenter: parent.verticalCenter }
                            Column {
                                width: parent.width - 2 * 32 - 2 * parent.spacing
                                anchors.verticalCenter: parent.verticalCenter
                                Text { width: parent.width; text: modelData.name; elide: Text.ElideRight; font.family: Theme.fontFamily
                                       font.pixelSize: Theme.fontControl; color: on ? Theme.accent : Theme.text }
                                Text { text: bt.stateText(modelData); font.family: Theme.fontFamily; font.pixelSize: 17; color: on ? Theme.accent : Theme.textDim }
                            }
                            Icon { name: "chevron-right"; size: 28; color: Theme.textDim; anchors.verticalCenter: parent.verticalCenter }
                        }
                        MouseArea { anchors.fill: parent; onClicked: { bt.selected = modelData.address; bt.forgetArmed = false } }
                    }
                }
            }
            Column {
                visible: list.count === 0
                anchors.centerIn: parent
                spacing: 22
                Text { anchors.horizontalCenter: parent.horizontalCenter; text: "No phones yet"; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim }
                HmiButton { anchors.horizontalCenter: parent.horizontalCenter; width: 280; height: Theme.touchMin; radius: height / 2
                            icon: "plus"; text: "Pair a phone"; active: true; onClicked: bt.openPairing() }
            }
        }

        // the selected phone
        Card {
            width: (parent.width - Theme.gap) * 0.48
            height: parent.height
            visible: bt.current !== null
            Item {
                id: phoneHead
                width: parent.width; height: 40
                CardTitle {
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "phone"
                    text: bt.current ? bt.current.name : ""
                }
                StateText { anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                            text: !bt.current ? "" : bt.current.busy ? "Connecting…" : bt.current.calls || bt.current.music ? "Connected" : "Not connected"
                            ok: bt.current !== null && (bt.current.calls || bt.current.music) }
            }
            Column {
                y: phoneHead.height + 12
                width: parent.width
                OptionRow { width: parent.width; title: "Calls"; checked: bt.current !== null && bt.current.calls
                            onClicked: bluetooth.setProfile(bt.current.address, "calls", !bt.current.calls) }
                Rectangle { width: parent.width; height: 1; color: Theme.hairline }
                OptionRow { width: parent.width; title: "Music"; checked: bt.current !== null && bt.current.music
                            onClicked: bluetooth.setProfile(bt.current.address, "music", !bt.current.music) }
            }
            Row {
                anchors.bottom: parent.bottom
                spacing: 12
                HmiButton {
                    readonly property bool on: bt.current !== null && (bt.current.calls || bt.current.music)
                    width: 230; height: Theme.touchMin; radius: height / 2; fill: "transparent"
                    icon: "link"; iconSize: 24; text: on ? "Disconnect" : "Connect"; fontSize: 20
                    onClicked: on ? bluetooth.disconnectPhone(bt.current.address) : bluetooth.connectPhone(bt.current.address)
                }
                HmiButton {
                    width: 300; height: Theme.touchMin; radius: height / 2; fill: "transparent"; tint: Theme.heat
                    icon: "trash"; iconSize: 24; text: bt.forgetArmed ? "Tap again" : "Forget this phone"; fontSize: 20
                    onClicked: {
                        if (!bt.forgetArmed) { bt.forgetArmed = true; forgetTimer.restart(); return }
                        bt.forgetArmed = false
                        bluetooth.forget(bt.current.address)
                        bt.selected = ""
                    }
                    Timer { id: forgetTimer; interval: 4000; onTriggered: bt.forgetArmed = false }
                }
            }
        }
    }

    // ------------------------------------------------------------------------------- pairing sheet (BluetoothPairing)
    Rectangle {
        anchors.fill: parent
        visible: bt.sheet
        color: Theme.surface
        radius: Theme.radiusLg
        border.color: Theme.hairlineStrong; border.width: 1
        MouseArea { anchors.fill: parent }  // nothing under the sheet reacts
        Item {
            anchors { fill: parent; leftMargin: 48; rightMargin: 48; topMargin: 32; bottomMargin: 32 }
            CardTitle {
                icon: "bluetooth"
                text: "Pair a phone"
            }
            HmiButton { anchors.right: parent.right; width: 64; height: 64; radius: 32; icon: "close"; onClicked: bt.closeSheet() }
            Column {
                id: steps
                anchors { left: parent.left; verticalCenter: parent.verticalCenter }
                width: parent.width * 0.42
                spacing: 18
                Repeater {
                    model: ["On the phone, open Bluetooth",
                            "Choose <b>" + (bluetooth.hostName !== "" ? bluetooth.hostName : "this car") + "</b>",
                            "Check that both show the same number"]
                    Column {
                        width: steps.width
                        spacing: 4
                        Text { text: index + 1; font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold; color: Theme.textDim }
                        Text { text: modelData; textFormat: Text.StyledText; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.text }
                    }
                }
            }
            Column {
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                width: parent.width * 0.5
                spacing: 22
                readonly property bool asking: bluetooth.pairing.address !== undefined
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: parent.asking ? bluetooth.pairing.name + " wants to pair"
                        : bluetooth.pairResult === "paired" ? "Paired" : bluetooth.pairResult === "full" ? "Ten phones are paired: forget one first"
                        : bluetooth.pairResult === "failed" ? "Pairing failed. Try again from the phone." : "Waiting for the phone…"
                    font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold; font.letterSpacing: 2.5
                    font.capitalization: Font.AllUppercase; color: bluetooth.pairResult === "paired" ? Theme.accent : Theme.textDim
                }
                Text {
                    visible: parent.asking
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: { var p = String(bluetooth.pairing.pin || ""); return p.length === 6 ? p.substr(0, 3) + " " + p.substr(3) : p }
                    font.family: Theme.fontFamily; font.pixelSize: Theme.fontDisplay; font.weight: Font.Light; font.letterSpacing: 12; color: Theme.text
                }
                Row {
                    visible: parent.asking
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 14
                    HmiButton { width: 220; height: Theme.touchMin; radius: height / 2; fill: "transparent"; text: "Cancel"; onClicked: bt.closeSheet() }  // refuses, and closes also when "Pair a phone" opened the sheet
                    HmiButton { width: 220; height: Theme.touchMin; radius: height / 2; text: "Pair"; active: true; onClicked: bluetooth.answerPairing(true) }
                }
            }
        }
    }
}
