// The VolumeDisplay's drawer (design system "VolumeDisplay"): media, navigation and call volume, each with a round +
// above and − below its value and bar. Out of the volume panel over the centre area, 720px wide. A step goes to the
// car (carVolume.step); the value moves when the car confirms it. Closes after 8 s without a touch.
// Large motion: in 220 ms (fade, sliding 24px right), out with a 120 ms fade; 50 fps while it runs.
import QtQuick 2.5
import QtGraphicalEffects 1.0
import ".."

Item {
    id: d
    property var volume  // carVolume
    signal closed()

    function open() { volume.refresh(); visible = true; hideAnim.stop(); showAnim.restart(); idle.restart() }
    function close() { if (!visible) return; showAnim.stop(); hideAnim.restart(); idle.stop() }

    x: Theme.columnWidth
    y: Theme.topBarHeight
    width: 720
    height: parent.height - Theme.topBarHeight - Theme.gap
    visible: false
    opacity: 0

    Timer { id: idle; interval: 8000; onTriggered: d.close() }

    transform: Translate { id: slide }
    ParallelAnimation {
        id: showAnim
        onRunningChanged: win.motion(running)
        NumberAnimation { target: d; property: "opacity"; from: 0; to: 1; duration: 220; easing.type: Easing.OutCubic }
        NumberAnimation { target: slide; property: "x"; from: -24; to: 0; duration: 220; easing.type: Easing.OutCubic }
    }
    NumberAnimation {
        id: hideAnim
        target: d; property: "opacity"; to: 0; duration: 120; easing.type: Easing.InQuad
        onRunningChanged: { win.motion(running); if (!running && d.opacity === 0) { d.visible = false; d.closed() } }
    }
    Component.onDestruction: { if (showAnim.running) win.motion(false); if (hideAnim.running) win.motion(false) }

    RectangularGlow {
        anchors.fill: panel
        glowRadius: 20
        spread: 0.05
        color: Theme.accentGlow
        cornerRadius: panel.radius + glowRadius
    }
    Rectangle {
        id: panel
        anchors.fill: parent
        radius: Theme.radiusLg
        color: Theme.surface
        border.color: Theme.hairline
        border.width: 1
        Rectangle { x: parent.radius; width: parent.width - 2 * parent.radius; height: 1; color: Theme.hairlineStrong }
    }
    MouseArea { anchors.fill: parent; onPressed: { idle.restart(); mouse.accepted = false } }  // any touch keeps it open

    Row {
        anchors { fill: parent; topMargin: 28; bottomMargin: 28 }
        Repeater {
            model: [ { lane: "media", label: "Media", icon: "media" },
                     { lane: "navigation", label: "Navigation", icon: "navigation" },
                     { lane: "calls", label: "Calls", icon: "phone" } ]
            Item {
                id: laneItem
                readonly property int value: modelData.lane === "media" ? d.volume.media
                                           : modelData.lane === "navigation" ? d.volume.navigation : d.volume.calls
                width: d.width / 3
                height: parent.height
                Rectangle { visible: index > 0; width: 1; height: parent.height; color: Theme.hairline }  // divider
                Column {
                    id: laneHead
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 8
                    Icon { anchors.horizontalCenter: parent.horizontalCenter; name: modelData.icon }
                    Label { anchors.horizontalCenter: parent.horizontalCenter; text: modelData.label }
                }
                HmiButton {
                    id: plus
                    anchors { horizontalCenter: parent.horizontalCenter; top: laneHead.bottom; topMargin: 14 }
                    width: Theme.stepperSize; height: width; radius: width / 2
                    icon: "plus"; caption: false
                    onClicked: { idle.restart(); d.volume.step(modelData.lane, 1) }
                }
                Text {
                    id: value
                    anchors { horizontalCenter: parent.horizontalCenter; top: plus.bottom; topMargin: 14 }
                    text: laneItem.value
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontColumn
                    font.weight: Font.Light
                    color: Theme.text
                }
                Rectangle {
                    anchors { horizontalCenter: parent.horizontalCenter; top: value.bottom; topMargin: 14; bottom: minus.top; bottomMargin: 14 }
                    width: 12
                    radius: width / 2
                    color: Theme.raised
                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: parent.height * laneItem.value / d.volume.maximum
                        radius: width / 2
                        color: Theme.accent
                        Behavior on height { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
                    }
                }
                HmiButton {
                    id: minus
                    anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom }
                    width: Theme.stepperSize; height: width; radius: width / 2
                    icon: "minus"; caption: false
                    onClicked: { idle.restart(); d.volume.step(modelData.lane, -1) }
                }
            }
        }
    }
}
