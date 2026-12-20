// System settings, About (design: SettingsAbout): what runs, and the two resets that concern our HMI only. Restore
// factory HMI quits nachmi (scripts/unit/nachmi.cmd brings the vendor HMI back, as Home's button does); Reset nachmi
// settings forgets our stored settings (src/settings/SystemStore: sound presets, summer time). Both need two taps.
// Restart head unit (carPower.restartUnit: the vendor's nsm-reboot) needs two taps too. Drive logs opens SettingsLogs
// (the section "Drive logs": the saved drive logs and Save to USB); its row shows how many there are and their size.
import QtQuick 2.5
import ".."
import "../components"

Item {
    id: about
    readonly property double startedAt: Date.now()
    function runningFor() {
        var m = Math.max(0, Math.floor((win.now.getTime() - startedAt) / 60000))
        return m < 60 ? m + " min" : Math.floor(m / 60) + " h " + (m % 60) + " min"
    }
    onVisibleChanged: if (visible) logDump.refresh()
    property string armed: ""
    Timer { id: disarm; interval: 4000; onTriggered: about.armed = "" }
    function tap(what, action) {
        if (armed !== what) { armed = what; disarm.restart(); return }
        armed = ""
        action()
    }

    Row {
        anchors.fill: parent
        spacing: Theme.gap

        Card {
            width: (parent.width - Theme.gap) / 2; height: parent.height
            CardTitle {
                id: head
                height: 40
                icon: "about"
                text: "This head unit"
            }
            Column {
                y: head.height + 22
                spacing: 14
                Repeater {
                    id: aboutRows
                    // a fixed count: changed values update the rows in place instead of rebuilding them
                    readonly property var rows: [
                        ["nachmi", "built " + (typeof nachmiBuild === "undefined" ? "?" : nachmiBuild)],
                        ["Firmware", typeof firmwareVersion === "undefined" || firmwareVersion === "" ? "—" : firmwareVersion],
                        ["Screen", "1920 × 720 · 49.65 Hz"],
                        ["Bluetooth", bluetooth.hostName !== "" ? bluetooth.hostName : "—"],
                        ["Running for", about.runningFor()]
                    ]
                    model: 5
                    Row {
                        spacing: 28
                        Text { width: 200; text: aboutRows.rows[index][0]; font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold
                               font.letterSpacing: 2.5; font.capitalization: Font.AllUppercase; color: Theme.textDim; anchors.baseline: v.baseline }
                        Text { id: v; text: aboutRows.rows[index][1]; font.family: Theme.fontFamily; font.pixelSize: Theme.fontControl; color: Theme.text }
                    }
                }
            }
        }

        Card {
            width: (parent.width - Theme.gap) / 2; height: parent.height
            CardTitle {
                id: resetHead
                height: 40
                icon: "reset"
                text: "Reset"
            }
            Column {
                y: resetHead.height + 12
                width: parent.width
                Repeater {
                    model: [
                        { key: "restore", title: "Restore factory HMI", detail: "Quits nachmi; the car's own screens come back", button: "Restore" },
                        { key: "restart", title: "Restart head unit", detail: "", button: "Restart" },
                        { key: "reset", title: "Reset nachmi settings", detail: "Sound presets, summer time. The car's settings stay", button: "Reset" },
                        { key: "logs", title: "Drive logs", detail: "", button: "Open" }
                    ]
                    Item {
                        width: parent.width; height: 88  // 4 rows and the note fit; buttons stay touchMin (84)
                        Rectangle { width: parent.width; height: 1; color: Theme.hairline; visible: index > 0 }
                        Column {
                            anchors { left: parent.left; right: btn.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                            Text { text: modelData.title; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.text }
                            Text { width: parent.width
                                   text: modelData.key !== "logs" ? modelData.detail
                                         : logDump.drives.length + (logDump.drives.length === 1 ? " drive · " : " drives · ") + Math.round(logDump.usedMb) + " MB"
                                   elide: Text.ElideRight; font.family: Theme.fontFamily; font.pixelSize: 17; color: Theme.textDim }
                        }
                        HmiButton {
                            id: btn
                            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                            width: 180; height: Theme.touchMin; radius: height / 2; fill: "transparent"; fontSize: 20
                            tint: modelData.key === "reset" ? Theme.heat : Theme.text
                            text: about.armed === modelData.key ? "Tap again" : modelData.button
                            onClicked: modelData.key === "logs" ? win.settingsSection = "Drive logs"
                                       : about.tap(modelData.key, modelData.key === "restore"
                                                   ? function() { Qt.quit() }
                                                   : modelData.key === "restart"
                                                   ? function() { win.notify(carPower.restartUnit() ? "Restarting…" : "Restart failed") }
                                                   : function() { systemStore.reset(); win.notify("nachmi settings reset") })
                        }
                    }
                }
            }
        }
    }
}
