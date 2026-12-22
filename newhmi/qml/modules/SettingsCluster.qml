// System settings, Developer settings, Cluster diagnostics (design: ClusterDiagnostics; owner, 2026-12-21): a
// temporary mode for the instrument cluster's Android Auto map, to find where the cluster's own white car arrow comes
// from. Five rows (Normal, Map only, Test pattern, Grid with turns, No picture: the phone's map, a grey grid or nothing
// on the cluster, the turns sent or held) and what is going on now. `clusterDiag` (src/projection/
// ClusterDiag) does the work and refuses a mode outside P; it goes back to Normal when the car leaves P (its notice
// shows here, whichever page is open, as this page is built once and kept).
import QtQuick 2.5
import ".."
import "../components"

Item {
    id: page
    // picture: 0 map, 1 grid, 2 nothing (ClusterDiag::pictureOf); turns: sent (ClusterDiag::heldIn)
    readonly property var modes: [
        { name: "Normal", detail: "The phone's map, and its turns to the cluster", picture: 0, turns: true },
        { name: "Map only", detail: "The phone's map; no turns sent", picture: 0, turns: false },
        { name: "Test pattern", detail: "A grey grid in place of the map; no turns sent", picture: 1, turns: false },
        { name: "Grid with turns", detail: "The grey grid, and the phone's turns to the cluster", picture: 1, turns: true },
        { name: "No picture", detail: "Nothing from us on the cluster; no turns sent", picture: 2, turns: false }
    ]
    readonly property var views: ["No map", "Full map", "Pop-up", "Window"]

    Connections {
        target: clusterDiag
        onNotice: win.notify(text)
    }

    Row {
        anchors.fill: parent
        spacing: Theme.gap

        Card {
            width: (parent.width - Theme.gap) * 0.62; height: parent.height
            Item {
                id: modeHead
                width: parent.width; height: 40
                CardTitle { anchors.verticalCenter: parent.verticalCenter; icon: "cluster"; text: "Mode" }
                Row {  // the parked state, as a card state line
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    spacing: 10
                    Rectangle {
                        visible: clusterDiag.parked
                        anchors.verticalCenter: parent.verticalCenter
                        width: 8; height: 8; radius: 4; color: Theme.accent
                    }
                    Text {
                        text: clusterDiag.parked ? "Parked" : "Not in P: Normal only"
                        font.family: Theme.fontFamily; font.pixelSize: 22
                        color: clusterDiag.parked ? Theme.text : Theme.textDim
                    }
                }
            }
            Column {
                id: rows
                anchors { top: modeHead.bottom; topMargin: 16; bottom: parent.bottom }
                width: parent.width; spacing: 8
                opacity: clusterDiag.parked ? 1 : 0.4
                Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
                Repeater {
                    model: page.modes
                    Rectangle {
                        id: row
                        readonly property bool on: clusterDiag.mode === index
                        readonly property color ink: on ? Theme.accent : Theme.textDim
                        width: rows.width; height: (rows.height - 4 * rows.spacing) / 5; radius: Theme.radiusMd
                        color: Theme.raised; border.width: on ? 2 : 1; border.color: on ? Theme.accent : Theme.hairlineStrong
                        opacity: rowArea.pressed ? 0.7 : 1  // pressed shows at once, the return fades
                        Behavior on opacity { enabled: !rowArea.pressed; NumberAnimation { duration: 120 } }
                        // the cluster in small: the picture between two dim dial arcs
                        Rectangle {
                            x: 16; anchors.verticalCenter: parent.verticalCenter
                            width: 100; height: 60; radius: 8; clip: true
                            color: "transparent"; border.width: 1; border.color: row.ink
                            Repeater {
                                model: 2
                                Rectangle {
                                    x: index ? 83 : -25; y: 9; width: 42; height: 42; radius: 21
                                    color: "transparent"; border.width: 2; border.color: row.ink; opacity: 0.3
                                }
                            }
                            Rectangle {
                                id: map
                                x: 17; y: 5; width: 66; height: 50; radius: 3; clip: true
                                color: modelData.picture === 0 ? Qt.rgba(0.16, 0.62, 1, 0.16)
                                     : modelData.picture === 1 ? Qt.rgba(0.54, 0.58, 0.63, 0.45) : "transparent"
                                Repeater {  // the grid
                                    model: modelData.picture === 1 ? 5 : 0
                                    Rectangle { x: index * 16; width: 1; height: map.height; color: row.ink; opacity: 0.35 }
                                }
                                Repeater {
                                    model: modelData.picture === 1 ? 5 : 0
                                    Rectangle { y: index * 12; width: map.width; height: 1; color: row.ink; opacity: 0.35 }
                                }
                                // the map: a road
                                Rectangle { visible: modelData.picture === 0; y: 23; width: map.width; height: 1.5; color: row.ink; opacity: 0.25 }
                                Rectangle {
                                    visible: modelData.picture === 0
                                    x: 36; y: -4; width: 3; height: 58; radius: 1.5; rotation: 12
                                    color: row.ink; opacity: 0.55
                                }
                                // turns sent: the cluster's turn arrow
                                Rectangle {
                                    visible: modelData.turns
                                    x: 3; y: 3; width: 20; height: 15; radius: 3; color: Theme.surface
                                    Icon { anchors.centerIn: parent; name: "chevron-up"; size: 12; color: row.ink }
                                }
                            }
                        }
                        Column {
                            anchors { left: parent.left; leftMargin: 140; right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                            spacing: 2
                            Text { text: modelData.name; font.family: Theme.fontFamily; font.pixelSize: 22; color: row.on ? Theme.accent : Theme.text }
                            Text {
                                width: parent.width; elide: Text.ElideRight
                                text: modelData.detail; font.family: Theme.fontFamily; font.pixelSize: 17; color: Theme.textDim
                            }
                        }
                        MouseArea {
                            id: rowArea
                            anchors.fill: parent
                            enabled: clusterDiag.parked
                            onClicked: clusterDiag.setMode(index)
                        }
                    }
                }
            }
        }

        Card {
            width: (parent.width - Theme.gap) * 0.38; height: parent.height
            CardTitle { id: nowTitle; height: 40; icon: "eye"; text: "Now" }
            Column {
                y: nowTitle.height + 16
                width: parent.width
                Repeater {
                    model: [
                        { label: "Mode", value: page.modes[clusterDiag.mode].name },
                        { label: "Cluster view", value: clusterDiag.view >= 0 && clusterDiag.view < 4 ? page.views[clusterDiag.view]
                                                        : "Not reported" },
                        { label: "Android Auto", value: clusterDiag.aaConnected ? "Connected" : "Not connected" },
                        { label: "Turns to the cluster", value: clusterDiag.turns === "off" ? "Off (car writes)"
                                                                : clusterDiag.turns === "held" ? "Held" : "Sent" }
                    ]
                    Item {
                        width: parent.width; height: 96
                        Rectangle { width: parent.width; height: 1; color: Theme.hairline; visible: index > 0 }
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 6
                            Text {
                                text: modelData.label; font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel
                                font.weight: Font.DemiBold; font.letterSpacing: 2.5; font.capitalization: Font.AllUppercase
                                color: Theme.textDim
                            }
                            Text { text: modelData.value; font.family: Theme.fontFamily; font.pixelSize: 24; color: Theme.text }
                        }
                    }
                }
            }
        }
    }
}
