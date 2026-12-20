// System settings, Wi-Fi & SSH, a sub-page of Developer settings (design: SettingsScreen; src/dev/DevNetwork as win.dev): join a Wi-Fi network, the car's
// hotspot, SSH on either. Everything here is undone when our HMI ends. Wi-Fi scanning and polling only while this
// section is shown (Settings.qml sets dev.active).
import QtQuick 2.5
import ".."
import "../components"

Item {
    id: wifi
    readonly property var dev: win.dev

    function wifiStateText() {
        var s = dev.wifiState
        return s === "connected" ? "Connected" : s === "connecting" ? "Connecting…" : s === "wrong password" ? "Failed: wrong password"
             : s === "reconnecting" ? "Reconnecting…" : s === "connection lost" ? "Connection lost"
             : s !== "" ? "Failed: " + s : dev.networks.length ? "Not joined" : "Scanning…"
    }
    onVisibleChanged: if (visible) keyboard.visible = false  // come back without the sheet

    Row {
        anchors.fill: parent
        spacing: Theme.gap

        // the car joins a network (unifi0)
        Card {
            width: (parent.width - Theme.gap) / 2
            height: parent.height
            Item {
                id: wifiHead
                width: parent.width; height: 44
                CardTitle {
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "wifi"
                    text: "Join a network"
                }
                StateText { anchors { right: parent.right; verticalCenter: parent.verticalCenter } text: wifi.wifiStateText(); ok: dev.wifiState === "connected" }
            }
            Rectangle {
                id: listBox
                y: wifiHead.height + 18
                width: parent.width
                height: Math.min(3, Math.max(1, list.count)) * Theme.touchMin
                radius: Theme.radiusMd
                color: Theme.raised
                clip: true
                Text {
                    anchors.centerIn: parent
                    visible: list.count === 0
                    text: "No networks found yet"
                    font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim
                }
                ListView {
                    id: list
                    ScrollFrames { view: list }
                    anchors.fill: parent
                    model: dev.networks
                    boundsBehavior: Flickable.StopAtBounds
                    delegate: Item {
                        readonly property bool joined: modelData.joined === true
                        width: list.width
                        height: Theme.touchMin
                        Rectangle {  // the joined row: a soft accent sweep from the left (a vertical gradient turned)
                            visible: parent.joined
                            anchors.centerIn: parent
                            width: parent.height
                            height: parent.width
                            rotation: -90
                            gradient: Gradient {
                                GradientStop { position: 0; color: Theme.accentGlow }
                                GradientStop { position: 0.7; color: "transparent" }
                            }
                        }
                        Rectangle { width: parent.width; height: 1; color: Theme.hairline; visible: index > 0 }
                        Row {
                            anchors { left: parent.left; right: parent.right; leftMargin: 24; rightMargin: 24; verticalCenter: parent.verticalCenter }
                            spacing: 18
                            Text {
                                width: parent.width - sub.width - lock.width - 2 * parent.spacing
                                text: modelData.name; elide: Text.ElideRight
                                font.family: Theme.fontFamily; font.pixelSize: Theme.fontControl
                                color: joined ? Theme.accent : Theme.text
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            Text {
                                id: sub
                                text: joined && dev.wifiAddress !== "" ? dev.wifiAddress : modelData.strength + " %"
                                font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; color: Theme.textDim
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            Icon { id: lock; name: "lock"; size: 24; color: joined ? Theme.accent : Theme.textDim; opacity: modelData.secured ? 1 : 0; anchors.verticalCenter: parent.verticalCenter }
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: joined ? dev.leave()
                                     : modelData.secured && !modelData.favourite ? keyboard.open(modelData.path, modelData.name)
                                     : dev.join(modelData.path, "")
                        }
                    }
                }
            }
            SshStrip {
                width: parent.width
                anchors.bottom: parent.bottom
                on: dev.sshWifi
                address: dev.wifiAddress
                canTurnOn: dev.wifiState === "connected" && dev.sshAvailable
                reason: !dev.sshAvailable ? "SSH server missing on the stick" : "Join a network first"
                title: "SSH over this network"
                onToggled: dev.setSshWifi(!dev.sshWifi)
            }
        }

        // the car's own hotspot (unifi1)
        Card {
            width: (parent.width - Theme.gap) / 2
            height: parent.height
            Item {
                id: apHead
                width: parent.width; height: 56
                CardTitle {
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "hotspot"
                    text: "Car hotspot"
                }
                Switch {
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    checked: dev.hotspotOn
                    enabled: dev.busy === ""
                    onClicked: dev.setHotspot(!dev.hotspotOn)
                }
            }
            Column {
                y: apHead.height + 22
                spacing: 12
                Repeater {
                    model: [
                        ["Network", dev.hotspotName !== "" ? dev.hotspotName : "—", true],
                        ["Password", dev.hotspotOn ? dev.hotspotPassword : "••••••••", true],
                        ["Car address", dev.hotspotOn ? dev.hotspotAddress : dev.busy !== "" ? "…" : "off", dev.hotspotOn],
                        ["Devices", dev.hotspotOn && dev.hotspotDevices >= 0 ? "" + dev.hotspotDevices : "—", dev.hotspotOn]
                    ]
                    Row {
                        spacing: 24
                        height: 40
                        Text { width: 200; text: modelData[0]; font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold; font.letterSpacing: 2.5; font.capitalization: Font.AllUppercase; color: Theme.textDim; anchors.baseline: value.baseline }
                        Text { id: value; text: modelData[1]; font.family: Theme.fontFamily; font.pixelSize: Theme.fontTitle; color: modelData[2] ? Theme.text : Theme.textDim }
                    }
                }
            }
            SshStrip {
                width: parent.width
                anchors.bottom: parent.bottom
                on: dev.sshHotspot
                address: dev.hotspotAddress
                canTurnOn: dev.hotspotOn && dev.sshAvailable
                reason: !dev.sshAvailable ? "SSH server missing on the stick" : "Turn the hotspot on first"
                title: "SSH over the hotspot"
                onToggled: dev.setSshHotspot(!dev.sshHotspot)
            }
        }
    }

    PasswordKeyboard {
        id: keyboard
        anchors.fill: parent
        onAccepted: dev.join(path, text)
    }
}
