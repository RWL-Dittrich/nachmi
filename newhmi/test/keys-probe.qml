// Keys under the screen (keys-check.sh): opens qml/main.qml with wheelKeys reading a FIFO the script writes, and logs
// the screen after each key ("probe: <module> <car section>").
import QtQuick 2.5
import QtQuick.Window 2.2

Window {
    width: 10; height: 10
    property var w
    Component.onCompleted: {
        w = Qt.createComponent(Qt.resolvedUrl("../qml/main.qml")).createObject(null)
        w.moduleChanged.connect(function() { console.log("probe: " + w.module + " " + w.carSection) })
        w.carSectionChanged.connect(function() { console.log("probe: " + w.module + " " + w.carSection) })
    }
    Timer { interval: 23000; running: true; onTriggered: Qt.quit() }
}
