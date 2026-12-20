// Volume for a moment after the car changes it (design system "VolumeDisplay"): a panel the size and glass of the
// left column, laid over it, with an accent-glow halo. Over the column because that part stays ours during Android
// Auto and CarPlay. show() brings it up (or keeps it up) for 2 s; a tap dismisses it. Its "more" button asks for
// the drawer (more()); while `drawerOpen` it stays. In with a 180 ms fade, out with 120 ms; the bar eases in
// 120 ms (small motion, 25 fps).
import QtQuick 2.5
import QtGraphicalEffects 1.0
import ".."

Item {
    id: v
    property int volume: 0
    property int maximum: 30
    property bool muted: false
    property string lane: "media"  // which volume: "media", "navigation" or "calls"
    property bool showing: false
    property bool drawerOpen: false
    readonly property int moreZone: 104  // as the column's top zone
    signal more()

    function show() {
        showing = true
        hideTimer.restart()
    }
    onDrawerOpenChanged: if (!drawerOpen) hideTimer.restart()

    y: Theme.topBarHeight
    width: Theme.columnWidth - 2 * Theme.gap
    height: parent.height - Theme.topBarHeight - Theme.gap
    opacity: showing ? 1 : 0
    visible: opacity > 0
    Behavior on opacity {
        NumberAnimation { duration: v.showing ? 180 : 120; easing.type: v.showing ? Easing.OutCubic : Easing.InCubic }
    }

    Timer { id: hideTimer; interval: 2000; onTriggered: if (!v.drawerOpen) v.showing = false }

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
        border.color: Theme.hairline
        border.width: 1
        gradient: Gradient {
            GradientStop { position: 0; color: Theme.panelEdge }
            GradientStop { position: 0.45; color: Theme.panel }
            GradientStop { position: 1; color: Theme.surface }
        }
        Rectangle { x: parent.radius; width: parent.width - 2 * parent.radius; height: 1; color: Theme.hairlineStrong }  // top highlight
    }

    Column {
        id: head
        anchors.horizontalCenter: parent.horizontalCenter
        y: 28
        spacing: 10
        Icon {
            anchors.horizontalCenter: parent.horizontalCenter
            name: v.muted ? "volume-mute" : v.lane == "navigation" ? "navigation" : v.lane == "calls" ? "phone" : "volume"
            color: v.muted ? Theme.textDim : Theme.accent
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: v.muted ? "Media muted" : v.lane == "navigation" ? "Navigation" : v.lane == "calls" ? "Calls" : "Media"
        }
    }
    Text {
        id: number
        anchors { horizontalCenter: parent.horizontalCenter; top: head.bottom; topMargin: 18 }
        text: v.volume
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontDisplay
        font.weight: Font.Light
        color: v.muted ? Theme.textDim : Theme.text
    }
    // 0 at the bottom, maximum at the top
    Rectangle {
        id: track
        anchors { horizontalCenter: parent.horizontalCenter; top: number.bottom; topMargin: 18; bottom: divider.top; bottomMargin: 24 }
        width: 14
        radius: width / 2
        color: Theme.raised
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: parent.height * Math.min(v.volume, v.maximum) / v.maximum
            radius: width / 2
            color: v.muted ? Theme.textDim : Theme.accent
            Behavior on height { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
        }
    }
    MouseArea { anchors.fill: parent; onClicked: if (!v.drawerOpen) v.showing = false }

    Rectangle { id: divider; y: parent.height - v.moreZone; width: parent.width; height: 1; color: Theme.hairline }
    HmiButton {
        anchors.horizontalCenter: parent.horizontalCenter
        y: divider.y + (v.moreZone - height) / 2
        width: 64; height: 64
        icon: "menu"; flat: true; caption: false
        active: v.drawerOpen
        onClicked: v.more()
    }
}
