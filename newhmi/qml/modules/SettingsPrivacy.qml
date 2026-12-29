// System settings, Privacy (design: SettingsPrivacy): what the car's telematics box may share, written to the car like
// the Car settings (src/car/VehicleSettings, key "privacy": 165 / 668). The chosen row is what the car reports.
import QtQuick 2.5
import ".."
import "../components"

Card {
    id: page
    readonly property bool can: vehicle.canWrite("privacy")
    readonly property int current: vehicle.revision >= 0 ? vehicle.raw(668) : -1
    readonly property int pending: vehicle.revision >= 0 ? vehicle.pending("privacy") : -1

    CardTitle { id: head; height: 40; icon: "privacy"; text: "The car shares" }
    Column {
        y: head.height + 16
        width: parent.width; spacing: 8
        opacity: page.can ? 1 : 0.5
        Repeater {
            model: [
                { value: 2, name: "Data and location", detail: "Remote commands from the phone work" },
                { value: 1, name: "Data only", detail: "The car's location is not shared" },
                { value: 0, name: "Nothing", detail: "The car refuses remote commands" }
            ]
            Rectangle {
                id: row
                readonly property bool on: (page.pending >= 0 ? page.pending : page.current) === modelData.value
                readonly property color mark: page.pending >= 0 ? Theme.pending : Theme.accent
                width: parent.width; height: 128; radius: Theme.radiusMd
                color: Theme.raised; border.width: on ? 2 : 1; border.color: on ? mark : Theme.hairlineStrong
                opacity: area.pressed ? 0.7 : 1  // pressed shows at once, the return fades
                Behavior on opacity { enabled: !area.pressed; NumberAnimation { duration: 120 } }
                Rectangle {
                    x: 24; anchors.verticalCenter: parent.verticalCenter
                    width: 28; height: 28; radius: 14
                    color: "transparent"; border.width: 2; border.color: row.on ? row.mark : Theme.textDim
                    Rectangle { visible: row.on; anchors.centerIn: parent; width: 14; height: 14; radius: 7; color: row.mark }
                }
                Column {
                    x: 76; anchors.verticalCenter: parent.verticalCenter
                    spacing: 4
                    Text { text: modelData.name; font.family: Theme.fontFamily; font.pixelSize: 24; color: row.on && page.pending < 0 ? Theme.accent : Theme.text }
                    Text { text: modelData.detail; font.family: Theme.fontFamily; font.pixelSize: 18; color: Theme.textDim }
                }
                MouseArea {
                    id: area
                    anchors.fill: parent
                    onClicked: page.can ? vehicle.write("privacy", modelData.value) : win.notify("Privacy: read only (the ids are not in nachmi/writes)")
                }
            }
        }
    }
}
