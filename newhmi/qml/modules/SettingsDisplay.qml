// System settings, Display (design: SettingsDisplay; src/settings/DisplaySettings as `display`, the vendor's
// DisplayManager): brightness with the car's day / night state, and turning the screen off (main.qml: a touch, a
// steering-wheel key or the volume knob wakes it); the Android Auto & CarPlay size (`projection.size`); the driver
// display's Personal 1 / 2 layouts (src/car/DriverDisplay as `driverDisplay`).
import QtQuick 2.5
import ".."
import "../components"

Item {
    id: ds
    onVisibleChanged: if (visible && win.warming !== "Settings") display.refresh()
    property int dragged: -1  // the level under the finger while dragging; sent on release and every 250 ms

    property int personal: 1  // Driver display: which personal layout the choices set

    Row {
        anchors.fill: parent
        spacing: Theme.gap

        // left: Brightness (compact) above the Android Auto & CarPlay size
        Column {
            width: (parent.width - Theme.gap) * 0.4255; height: parent.height
            spacing: Theme.gap

            Card {
                width: parent.width; height: 316
                Item {
                    width: parent.width; height: 40
                    CardTitle {
                        anchors.verticalCenter: parent.verticalCenter
                        icon: "sun"
                        text: "Brightness"
                    }
                    Text { visible: display.available; anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                           text: (display.night ? "Night" : "Day") + " · from the car"
                           font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim }
                }
                Text {
                    visible: !display.available
                    y: 54; width: parent.width; wrapMode: Text.WordWrap
                    text: "Not available: the car's DisplayManager does not answer"
                    font.family: Theme.fontFamily; font.pixelSize: 20; color: Theme.textDim
                }
                // the level beside − slider +, one row
                Item {
                    id: levelRow
                    visible: display.available
                    y: 54; width: parent.width; height: Theme.touchMin
                    readonly property int level: ds.dragged >= 0 ? ds.dragged : display.brightness
                    Text { id: levelText; width: 96; anchors.verticalCenter: parent.verticalCenter; horizontalAlignment: Text.AlignHCenter
                           text: levelRow.level; font.family: Theme.fontFamily; font.pixelSize: Theme.fontColumn; font.weight: Font.Light; color: Theme.text }
                    HmiButton { id: minus; anchors { left: levelText.right; leftMargin: 16 } width: Theme.touchMin; height: width; radius: width / 2; icon: "minus"
                                onClicked: display.setBrightness(Math.max(0, display.brightness - 1)) }
                    HmiButton { id: plus; anchors.right: parent.right; width: Theme.touchMin; height: width; radius: width / 2; icon: "plus"
                                onClicked: display.setBrightness(Math.min(display.maxLevel, display.brightness + 1)) }
                    Item {
                        id: track
                        anchors { left: minus.right; right: plus.left; leftMargin: 24; rightMargin: 24 }
                        height: parent.height
                        readonly property real frac: levelRow.level / Math.max(1, display.maxLevel)
                        Rectangle { y: 38; width: parent.width; height: 8; radius: 4; color: Theme.raised }
                        Rectangle { y: 38; width: parent.width * track.frac; height: 8; radius: 4; color: Theme.accent }
                        Rectangle { x: parent.width * track.frac - 22; y: 20; width: 44; height: 44; radius: 22; color: Theme.text
                                    border.color: Theme.accentGlow; border.width: 6 }
                        MouseArea {
                            anchors.fill: parent
                            function at(x) { return Math.round(Math.max(0, Math.min(1, x / width)) * display.maxLevel) }
                            onPressed: ds.dragged = at(mouse.x)
                            onPositionChanged: ds.dragged = at(mouse.x)
                            onReleased: { display.setBrightness(ds.dragged); ds.dragged = -1 }
                            Timer { interval: 250; repeat: true; running: parent.pressed; onTriggered: if (ds.dragged >= 0) display.setBrightness(ds.dragged) }
                        }
                    }
                }
                // screen off, at the foot under a hairline
                Item {
                    id: foot
                    visible: display.available
                    anchors.bottom: parent.bottom
                    width: parent.width; height: Theme.touchMin + 16
                    Rectangle { width: parent.width; height: 1; color: Theme.hairline }
                    HmiButton { id: off; y: 16; width: 300; height: Theme.touchMin; radius: height / 2; fill: "transparent"
                                icon: "screen-off"; iconSize: 30; fontSize: 20; text: "Turn the screen off"; onClicked: display.screenOff() }
                    Text { anchors { left: off.right; leftMargin: 18; right: parent.right; verticalCenter: off.verticalCenter }
                           wrapMode: Text.WordWrap; text: "A touch or a key wakes it."
                           font.family: Theme.fontFamily; font.pixelSize: 18; color: Theme.textDim }
                }
            }

            // Android Auto & CarPlay: how much of the screen they take (src/projection/ProjectionScreen `size`); the
            // chosen tile is ringed as the Personal tiles. A change while one runs reconnects it at the new size.
            Card {
                width: parent.width; height: parent.height - 316 - Theme.gap
                CardTitle { id: projTitle; height: 40; icon: "android-auto"; text: "Android Auto & CarPlay" }
                Row {
                    id: sizes
                    anchors { top: projTitle.bottom; topMargin: 12; bottom: parent.bottom }
                    width: parent.width; spacing: 12
                    Repeater {
                        model: [{ size: "left", name: "Left column" }, { size: "both", name: "Both columns" }, { size: "full", name: "Full screen" }]
                        Rectangle {
                            readonly property bool on: win.phone.size === modelData.size
                            readonly property color ink: on ? Theme.accent : Theme.textDim
                            width: (sizes.width - 24) / 3; height: Math.max(Theme.touchMin, sizes.height); radius: Theme.radiusMd
                            color: Theme.raised; border.width: on ? 2 : 1; border.color: on ? Theme.accent : Theme.hairlineStrong
                            Column {
                                anchors.centerIn: parent
                                spacing: 8
                                // the screen in small (192 x 72 at a tenth): columns dim, the phone's picture filled
                                Rectangle {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: 96; height: 36; radius: 3; color: "transparent"; border.width: 1; border.color: ink
                                    Rectangle { visible: modelData.size !== "full"; x: 3; y: 3; width: 11; height: 30; radius: 2; color: Theme.textDim; opacity: 0.25 }
                                    Rectangle { visible: modelData.size === "both"; x: 82; y: 3; width: 11; height: 30; radius: 2; color: Theme.textDim; opacity: 0.25 }
                                    Rectangle { x: modelData.size === "full" ? 3 : 16; y: 3; height: 30; radius: 2
                                                width: modelData.size === "full" ? 90 : modelData.size === "both" ? 64 : 77
                                                color: Qt.rgba(ink.r, ink.g, ink.b, 0.35); border.width: 1; border.color: ink }
                                }
                                Text { anchors.horizontalCenter: parent.horizontalCenter; text: modelData.name
                                       font.family: Theme.fontFamily; font.pixelSize: 20; color: ink }
                            }
                            MouseArea { anchors.fill: parent; onClicked: win.phone.size = modelData.size }
                        }
                    }
                }
            }
        }

        Card {
            width: (parent.width - Theme.gap) * 0.5745; height: parent.height
            Item {
                id: ddHead
                width: parent.width; height: 40
                CardTitle { anchors.verticalCenter: parent.verticalCenter; icon: "display"; text: "Driver display" }
                Text { anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                       text: driverDisplay.writable ? "Shown left of the middle" : "Read only: 218, 219, 220 not in writes"
                       font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim }
            }
            // Personal 1 and 2: the layouts the driver scrolls between; the one being set is ringed
            Row {
                id: personals
                y: ddHead.height + 14
                width: parent.width; spacing: 12
                Repeater {
                    model: 2
                    Rectangle {
                        readonly property int which: index + 1
                        readonly property bool on: ds.personal === which
                        width: (personals.width - 12) / 2; height: Theme.touchMin; radius: Theme.radiusMd
                        color: Theme.raised; border.width: on ? 2 : 1; border.color: on ? Theme.accent : Theme.hairlineStrong
                        Column {
                            anchors { left: parent.left; right: parent.right; leftMargin: 22; rightMargin: 22; verticalCenter: parent.verticalCenter }
                            spacing: 4
                            Text { text: "Personal " + which; font.family: Theme.fontFamily; font.pixelSize: 15; font.weight: Font.DemiBold
                                   font.letterSpacing: 2; font.capitalization: Font.AllUppercase; color: on ? Theme.accent : Theme.textDim }
                            Text { width: parent.width; elide: Text.ElideRight; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.text
                                   text: driverDisplay.name(which === 1 ? driverDisplay.personal1 : driverDisplay.personal2) }
                        }
                        MouseArea { anchors.fill: parent; onClicked: ds.personal = which }
                    }
                }
            }
            Text {
                visible: driverDisplay.offered.length === 0
                anchors { top: personals.bottom; topMargin: 40; horizontalCenter: parent.horizontalCenter }
                text: "Waiting for the car to say which layouts it offers"
                font.family: Theme.fontFamily; font.pixelSize: 20; color: Theme.textDim
            }
            // the layouts the car offers; more than nine scroll
            Flickable {
                anchors { top: personals.bottom; topMargin: 14; bottom: parent.bottom; left: parent.left; right: parent.right }
                clip: contentHeight > height  // only when it scrolls: clipping cuts the active pill's glow
                contentHeight: grid.height
                boundsBehavior: Flickable.StopAtBounds
                Grid {
                    id: grid
                    width: parent.width; columns: 3; spacing: 8
                    Repeater {
                        model: driverDisplay.offered
                        HmiButton {
                            width: (grid.width - 16) / 3; height: Theme.touchMin; radius: height / 2; fontSize: 20
                            text: modelData.name
                            active: modelData.value === (ds.personal === 1 ? driverDisplay.personal1 : driverDisplay.personal2)
                            onClicked: driverDisplay.choose(ds.personal, modelData.value)
                        }
                    }
                }
            }
        }
    }
}
