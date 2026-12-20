// On-screen keyboard for a Wi-Fi password (design: PasswordKeyboard), over the whole centre area. open() shows it
// for a network; Connect emits accepted(path, text) and closes it, Cancel closes it. The text shows in clear.
import QtQuick 2.5
import ".."

Rectangle {
    id: kb
    property string network
    property string path
    property string typed
    property bool shift: false
    property bool symbols: false
    signal accepted(string path, string text)

    function open(p, name) { path = p; network = name; typed = ""; shift = false; symbols = false; visible = true; hideAnim.stop(); showAnim.restart() }
    function close() { showAnim.stop(); hideAnim.restart() }

    // large motion (design README Motion): comes in like a screen, leaves with a short fade; 50 fps while it runs
    transform: Translate { id: rise }
    ParallelAnimation {
        id: showAnim
        onRunningChanged: win.motion(running)
        NumberAnimation { target: kb; property: "opacity"; from: 0; to: 1; duration: 220; easing.type: Easing.OutCubic }
        NumberAnimation { target: rise; property: "y"; from: 24; to: 0; duration: 220; easing.type: Easing.OutCubic }
    }
    NumberAnimation {
        id: hideAnim
        target: kb; property: "opacity"; to: 0; duration: 120; easing.type: Easing.InQuad
        onRunningChanged: { win.motion(running); if (!running && kb.opacity === 0) { kb.visible = false; kb.typed = "" } }
    }
    // destroyed mid-animation (Home tapped): give the 50 fps back
    Component.onDestruction: { if (showAnim.running) win.motion(false); if (hideAnim.running) win.motion(false) }
    function type(c) { typed += shift && !symbols ? c.toUpperCase() : c; shift = false }

    visible: false
    color: Theme.surface
    radius: Theme.radiusLg
    border.color: Theme.hairlineStrong
    border.width: 1
    MouseArea { anchors.fill: parent }  // nothing under the sheet reacts

    readonly property var letterRows: [
        "1234567890".split(""),
        "qwertyuiop".split(""),
        "asdfghjkl".split("").concat(["⌫"]),
        ["⇧"].concat("zxcvbnm-_".split(""))
    ]
    readonly property var symbolRows: [
        "1234567890".split(""),
        "!?#$%&*()=".split(""),
        "+/\\:;'\"<>".split("").concat(["⌫"]),
        ["⇧"].concat("[]{}|~^`,".split(""))
    ]

    Column {
        anchors.fill: parent
        anchors.margins: Theme.gutter
        spacing: 20

        Text { text: "Password for " + kb.network; font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold; font.letterSpacing: 2.5; font.capitalization: Font.AllUppercase; color: Theme.textDim }
        Row {
            width: parent.width
            height: Theme.touchMin
            spacing: Theme.gap
            Rectangle {
                width: parent.width - cancel.width - connectBtn.width - 2 * Theme.gap
                height: parent.height
                radius: Theme.radiusMd
                color: Theme.raised
                border.color: Theme.accent
                border.width: 1
                Row {
                    anchors { left: parent.left; leftMargin: 28; verticalCenter: parent.verticalCenter }
                    spacing: 4
                    Text { text: kb.typed; font.family: Theme.fontFamily; font.pixelSize: 32; color: Theme.text; anchors.verticalCenter: parent.verticalCenter }
                    Rectangle { width: 2; height: 40; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
                }
            }
            HmiButton { id: cancel; width: 180; height: parent.height; text: "Cancel"; radius: height / 2; onClicked: kb.close() }
            HmiButton {
                id: connectBtn
                width: 200; height: parent.height; text: "Connect"; radius: height / 2; active: kb.typed.length >= 8
                onClicked: if (kb.typed.length >= 8) { kb.accepted(kb.path, kb.typed); kb.close() }
            }
        }

        // 10 key units per row; the last row: symbols (2), ".", space (6), "@"
        Column {
            id: keys
            width: parent.width
            height: parent.height - y
            spacing: 10
            readonly property real unit: (width + 10) / 10
            readonly property real keyHeight: (height - 4 * spacing) / 5
            // fixed keys (4 rows x 10) that only change their labels: rebuilding them on every #+= took ~0.5 s
            Repeater {
                model: 4
                Row {
                    id: keyRow
                    readonly property int row: index
                    spacing: 10
                    Repeater {
                        model: 10
                        Key {
                            readonly property string ch: (kb.symbols ? kb.symbolRows : kb.letterRows)[keyRow.row][index]
                            unit: keys.unit; height: keys.keyHeight
                            label: ch === "⇧" || ch === "⌫" ? "" : kb.shift && !kb.symbols ? ch.toUpperCase() : ch
                            icon: ch === "⌫" ? "backspace" : ""
                            text2: ch === "⇧" ? "shift" : ""
                            on: ch === "⇧" && kb.shift
                            onTapped: ch === "⌫" ? kb.typed = kb.typed.slice(0, -1)
                                    : ch === "⇧" ? kb.shift = !kb.shift : kb.type(ch)
                        }
                    }
                }
            }
            Row {
                spacing: 10
                Key { unit: keys.unit; height: keys.keyHeight; units: 2; text2: kb.symbols ? "abc" : "#+="; onTapped: kb.symbols = !kb.symbols }
                Key { unit: keys.unit; height: keys.keyHeight; label: "."; onTapped: kb.type(".") }
                Key { unit: keys.unit; height: keys.keyHeight; units: 6; text2: "space"; onTapped: kb.type(" ") }
                Key { unit: keys.unit; height: keys.keyHeight; label: "@"; onTapped: kb.type("@") }
            }
        }
    }
}
