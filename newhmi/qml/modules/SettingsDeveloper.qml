// System settings, Developer settings (design: DeveloperSettings; owner, 2026-11-08: "a neat page with settings, and
// the Wi-Fi menu a submenu of it"): the FPS counter (src/shell/FpsCounter), the panel at 60 Hz, experimental
// (src/shell/PanelRate; on asks first with the Keep 60 Hz? dialog in Settings.qml), and the way to Wi-Fi & SSH
// (SettingsWifi, the section "Wi-Fi & SSH", whose back button returns here).
import QtQuick 2.5
import ".."
import "../components"

Item {
    id: devPage
    readonly property var dev: win.dev

    Row {
        anchors.fill: parent
        spacing: Theme.gap
        readonly property real cardW: (width - spacing) / 2

        Card {
            width: parent.cardW; height: parent.height
            CardTitle { id: displayTitle; height: 40; icon: "display"; text: "Display" }
            Column {
                y: displayTitle.height + 12
                width: parent.width
                Repeater {
                    model: [
                        { key: "fps", title: "FPS counter", tag: "",
                          detail: "Frames per second in the top bar on every screen; on Performance a tap runs the benchmark" },
                        { key: "hz", title: "60 Hz", tag: "Experimental",
                          detail: "The panel at 60 Hz instead of 49.65: Android Auto without judder" }
                    ]
                    Item {
                        width: parent.width; height: 96
                        Rectangle { width: parent.width; height: 1; color: Theme.hairline; visible: index > 0 }
                        Column {
                            anchors { left: parent.left; right: sw.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
                            Row {
                                spacing: 12
                                Text { id: rowTitle; text: modelData.title; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.text }
                                Rectangle {  // the "experimental" tag
                                    visible: modelData.tag !== ""
                                    anchors.verticalCenter: rowTitle.verticalCenter
                                    width: tagText.width + 20; height: 26; radius: 13
                                    color: "transparent"; border.color: Theme.hairlineStrong; border.width: 1
                                    Text {
                                        id: tagText
                                        anchors.centerIn: parent
                                        text: modelData.tag; font.family: Theme.fontFamily; font.pixelSize: 15; font.weight: Font.DemiBold
                                        font.letterSpacing: 2; font.capitalization: Font.AllUppercase; color: Theme.textDim
                                    }
                                }
                            }
                            Text {
                                width: parent.width; wrapMode: Text.WordWrap; textFormat: Text.StyledText
                                text: modelData.detail + (modelData.key === "hz" && panelRate.hz > 0
                                      ? ". Now <font color='" + Theme.text + "'>" + panelRate.hz.toFixed(2) + " Hz</font>" : "")
                                font.family: Theme.fontFamily; font.pixelSize: 17; color: Theme.textDim
                            }
                        }
                        Switch {
                            id: sw
                            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                            checked: modelData.key === "fps" ? frameCounter.enabled : panelRate.hz > 55
                            enabled: modelData.key === "fps" || !panelRate.testing
                            onClicked: {
                                if (modelData.key === "fps") {
                                    frameCounter.enabled = !frameCounter.enabled
                                    return
                                }
                                if (checked)
                                    panelRate.revert()
                                else
                                    panelRate.test60()
                                if (panelRate.message !== "")
                                    win.notify(panelRate.message)
                            }
                        }
                    }
                }
            }
        }

        Card {
            width: parent.cardW; height: parent.height
            CardTitle { id: netTitle; height: 40; icon: "wifi"; text: "Network" }
            Item {  // opens Wi-Fi & SSH
                y: netTitle.height + 12
                width: parent.width; height: 96
                opacity: netArea.pressed ? 0.6 : 1  // pressed shows at once, the return fades
                Behavior on opacity { enabled: !netArea.pressed; NumberAnimation { duration: 120 } }
                Column {
                    anchors { left: parent.left; right: chevron.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
                    Text { text: "Wi-Fi & SSH"; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.text }
                    Text {
                        width: parent.width; elide: Text.ElideRight; textFormat: Text.StyledText
                        text: dev.wifiState === "connected"
                              ? "<font color='" + Theme.text + "'>Connected</font>" + (dev.wifiName !== "" ? " · " + dev.wifiName : "")
                              : dev.hotspotOn ? "<font color='" + Theme.text + "'>Hotspot on</font>"
                              : "<font color='" + Theme.text + "'>Off</font>"
                        font.family: Theme.fontFamily; font.pixelSize: 17; color: Theme.textDim
                    }
                }
                Icon { id: chevron; anchors { right: parent.right; verticalCenter: parent.verticalCenter } name: "chevron-right"; size: 28; color: Theme.textDim }
                MouseArea { id: netArea; anchors.fill: parent; onClicked: win.settingsSection = "Wi-Fi & SSH" }
            }
        }
    }
}
