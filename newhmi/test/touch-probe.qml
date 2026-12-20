// Touch areas of the side columns (touch-check.sh): opens qml/main.qml, finds every HmiButton in the two columns
// (items with touchLeft) and prints its touch rectangle in window coordinates; then whether any two overlap or one
// leaves its column.
import QtQuick 2.5
import QtQuick.Window 2.2

Window {
    width: 10; height: 10
    property var w
    function buttons(item, out) {
        if (item.touchLeft !== undefined && item.visible)
            out.push(item)
        for (var i = 0; i < item.children.length; ++i)
            buttons(item.children[i], out)
        return out
    }
    Component.onCompleted: {
        var c = Qt.createComponent(Qt.resolvedUrl("../qml/main.qml"))
        w = c.createObject(null)
        timer.start()
    }
    Timer {
        id: timer
        interval: 3000
        onTriggered: {
            var cols = [], all = buttons(w.contentItem, []), rects = []
            for (var i = 0; i < all.length; ++i) {
                var b = all[i], p = b.mapToItem(null, 0, 0)
                var r = { name: b.icon !== "" ? b.icon : b.text, x: p.x - b.touchLeft, y: p.y - b.touchTop,
                          w: b.width + b.touchLeft + b.touchRight, h: b.height + b.touchTop + b.touchBottom }
                if (p.x < 288 || p.x > 1632)  // the two side columns
                    rects.push(r)
            }
            var bad = 0
            for (i = 0; i < rects.length; ++i) {
                var a = rects[i]
                console.log("touch: " + a.name + " " + Math.round(a.x) + "," + Math.round(a.y) + " " + Math.round(a.w) + "x" + Math.round(a.h))
                var colX = a.x < 960 ? 16 : 1920 - 16 - 256
                if (a.x < colX - 0.5 || a.x + a.w > colX + 256.5 || a.y < 72 - 0.5 || a.y + a.h > 704.5) {
                    console.log("touch: " + a.name + " leaves its column"); bad++
                }
                for (var j = i + 1; j < rects.length; ++j) {
                    var o = rects[j]
                    if (a.x < o.x + o.w - 0.5 && o.x < a.x + a.w - 0.5 && a.y < o.y + o.h - 0.5 && o.y < a.y + a.h - 0.5) {
                        console.log("touch: " + a.name + " overlaps " + o.name); bad++
                    }
                }
            }
            console.log("touch: " + rects.length + " buttons, " + bad + " problems")
            Qt.quit()
        }
    }
}
