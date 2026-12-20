// System settings, Language (design: SettingsLanguage): the units the instrument panel and our screens use, written
// to the car like the Car settings (src/car/VehicleSettings, category "Units": distance 49 / 573, consumption 50 / 574,
// temperature 52 without a read id; only with their ids in nachmi/writes). The language: our screens are English; the
// car's language (572) is shown, but its write id is not known, so it cannot be changed yet.
import QtQuick 2.5
import ".."
import "../components"

Item {
    readonly property var items: vehicle.items  // builds 39 maps per read: once
    function item(key) { var l = items; for (var i = 0; i < l.length; ++i) if (l[i].key === key) return l[i]; return null }

    Row {
        anchors.fill: parent
        spacing: Theme.gap

        Card {
            width: (parent.width - Theme.gap) / 2; height: parent.height
            CardTitle {
                id: langHead
                height: 40
                icon: "language"
                text: "Language"
            }
            Rectangle {
                y: langHead.height + 18
                width: parent.width; height: Theme.touchMin; radius: Theme.radiusMd
                color: Theme.raised
                Row {
                    anchors { left: parent.left; leftMargin: 24; verticalCenter: parent.verticalCenter }
                    spacing: 18
                    Rectangle { width: 28; height: 28; radius: 14; color: "transparent"; border.color: Theme.accent; border.width: 2; anchors.verticalCenter: parent.verticalCenter
                                Rectangle { anchors.centerIn: parent; width: 14; height: 14; radius: 7; color: Theme.accent } }
                    Text { text: "English"; font.family: Theme.fontFamily; font.pixelSize: Theme.fontControl; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
                }
            }
            Text {
                anchors.bottom: parent.bottom; width: parent.width; wrapMode: Text.WordWrap
                text: "Our screens are in English. The instrument panel's language (code "
                      + (vehicle.revision >= 0 && vehicle.raw(572) >= 0 ? vehicle.raw(572) : "–")
                      + ") cannot be changed from here yet: the car's language signal is not decoded."
                font.family: Theme.fontFamily; font.pixelSize: 18; color: Theme.textDim
            }
        }

        Card {
            width: (parent.width - Theme.gap) / 2; height: parent.height
            CardTitle {
                id: unitHead
                height: 40
                icon: "ruler"
                text: "Units"
            }
            Column {
                y: unitHead.height + 12
                width: parent.width
                Repeater {
                    model: ["distance", "consumption", "temperature"]
                    Item {
                        readonly property var it: item(modelData)
                        readonly property bool can: vehicle.canWrite(modelData)
                        width: parent.width; height: 84
                        Rectangle { width: parent.width; height: 1; color: Theme.hairline; visible: index > 0 }
                        Text { anchors.verticalCenter: parent.verticalCenter; text: it ? it.title : ""; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.text }
                        Segmented {
                            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                            width: 320; height: 60; fontSize: 18; upper: false
                            model: it ? it.options : []
                            current: { var v = vehicle.revision >= 0 && it ? vehicle.raw(it.read) : -1; return v < 0 ? 0 : v }
                            pending: vehicle.revision >= 0 ? vehicle.pending(modelData) : -1
                            opacity: can ? 1 : 0.5
                            onPicked: can ? vehicle.write(modelData, index) : win.notify("Units: read only (the ids are not in nachmi/writes)")
                        }
                    }
                }
            }
            Text {
                anchors.bottom: parent.bottom; width: parent.width; wrapMode: Text.WordWrap
                text: "Units change the instrument panel and this screen together."
                font.family: Theme.fontFamily; font.pixelSize: 18; color: Theme.textDim
            }
        }
    }
}
