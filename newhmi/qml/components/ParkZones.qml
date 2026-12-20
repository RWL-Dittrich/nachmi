// The car from above with its park-sensor zones (ReverseCamera: in the right column, and over the camera's top views
// as the vendor HMI does). Zones: front (index 3..5) above the car, rear (0..2)
// below; bands from the car outwards, the detected level lit (0 = nearest band). `camera` as in ReverseCamera.
import QtQuick 2.5
import ".."

Canvas {
    id: zones
    property real carWidth: 92
    property real carY: height / 2          // centre of the car
    property bool solid: false              // filled body, to stand out on the camera picture
    property bool front: true               // front zones (off where they would leave the picture)
    property bool rear: true                // rear zones
    // zone colours by closeness (PSA convention: nearest red); design tokens warn-near / warn-mid / warn-far
    readonly property var colours: ["#ff453a", "#ff9147", "#ffd60a", "#34c759"]
    property var lit: camera.zones
    property bool trailer: camera.trailer
    // painted only while shown (the camera page is built at start and hidden): a hidden repaint still costs CPU
    onLitChanged: if (visible) requestPaint()
    onTrailerChanged: if (visible) requestPaint()
    onCarYChanged: if (visible) requestPaint()
    onVisibleChanged: if (visible) requestPaint()
    onPaint: {
        var c = getContext("2d")
        c.reset()
        var k = carWidth / 92, cx = width / 2, cy = carY, carW = carWidth, carH = 196 * k
        // the car: rounded body, windscreen and rear window
        c.lineWidth = 2.5 * Math.max(1, Math.sqrt(k)); c.lineJoin = "round"  // thin on the big car too
        c.strokeStyle = solid ? "#f2f5f8" : "#8995a1"
        c.beginPath(); c.roundedRect(cx - carW / 2, cy - carH / 2, carW, carH, 30 * k, 30 * k)
        if (solid) { c.fillStyle = "rgba(13,18,24,0.85)"; c.fill() }
        c.stroke()
        c.beginPath(); c.moveTo(cx - 34 * k, cy - 40 * k); c.quadraticCurveTo(cx, cy - 58 * k, cx + 34 * k, cy - 40 * k); c.stroke()
        c.beginPath(); c.moveTo(cx - 30 * k, cy + 58 * k); c.quadraticCurveTo(cx, cy + 70 * k, cx + 30 * k, cy + 58 * k); c.stroke()
        var levels = camera.levels
        for (var i = 0; i < 6; ++i) {
            var isFront = i >= 3, side = (i % 3) - 1  // -1 left, 0 middle, 1 right
            if ((!isFront && (trailer || !rear)) || (isFront && !front)) continue
            var n = levels[i], at = lit[i]
            var oy = isFront ? cy - carH / 2 : cy + carH / 2
            var mid = isFront ? -Math.PI / 2 : Math.PI / 2
            var a0 = mid + side * 0.62 * (isFront ? 1 : -1) - 0.27, a1 = a0 + 0.54
            for (var b = 0; b < n; ++b) {
                c.beginPath()
                c.arc(cx, oy + (isFront ? 30 : -30) * k, (56 + b * 22) * k, a0, a1, false)
                c.lineWidth = 14 * k
                c.lineCap = "butt"
                c.strokeStyle = b === at ? colours[Math.min(3, Math.round(b * 3 / Math.max(1, n - 1)))]
                                         : (solid ? "rgba(0,0,0,0.35)" : "rgba(255,255,255,0.08)")
                c.stroke()
            }
        }
    }
}
