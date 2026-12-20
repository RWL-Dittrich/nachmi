// The reverse camera page (design: ReverseCamera; src/car/ReverseCamera as `camera`). The picture itself is parkaid's
// surface under our transparent window, scaled by ReverseCamera::placement() to fill the screen left of our column
// (full height, so no top bar); this page only draws over it: the right column (title, Close, park-sensor zones, the
// reminder to look around), the ground memory over parkaid's hatched areas (CameraFill) and the view choice (VisioPark).
// Nothing here is opaque over the picture.
import QtQuick 2.5
import Nachmi 1.0
import ".."

Item {
    id: page

    MouseArea { anchors.fill: parent }  // the picture takes no taps

    // The main view looks from above only in parkaid's zoom view (3; car 2026-11-01: auto mode switches 2 standard rear
    // <-> 3 zoom, photos of both); standard rear and 180° are perspective pictures: no memory and no car there.
    readonly property bool topDown: camera.view === 3

    // what the camera saw, over parkaid's hatch round the car: main view (0, top-down only) and side view (1). Over
    // them our line drawing of the car from above where the vendor HMI puts its car picture (drive_1821 over the zoomed
    // view, drive_1218 + zones over the side view; owner's photo 2026-11-01): main view car 0.54 of the view wide, rear
    // bumper 0.043 of the width above the hatch edge, only its rear half in the picture; side view car 0.40 wide, rear
    // 0.024 above the edge, with the zones.
    Repeater {
        model: 2
        CameraFill {
            id: fill
            view: index
            active: page.visible && (index === 1 || page.topDown)
            visible: index === 1 || page.topDown
            Connections { target: camera; onViewChanged: fill.reset() }
            ParkZones {
                readonly property real rearGap: (index === 0 ? 0.043 : 0.024) * parent.width
                opacity: 0.8
                width: parent.width; height: parent.edge + 200
                carWidth: (index === 0 ? 0.54 : 0.40) * parent.width
                carY: parent.edge - rearGap - 196 * carWidth / 92 / 2
                solid: true; front: false; rear: index === 1
            }
        }
    }

    // the column: title, Close, park sensors (the car from above, three zones in front and three behind), reminder
    Rectangle {
        id: sensors
        x: parent.width - Theme.columnWidth + Theme.gap
        y: Theme.gap
        width: Theme.columnWidth - 2 * Theme.gap
        height: parent.height - 2 * Theme.gap
        radius: Theme.radiusLg
        color: Qt.rgba(0.05, 0.07, 0.09, 0.85)
        border.color: Theme.hairline
        Text {
            id: title
            anchors { top: parent.top; topMargin: 24; horizontalCenter: parent.horizontalCenter }
            text: "Rear camera"
            font.family: Theme.fontFamily; font.pixelSize: 22; font.weight: Font.DemiBold; font.letterSpacing: 3.5
            font.capitalization: Font.AllUppercase; color: Theme.accent
        }
        HmiButton {
            id: closeButton
            anchors { top: title.bottom; topMargin: 16; horizontalCenter: parent.horizontalCenter }
            width: parent.width - 2 * Theme.gap; height: Theme.touchMin; radius: Theme.touchMin / 2
            icon: "close"; iconSize: 24; text: "Close"; fontSize: 22
            onClicked: camera.close()
        }
        Text {
            id: sensorLabel
            anchors { top: closeButton.bottom; topMargin: 28; horizontalCenter: parent.horizontalCenter }
            text: camera.trailer ? "Trailer" : "Park sensors"
            font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold
            font.letterSpacing: 2.5; font.capitalization: Font.AllUppercase; color: Theme.textDim
        }
        ParkZones {
            anchors { left: parent.left; right: parent.right; top: sensorLabel.bottom; bottom: reminder.top; margins: 8 }
        }
        Text {  // the vendor's legal line, kept short
            id: reminder
            anchors { bottom: parent.bottom; bottomMargin: 24; left: parent.left; right: parent.right; leftMargin: Theme.gap; rightMargin: Theme.gap }
            horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
            text: "Check the surroundings"; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.text
        }
    }

    // view choice on VisioPark cars (parkaid's views): Auto · Rear · 180° · Zoom
    Segmented {
        visible: camera.visioPark
        anchors { left: parent.left; leftMargin: Theme.gap; bottom: parent.bottom; bottomMargin: Theme.gap }
        width: 520
        model: ["Auto", "Rear", "180°", "Zoom"]
        readonly property var values: [1, 2, 4, 3]
        current: camera.view === 1 ? 0 : camera.view === 2 ? 1 : camera.view === 4 ? 2 : camera.view === 3 ? 3 : -1
        onPicked: camera.setView(values[index])
    }
}
