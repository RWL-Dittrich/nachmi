// bench.qml - Qt Quick GPU benchmark for the unit (Qt 5.5 / QtQuick 2.5).
// Runs each scene for SECONDS, counts swapped frames, logs one RESULT line per scene, then quits.
import QtQuick 2.5
import QtQuick.Window 2.2

Window {
    id: win
    visible: true
    visibility: Window.FullScreen
    color: "#101418"
    title: "nachmi"

    property int seconds: 5
    property var scenes: [listScene, rectScene, layerScene]
    property var names: ["list", "rects", "layers"]
    property int idx: -1
    property int frames: 0
    property double last: 0
    property double worst: 0
    property double started: 0

    onFrameSwapped: {
        var now = Date.now()
        if (last > 0 && now - last > worst)
            worst = now - last
        last = now
        frames++
    }

    function next() {
        if (idx >= 0) {
            var ms = Date.now() - started
            console.log("RESULT " + names[idx] + " frames=" + frames + " ms=" + ms
                        + " fps=" + (frames * 1000 / ms).toFixed(1) + " worst_frame_ms=" + worst)
        }
        idx++
        if (idx >= scenes.length) {
            console.log("BENCH_DONE")
            Qt.quit()
            return
        }
        frames = 0; worst = 0; last = 0; started = Date.now()
        loader.sourceComponent = scenes[idx]
    }

    onIdxChanged: if (idx === 0) console.log("SCREEN " + Screen.width + "x" + Screen.height + " window " + width + "x" + height)

    Loader { id: loader; anchors.fill: parent }

    Text {
        anchors { right: parent.right; top: parent.top; margins: 8 }
        color: "white"; font.pixelSize: 20
        text: idx >= 0 && idx < names.length ? names[idx] : ""
    }

    // Takeover check: a banner that is easy to spot on the panel and in the framebuffer dump,
    // and every touch is logged and drawn to confirm input reaches this window.
    Rectangle {
        anchors { left: parent.left; top: parent.top; margins: 8 }
        width: 520; height: 56; color: "#f60"; z: 10
        Text { anchors.centerIn: parent; color: "black"; font.pixelSize: 28; text: "nachmi test - tap the screen" }
    }
    MouseArea {
        anchors.fill: parent; z: 10
        onPressed: {
            console.log("TOUCH " + Math.round(mouse.x) + "," + Math.round(mouse.y))
            dot.x = mouse.x - dot.width / 2; dot.y = mouse.y - dot.height / 2; dot.visible = true
        }
    }
    Rectangle { id: dot; visible: false; width: 60; height: 60; radius: 30; color: "#f60"; z: 11 }

    // Starts after a short warm-up so the first frames are not counted.
    Timer { interval: 1000; running: true; onTriggered: { next(); sceneTimer.start() } }
    Timer { id: sceneTimer; interval: seconds * 1000; repeat: true; onTriggered: next() }

    // 1. Scrolling list: the typical HMI case (text + rectangles, constant motion).
    Component {
        id: listScene
        ListView {
            id: lv
            model: 300
            delegate: Rectangle {
                width: lv.width; height: 64
                color: index % 2 ? "#1c2430" : "#18202a"
                Text { x: 24; y: 8; color: "white"; font.pixelSize: 24; text: "Track " + index }
                Text { x: 24; y: 38; color: "#8aa"; font.pixelSize: 16; text: "Artist " + (index * 7 % 31) }
            }
            NumberAnimation on contentY { from: 0; to: 64 * 300 - lv.height; duration: 6000; loops: Animation.Infinite }
        }
    }

    // 2. Many semi-transparent rotating rectangles: fill rate / overdraw.
    Component {
        id: rectScene
        Item {
            Repeater {
                model: 200
                Rectangle {
                    x: (index * 97) % (win.width - 80); y: (index * 53) % (win.height - 80)
                    width: 80; height: 80; radius: 8; opacity: 0.6
                    color: Qt.hsla(index / 200, 0.7, 0.5, 1)
                    NumberAnimation on rotation { from: 0; to: 360; duration: 2000 + index * 10; loops: Animation.Infinite }
                }
            }
        }
    }

    // 3. Offscreen layers (layer.enabled): cost of FBO-backed effects.
    Component {
        id: layerScene
        Grid {
            columns: 6; spacing: 8; anchors.centerIn: parent
            Repeater {
                model: 24
                Rectangle {
                    width: 120; height: 120; radius: 16; color: "#2a6"
                    layer.enabled: true
                    Text { anchors.centerIn: parent; color: "white"; font.pixelSize: 28; text: index }
                    SequentialAnimation on scale {
                        loops: Animation.Infinite
                        NumberAnimation { to: 0.8; duration: 500 }
                        NumberAnimation { to: 1.0; duration: 500 }
                    }
                }
            }
        }
    }
}
