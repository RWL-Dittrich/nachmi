// A line icon from qml/icons/ (white SVG strokes), tinted to `color` by main.cpp's `image://icon` provider
// (src/shell/IconProvider.h): one plain Image, no shader layer. A preview without our binary shows it untinted.
import QtQuick 2.5
import ".."

Image {
    property string name
    property color color: Theme.text
    property int size: 36
    width: size
    height: size
    sourceSize: Qt.size(size, size)
    source: name === "" ? ""
            : typeof carData === "undefined" ? Qt.resolvedUrl("../icons/" + name + ".svg")
            : "image://icon/" + name + "/" + hex(color)
    // aarrggbb when not opaque: String(color) drops the alpha, so a faint icon (hairlineStrong) drew near-white
    function hex(c) {
        function h(v) { var s = Math.round(v * 255).toString(16); return s.length < 2 ? "0" + s : s }
        return (c.a < 1 ? h(c.a) : "") + h(c.r) + h(c.g) + h(c.b)
    }
}
