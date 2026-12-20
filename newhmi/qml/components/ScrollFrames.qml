// Put inside a Flickable or ListView with `view: <its id>`: 50 fps while the list scrolls (drag and flick), like a
// large animation (main.qml motion(), ADR-0002); back to the vendor rate 0.5 s after it stops (FrameRate).
import QtQuick 2.5

QtObject {
    property Item view
    // both: in Qt 5.5 a flick started by code sets flicking without moving
    readonly property bool scrolling: view !== null && (view.moving || view.flicking)
    onScrollingChanged: win.motion(scrolling)
    Component.onDestruction: if (scrolling) win.motion(false)  // a list rebuilt mid-flick must not keep 50 fps on
}
