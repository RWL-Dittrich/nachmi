// CarPlay part of aa-check.sh: stands in for main.qml's Home button and tile (projection.hide() / show()), then quits.
import QtQuick 2.5
import QtQuick.Window 2.2
Window {
    Component.onCompleted: projection.startSources()  // main.qml does this after its startup screen
    Timer { interval: 5000; running: true; onTriggered: projection.hide() }   // Home: car takes the screen
    Timer { interval: 7000; running: true; onTriggered: projection.show() }   // tile: back to CarPlay
    Timer { interval: 20000; running: true; onTriggered: Qt.quit() }  // a fallback: aa-check ends it after the unplug
}
