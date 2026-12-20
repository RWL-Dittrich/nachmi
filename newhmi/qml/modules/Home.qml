// Home: range and charge as the hero, app tiles, and the way back to the factory HMI.
import QtQuick 2.5
import QtGraphicalEffects 1.0
import ".."
import "../components"

Item {
    id: home

    Card {
        id: hero
        width: (parent.width - Theme.gap) * 0.6
        height: parent.height
        // Accent glow along the bottom that fills with the battery: full = the whole underside, half = the left half,
        // with a soft 150 px edge; no data = no glow. The band is the design's fade (accent-glow at the bottom edge,
        // gone at 0.6 x 0.9 of the height) as a native Rectangle gradient; the mask is redrawn only when the charge
        // changes.
        Item {
            id: glow
            readonly property real soc: win.car.online && win.car.soc >= 0 ? win.car.soc / 100 : 0
            readonly property real feather: 150
            x: -Theme.gutter + 1; y: -Theme.gutter + 1
            width: hero.width - 2; height: hero.height - 2
            z: -1
            Rectangle {
                id: band
                anchors.fill: parent
                radius: Theme.radiusLg - 1
                visible: false
                gradient: Gradient {
                    GradientStop { position: 0.46; color: Qt.rgba(Theme.accentGlow.r, Theme.accentGlow.g, Theme.accentGlow.b, 0) }
                    GradientStop { position: 1; color: Theme.accentGlow }
                }
            }
            LinearGradient {
                id: chargeMask
                anchors.fill: parent
                visible: false
                // at 0 % the fade sits left of the card, at 100 % right of it
                start: Qt.point(glow.soc * (width + glow.feather) - glow.feather, 0)
                end: Qt.point(glow.soc * (width + glow.feather), 0)
                gradient: Gradient {
                    GradientStop { position: 0; color: "white" }
                    GradientStop { position: 1; color: "transparent" }
                }
            }
            OpacityMask { anchors.fill: parent; source: band; maskSource: chargeMask }
        }
        Label { text: "Range" }
        // the whole card opens the Energy screen (design HomeScreen: "Energy ›" at the top right)
        Label { anchors.right: parent.right; text: "Energy ›" }
        MouseArea { x: -Theme.gutter; y: -Theme.gutter; width: hero.width; height: hero.height; onClicked: win.open("Energy") }
        Row {
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: -20
            spacing: 16
            Text { id: range; text: win.car.online && win.car.range >= 0 ? "" + win.distance(win.car.range) : "---"; font.family: Theme.fontFamily; font.pixelSize: Theme.fontHero; font.weight: Font.Light; color: Theme.text }
            Text { text: win.miles ? "mi" : "km"; anchors.baseline: range.baseline; font.family: Theme.fontFamily; font.pixelSize: 44; color: Theme.textDim }
        }
        Column {
            anchors.bottom: parent.bottom
            width: parent.width
            spacing: 20
            Item {
                width: parent.width
                height: soc.height
                Text { id: soc; text: win.car.online && win.car.soc >= 0 ? win.car.soc + " %" : "-- %"; font.family: Theme.fontFamily; font.pixelSize: 56; font.weight: Font.Light; color: Theme.text }
                Text {
                    anchors { right: parent.right; baseline: soc.baseline }
                    visible: !win.car.online
                    text: "No car data yet"
                    font.family: Theme.fontFamily; font.pixelSize: Theme.fontControl; color: Theme.textDim
                }
                // Charging state (design HomeScreen): worked out by `energy` (battery % rising while standing; no car
                // signal for it is known yet). Shown only while charging, nothing while driving or parked (owner,
                // 2026-11-03: not "Delayed charging" all the time; the delayed start is in Car settings, Charging).
                Column {
                    id: chargeState
                    readonly property var c: typeof energy === "undefined" ? ({ charging: false }) : energy.charge
                    anchors { right: parent.right; verticalCenter: soc.verticalCenter }
                    visible: win.car.online && chargeState.c.charging
                    spacing: 4
                    Row {
                        anchors.right: parent.right
                        spacing: 10
                        Rectangle {
                            width: 8; height: 8; radius: 4; anchors.verticalCenter: parent.verticalCenter
                            color: Theme.accent
                        }
                        Text {
                            text: "Charging" + (chargeState.c.kw >= 0 ? " · " + chargeState.c.kw.toFixed(chargeState.c.kw < 10 ? 1 : 0) + " kW" : "")
                            font.family: Theme.fontFamily; font.pixelSize: Theme.fontControl
                            color: Theme.text
                        }
                    }
                    Text {
                        anchors.right: parent.right
                        visible: text !== ""
                        text: chargeState.c.minutesToFull >= 0
                              ? "Full about " + Qt.formatTime(new Date(win.now.getTime() + chargeState.c.minutesToFull * 60000), "HH:mm") : ""
                        font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; color: Theme.textDim
                    }
                }
            }
            Rectangle {
                width: parent.width; height: 10; radius: 5; color: Theme.raised
                RectangularGlow {
                    anchors.fill: charge
                    visible: charge.visible
                    glowRadius: 9
                    spread: 0.1
                    color: Theme.accent
                    cornerRadius: charge.radius + glowRadius
                }
                Rectangle {
                    id: charge
                    visible: win.car.online && win.car.soc >= 0
                    width: Math.max(height, parent.width * win.car.soc / 100); height: parent.height; radius: 5
                    Behavior on width { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }  // small motion
                    color: Theme.accent
                }
            }
        }
    }

    Item {
        x: hero.width + Theme.gap
        width: parent.width - x
        height: parent.height

        Grid {
            id: tiles
            columns: 2
            spacing: Theme.gap
            readonly property real tileW: (parent.width - Theme.gap) / 2
            readonly property real tileH: (parent.height - 2 * Theme.gap) / 3
            AppTile { width: tiles.tileW; height: tiles.tileH; name: "Climate"; icon: "climate"; status: !win.car.online ? "No car data yet" : win.climateOff ? "Off" : win.tempText(win.car.tempLeft) + "°" + (win.autoOn ? " · AUTO" : ""); onClicked: win.open("Climate") }
            AppTile { width: tiles.tileW; height: tiles.tileH; name: "Media"; icon: "media"; status: win.mediaOn ? win.nowPlaying : "--"; implemented: win.mediaOn; onClicked: win.open("Media") }
            // Phone (design HomeScreen, PhoneScreen): the Phone menu; Android Auto / CarPlay start by themselves when the
            // phone connects and the menu's Open brings them back
            AppTile {
                readonly property bool cp: win.phone.carPlay
                readonly property string btName: calls.phoneName
                width: tiles.tileW; height: tiles.tileH; name: "Phone"; icon: "phone"
                status: (btName !== "" ? btName : "No phone") + (cp ? " · CarPlay" : win.phone.androidAuto === "connected" ? " · Android Auto"
                        : win.phone.androidAuto === "connecting" ? " · Android Auto connecting…" : "")
                onClicked: win.openPhone("")
            }
            AppTile { width: tiles.tileW; height: tiles.tileH; name: "Car"; icon: "car"; status: "Settings"
                      onClicked: win.openCar("") }
            Item { width: tiles.tileW; height: tiles.tileH }  // Restore factory HMI sits here (below)
            AppTile {
                readonly property real best: perf.times[1].best
                width: tiles.tileW; height: tiles.tileH; name: "Performance"; icon: "speed"
                status: best >= 0 ? "Best 0–100 · " + best.toFixed(2) + " s" : "Timed runs"
                onClicked: win.open("Performance")
            }
        }

        // Quitting hands the screen back: scripts/unit/nachmi.cmd restores the vendor HMI whenever we exit.
        // Two taps, so a stray touch while driving cannot do it.
        HmiButton {
            id: restore
            property bool armed: false
            anchors.bottom: parent.bottom
            width: tiles.tileW
            height: tiles.tileH
            icon: "power"
            text: armed ? "Tap again to restore" : "Restore factory HMI"
            fill: Theme.surface
            active: armed
            onClicked: armed ? Qt.quit() : armed = true
            Timer { running: restore.armed; interval: 4000; onTriggered: restore.armed = false }
        }
    }
}
