// Performance settings (design PerformanceSettings), opened by the settings button in Performance's G card: the launch
// effect on or off and its colour, the G-meter (Auto, Circle, Slider), and two resets (flame calibration; times and
// peaks), each two taps as on About. All of it lives in `perf` (src/car/Performance) and performance.json.
import QtQuick 2.5
import ".."
import "../components"

Item {
    id: ps
    property string armed: ""
    Timer { id: disarm; interval: 4000; onTriggered: ps.armed = "" }
    function tap(what, action) {
        if (armed !== what) { armed = what; disarm.restart(); return }
        armed = ""
        action()
    }
    // name, then the swatch's ramp from the hot top to the dark bottom (Flames.qml colours the fire the same way)
    readonly property var swatches: [["Fire", "#fff6d0", "#ff8a1e", "#8a1600"], ["Red", "#ffe0e6", "#ff2a1a", "#5a0008"],
                                     ["Blue", "#e6fbff", "#2a7dff", "#061a5c"], ["Green", "#f4ffd6", "#3dff4a", "#08451a"]]
    readonly property var meterNotes: ["The circle once the car gives lateral G, otherwise the slider.",
                                       "Always the circle; without lateral G the ball only moves up and down.",
                                       "Always the slider: forward and back G only."]

    // the settings and the calibration page (Measured pulls): a change between them is a screen change
    property string page: ""
    property string shownPage: ""  // follows page when the swap reaches it
    onPageChanged: visible ? swap.restart() : shownPage = page
    onVisibleChanged: if (!visible) page = ""
    SequentialAnimation {
        id: swap
        onRunningChanged: win.motion(running)
        NumberAnimation { target: body; property: "opacity"; to: 0; duration: 120; easing.type: Easing.InQuad }
        ScriptAction { script: { ps.shownPage = ps.page; body.y = 24 } }
        ParallelAnimation {
            NumberAnimation { target: body; property: "opacity"; to: 1; duration: 220; easing.type: Easing.OutCubic }
            NumberAnimation { target: body; property: "y"; to: 0; duration: 220; easing.type: Easing.OutCubic }
        }
    }
    Item {
        id: body
        width: parent.width; height: parent.height
        Item {
            anchors.fill: parent
            visible: ps.shownPage === ""
            SectionHeader {
                id: header
                width: parent.width
                icon: "speed"
                title: "Performance settings"
                onBack: win.perfSettings = false
            }

            Row {
                id: cards
                y: header.height + Theme.gap
                width: parent.width
                height: parent.height - y
                spacing: Theme.gap
                readonly property real cardW: (width - 2 * spacing) / 3

                Card {
                    width: cards.cardW; height: parent.height
                    CardTitle { id: t1; height: 40; icon: "speed"; text: "Launch effect" }
                    Item {
                        id: flamesRow
                        y: t1.height + 12
                        width: parent.width; height: 72
                        Column {
                            anchors { left: parent.left; right: flamesSwitch.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                            Text { text: "Flames"; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.text }
                            Text { width: parent.width; text: "Fire, glow and shake on a hard pull"; wrapMode: Text.WordWrap; font.family: Theme.fontFamily; font.pixelSize: 17; color: Theme.textDim }
                        }
                        Switch {
                            id: flamesSwitch
                            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                            checked: perf.flames
                            onClicked: perf.flames = !perf.flames
                        }
                    }
                    Text {
                        id: colourLabel
                        x: 24; y: flamesRow.y + flamesRow.height + 14
                        text: "Colour"; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim
                        opacity: perf.flames ? 1 : 0.45
                    }
                    Row {
                        x: 24 - 12
                        y: colourLabel.y + colourLabel.height + 22
                        spacing: 6
                        opacity: perf.flames ? 1 : 0.45
                        Repeater {
                            model: ps.swatches
                            Item {
                                readonly property bool current: perf.flameColour === index
                                width: Theme.touchMin; height: 60 + 8 + 20
                                Rectangle {  // the ring around the current one: 3px of background, then 3px of text
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    y: -6; width: 72; height: 72; radius: 36
                                    color: "transparent"; border.width: 3; border.color: Theme.text
                                    visible: current
                                }
                                Rectangle {
                                    id: dot
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: 60; height: 60; radius: 30
                                    border.color: Theme.hairlineStrong; border.width: 1
                                    gradient: Gradient {
                                        GradientStop { position: 0.0; color: modelData[1] }
                                        GradientStop { position: 0.45; color: modelData[2] }
                                        GradientStop { position: 1.0; color: modelData[3] }
                                    }
                                }
                                Text {
                                    anchors { horizontalCenter: parent.horizontalCenter; top: dot.bottom; topMargin: 8 }
                                    text: modelData[0]
                                    font.family: Theme.fontFamily; font.pixelSize: 15; font.weight: Font.DemiBold
                                    font.letterSpacing: 2; font.capitalization: Font.AllUppercase
                                    color: current ? Theme.text : Theme.textDim
                                }
                                MouseArea { anchors.centerIn: parent; width: Theme.touchMin; height: 100; enabled: perf.flames; onClicked: perf.flameColour = index }
                            }
                        }
                    }
                }

                Card {
                    width: cards.cardW; height: parent.height
                    CardTitle { id: t2; height: 40; icon: "speed"; text: "G-meter" }
                    Text {
                        id: displayLabel
                        y: t2.height + 34
                        text: "Display"; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.text
                    }
                    Segmented {
                        id: meterSeg
                        y: displayLabel.y + displayLabel.height + 22
                        width: parent.width
                        model: ["Auto", "Circle", "Slider"]
                        current: perf.meter
                        onPicked: perf.meter = index
                    }
                    Text {
                        y: meterSeg.y + meterSeg.height + 22
                        width: parent.width; wrapMode: Text.WordWrap
                        text: ps.meterNotes[perf.meter]
                        font.family: Theme.fontFamily; font.pixelSize: 18; color: Theme.textDim
                    }
                }

                Card {
                    width: cards.cardW; height: parent.height
                    CardTitle { id: t3; height: 40; icon: "reset"; text: "Reset" }
                    Column {
                        y: t3.height + 12
                        width: parent.width
                        Repeater {
                            model: [
                                { key: "calibration", title: "Flame calibration", detail: "Recalibrate your car's maximum acceleration" },
                                { key: "times", title: "Times and peaks", detail: "Best times, this drive's peaks" }
                            ]
                            Item {
                                width: parent.width; height: modelData.key === "calibration" ? 120 : 96
                                Rectangle { width: parent.width; height: 1; color: Theme.hairline; visible: index > 0 }
                                Column {
                                    id: rowText
                                    anchors { left: parent.left; right: btn.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                                    Text { text: modelData.title; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.text }
                                    Text { width: parent.width; text: modelData.detail; wrapMode: Text.WordWrap; font.family: Theme.fontFamily; font.pixelSize: 17; color: Theme.textDim }
                                    Item { width: 1; height: 4; visible: modelData.key === "calibration" }
                                    Text {  // opens the calibration page (design PerformanceCalibration)
                                        visible: modelData.key === "calibration"
                                        text: "Measured pulls ›"; font.family: Theme.fontFamily; font.pixelSize: 17; color: Theme.accent
                                        opacity: pullsArea.pressed ? 0.6 : 1
                                    }
                                }
                                MouseArea {
                                    id: pullsArea
                                    enabled: modelData.key === "calibration"
                                    anchors { fill: rowText; margins: -8 }
                                    onClicked: ps.page = "calibration"
                                }
                                HmiButton {
                                    id: btn
                                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                                    width: 150; height: Theme.touchMin; radius: height / 2; fill: "transparent"; fontSize: 20
                                    tint: modelData.key === "times" ? Theme.heat : Theme.text
                                    text: ps.armed === modelData.key ? "Tap again" : "Reset"
                                    onClicked: ps.tap(modelData.key, modelData.key === "calibration"
                                                      ? function() { perf.resetCalibration(); win.notify("Flame calibration reset") }
                                                      : function() { perf.resetTimes(); win.notify("Times and peaks reset") })
                                }
                            }
                        }
                    }
                }
            }
        }
        PerformanceCalibration { anchors.fill: parent; visible: ps.shownPage === "calibration"; onBack: ps.page = "" }
    }
}
