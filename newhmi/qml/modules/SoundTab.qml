// Settings, Sound tab (design: SoundScreen; src/media/SoundSettings as `sound`): the equalizer of the source that
// plays (or of every source), loudness, own presets; balance and fader, sound distribution, speed volume. Controls
// show the car's values; a change goes to the car and moves the control when the car confirms it.
import QtQuick 2.5
import ".."
import "../components"

Item {
    id: tab
    // the car's current values each time the tab shows (the screen itself is prepared once at start)
    onVisibleChanged: if (visible && win.warming !== "Settings") sound.refresh()
    Component.onCompleted: if (visible && win.warming !== "Settings") sound.refresh()
    readonly property var names: ({ 1: "Radio", 35: "CarPlay", 39: "Android Auto", 48: "USB", 50: "Bluetooth" })
    function signed(v, neg, pos) { return v === 0 ? "0" : v < 0 ? (-v) + " " + neg : v + " " + pos }
    function bands(p) {
        var s = function(v) { v = parseInt(v); return v > 0 ? "+" + v : v < 0 ? "−" + (-v) : "0" }
        return s(p[0]) + " " + s(p[1]) + " " + s(p[2])
    }

    Row {
        anchors.fill: parent
        spacing: Theme.gap

        // equalizer
        Card {
            width: 832
            height: parent.height
            Item {
                id: eqHead
                width: parent.width; height: 40
                CardTitle {
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "equalizer"
                    text: "Equalizer"
                }
                Text {
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    textFormat: Text.StyledText
                    text: "for <font color='" + Theme.text + "'>" + (sound.allSources ? "every source" : tab.names[sound.source] || "this source") + "</font>"
                    font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim
                }
            }
            Segmented {
                id: ambiance
                y: eqHead.height + 18
                width: parent.width
                model: ["User", "Classical", "Jazz", "Pop/Rock", "Techno", "Vocal", "None"]
                fontSize: 15
                current: sound.ambiance
                onPicked: sound.setSource(16, index)
            }
            Row {
                y: ambiance.y + ambiance.height + 22
                width: parent.width
                height: parent.height - y
                spacing: 8
                BandSlider { height: parent.height; label: "Bass"; value: sound.bass; onMoved: sound.setSource(13, v) }
                BandSlider { height: parent.height; label: "Middle"; value: sound.middle; onMoved: sound.setSource(14, v) }
                BandSlider { height: parent.height; label: "Treble"; value: sound.treble; onMoved: sound.setSource(15, v) }
                Item { width: 16; height: 1 }
                Rectangle { width: 1; height: parent.height; color: Theme.hairline }
                Column {
                    width: parent.width - 3 * 112 - 16 - 1 - 5 * parent.spacing - 16
                    x: 16
                    spacing: 12
                    OptionRow { width: parent.width; title: "Loudness"; detail: "Fuller bass at low volume"; checked: sound.loudness
                                onClicked: sound.setSource(20, sound.loudness ? 0 : 1) }
                    OptionRow { width: parent.width; title: "All sources"; detail: "Radio, USB and phones"; checked: sound.allSources
                                onClicked: sound.setAllSources(!sound.allSources) }
                    Row {
                        x: 16
                        width: parent.width - 16
                        spacing: 10
                        Repeater {
                            model: sound.presets
                            Rectangle {
                                readonly property bool saved: modelData !== null && modelData !== undefined && modelData.length === 4
                                readonly property bool on: sound.activePreset === index
                                width: (parent.width - 2 * parent.spacing) / 3
                                height: Theme.touchMin
                                radius: Theme.radiusMd
                                color: hold.pressed ? Theme.accentGlow : saved ? Theme.raised : "transparent"
                                border.width: 1
                                border.color: on ? Theme.accent : saved ? "transparent" : Theme.hairlineStrong
                                Column {
                                    anchors.centerIn: parent
                                    spacing: 4
                                    Text { anchors.horizontalCenter: parent.horizontalCenter; text: "Preset " + (index + 1)
                                           font.family: Theme.fontFamily; font.pixelSize: 22; color: on ? Theme.accent : saved ? Theme.text : Theme.textDim }
                                    Text { anchors.horizontalCenter: parent.horizontalCenter; text: saved ? tab.bands(modelData) : "Hold to save"
                                           font.family: Theme.fontFamily; font.pixelSize: 16; color: Theme.textDim }
                                }
                                MouseArea {
                                    id: hold
                                    anchors.fill: parent
                                    onClicked: if (saved) sound.loadPreset(index)
                                    onPressAndHold: { sound.savePreset(index); win.notify("Saved as preset " + (index + 1)) }
                                }
                            }
                        }
                    }
                }
            }
        }

        // where the sound sits
        Card {
            width: parent.width - 832 - Theme.gap
            height: parent.height
            CardTitle {
                id: balHead
                height: 40
                icon: "balance"
                text: "Balance"
            }
            Rectangle {
                id: pad
                y: balHead.height + 18
                width: 236; height: 236
                radius: Theme.radiusMd
                color: Theme.raised
                clip: true
                property int bx: sound.balance
                property int fy: sound.fader
                property int sentX: 0
                property int sentY: 0
                readonly property int showX: padArea.pressed ? bx : sound.balance
                readonly property int showY: padArea.pressed ? fy : sound.fader
                Rectangle { width: parent.width; height: 1; y: parent.height / 2; color: Theme.hairlineStrong }
                Rectangle { height: parent.height; width: 1; x: parent.width / 2; color: Theme.hairlineStrong }
                Repeater {
                    model: [[52, 46], [138, 46], [52, 136], [138, 136]]
                    Rectangle { x: modelData[0]; y: modelData[1]; width: 46; height: 54; radius: 12; color: "transparent"; border.width: 2; border.color: Theme.hairlineStrong }
                }
                Text { y: 8; anchors.horizontalCenter: parent.horizontalCenter; text: "FRONT"; font.family: Theme.fontFamily; font.pixelSize: 14; font.weight: Font.DemiBold; font.letterSpacing: 2; color: Theme.textDim }
                Text { anchors { bottom: parent.bottom; bottomMargin: 8; horizontalCenter: parent.horizontalCenter } text: "REAR"; font.family: Theme.fontFamily; font.pixelSize: 14; font.weight: Font.DemiBold; font.letterSpacing: 2; color: Theme.textDim }
                // shortcut: + is right / front here; which side the car calls -7 is a car test (notes/equalizer.md)
                Rectangle { width: 56; height: 56; radius: 28; color: Theme.accentGlow; x: (pad.showX + 7) / 14 * pad.width - 28; y: (7 - pad.showY) / 14 * pad.height - 28 }
                Rectangle { width: 36; height: 36; radius: 18; color: Theme.accent; x: (pad.showX + 7) / 14 * pad.width - 18; y: (7 - pad.showY) / 14 * pad.height - 18 }
                MouseArea {
                    id: padArea
                    anchors.fill: parent
                    function pick(m) {
                        pad.bx = Math.max(-7, Math.min(7, Math.round(m.x / pad.width * 14 - 7)))
                        pad.fy = Math.max(-7, Math.min(7, Math.round(7 - m.y / pad.height * 14)))
                    }
                    function send() {
                        if (pad.bx !== pad.sentX) { pad.sentX = pad.bx; sound.setSink(11, pad.bx) }
                        if (pad.fy !== pad.sentY) { pad.sentY = pad.fy; sound.setSink(12, pad.fy) }
                    }
                    onPressed: { pad.sentX = sound.balance; pad.sentY = sound.fader; pick(mouse) }
                    onPositionChanged: pick(mouse)
                    onReleased: send()
                    Timer { interval: 250; repeat: true; running: padArea.pressed; onTriggered: padArea.send() }
                }
            }
            Column {
                anchors { left: pad.right; leftMargin: 22; right: parent.right; verticalCenter: pad.verticalCenter }
                spacing: 14
                Repeater {
                    id: balanceRows
                    // a fixed count: changed values update the rows in place instead of rebuilding them
                    readonly property var rows: [["Left · right", tab.signed(pad.showX, "left", "right")], ["Front · rear", tab.signed(pad.showY, "rear", "front")]]
                    model: 2
                    Column {
                        Text { text: balanceRows.rows[index][0]; font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold; font.letterSpacing: 2.5; font.capitalization: Font.AllUppercase; color: Theme.textDim }
                        Text { text: balanceRows.rows[index][1]; font.family: Theme.fontFamily; font.pixelSize: 34; font.weight: Font.Light; color: Theme.text }
                    }
                }
                HmiButton {
                    width: parent.width; height: 64; radius: 32; flat: true
                    icon: "balance"; iconSize: 22; text: "Centre"; fontSize: 20
                    onClicked: { sound.setSink(11, 0); sound.setSink(12, 0) }
                }
            }
            Segmented {
                id: dist
                anchors { top: pad.bottom; topMargin: 18 }
                width: parent.width
                height: 68
                fontSize: 16
                model: ["All seats", "Driver"]
                current: sound.distribution === 2 ? 1 : 0
                onPicked: sound.setSink(17, index + 1)
            }
            Item {
                anchors { top: dist.bottom; topMargin: 8; left: parent.left; right: parent.right; bottom: parent.bottom }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    Text { text: "Speed volume"; font.family: Theme.fontFamily; font.pixelSize: Theme.fontControl; color: Theme.text }
                }
                Row {
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    spacing: 14
                    HmiButton { width: 64; height: 64; radius: 32; icon: "minus"; iconSize: 22; onClicked: if (sound.speedVolume > 0) sound.setSystem(33, sound.speedVolume - 1) }
                    Text { width: 64; horizontalAlignment: Text.AlignHCenter; anchors.verticalCenter: parent.verticalCenter
                           text: sound.speedVolume === 0 ? "Off" : sound.speedVolume
                           font.family: Theme.fontFamily; font.pixelSize: 30; font.weight: Font.Light; color: sound.speedVolume === 0 ? Theme.textDim : Theme.text }
                    HmiButton { width: 64; height: 64; radius: 32; icon: "plus"; iconSize: 22; onClicked: if (sound.speedVolume < 4) sound.setSystem(33, sound.speedVolume + 1) }
                }
            }
        }
    }
}
