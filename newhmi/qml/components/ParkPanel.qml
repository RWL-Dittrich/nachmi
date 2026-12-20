// Park sensors while the car asks for them and the camera is off (driving forward slowly towards something; the
// vendor's ODS popup): a panel the size and glass of the left column, laid over it like VolumeDisplay (that part stays
// ours during Android Auto and CarPlay), with the car from above and its front and rear zones (ParkZones).
// `shown` from camera.parkDemand (signal 381). In with a 180 ms fade, out with 120 ms. Taps pass through to nothing.
import QtQuick 2.5
import ".."

Item {
    id: p
    property bool shown: false
    y: Theme.topBarHeight
    width: Theme.columnWidth - 2 * Theme.gap
    height: parent.height - Theme.topBarHeight - Theme.gap
    opacity: shown ? 1 : 0
    visible: opacity > 0
    Behavior on opacity {
        NumberAnimation { duration: p.shown ? 180 : 120; easing.type: p.shown ? Easing.OutCubic : Easing.InCubic }
    }
    MouseArea { anchors.fill: parent }  // the column under it takes no taps meanwhile
    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusLg
        border.color: Theme.hairline
        gradient: Gradient {
            GradientStop { position: 0; color: Theme.panelEdge }
            GradientStop { position: 0.45; color: Theme.panel }
            GradientStop { position: 1; color: Theme.surface }
        }
        Rectangle { x: parent.radius; width: parent.width - 2 * parent.radius; height: 1; color: Theme.hairlineStrong }
    }
    Text {
        id: label
        anchors { top: parent.top; topMargin: 24; horizontalCenter: parent.horizontalCenter }
        text: camera.trailer ? "Trailer" : "Park sensors"
        font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold
        font.letterSpacing: 2.5; font.capitalization: Font.AllUppercase; color: Theme.textDim
    }
    ParkZones {
        anchors { left: parent.left; right: parent.right; top: label.bottom; bottom: parent.bottom; margins: 8 }
        carWidth: 110
    }
}
