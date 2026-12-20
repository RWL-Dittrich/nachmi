// The flames' glow (design PerformanceScreen, Launch; owner, 2026-11-05): orange light over everything around and on
// one side column (top bar, the column with its controls, the cards), under the flames themselves (main.qml). Brightest
// at the column top where the flames are hottest, flickering with them. Not a blur of the flames (too heavy for the
// unit's GPU): a falloff from the column's rounded outline, drawn additively.
// `column` is the SideColumn, `flames` its Flames; all three share a parent. A smooth falloff: drawn at a quarter of
// the resolution into a layer (1/16 of the fragments) and scaled up; the alpha stays 0, so it still adds light.
import QtQuick 2.5

ShaderEffect {
    id: fx
    property Item column
    property Item flames
    readonly property real spread: 220  // px the light reaches past the column (faded to 0 there)
    readonly property real level: flames ? flames.level : 0
    visible: level > 0.01
    layer.enabled: visible
    layer.textureSize: Qt.size(Math.ceil(width / 4), Math.ceil(height / 4))
    layer.smooth: true
    x: column ? column.x - spread : 0
    width: column ? column.width + 2 * spread : 0
    height: parent.height
    // the column within this item, px: left, top, right, bottom
    readonly property var rect: column ? Qt.vector4d(spread, column.y, spread + column.width, column.y + column.height) : Qt.vector4d(0, 0, 0, 0)
    readonly property size size: Qt.size(width, height)
    readonly property real radius: column ? column.radius : 0
    readonly property real reach: (0.3 + 0.55 * level) * (column ? column.height : 0)  // as far down as the flames
    readonly property real flicker: flames ? flames.flicker : 1
    readonly property vector3d tint: flames ? flames.glow : Qt.vector3d(1.0, 0.45, 0.1)  // the flame colour's light

    fragmentShader: "
        #ifdef GL_ES
        precision highp float;
        #endif
        varying vec2 qt_TexCoord0;
        uniform float qt_Opacity;
        uniform vec4 rect;
        uniform vec2 size;
        uniform float level;
        uniform float reach;
        uniform float flicker;
        uniform float spread;
        uniform float radius;
        uniform vec3 tint;
        void main() {
            vec2 p = qt_TexCoord0 * size;
            // distance to the column's rounded outline (0 inside)
            vec2 c = 0.5 * (rect.xy + rect.zw), hs = 0.5 * (rect.zw - rect.xy);
            vec2 q = abs(p - c) - hs + radius;
            float dist = max(length(max(q, 0.0)) - radius, 0.0);
            // the light comes from the flames: full at the column top, gone below their reach
            float yIn = clamp(p.y, rect.y, rect.w) - rect.y;
            float source = clamp(1.0 - yIn / max(reach, 1.0), 0.0, 1.0);
            float g = 0.7 * source * exp(-dist / 90.0) * (0.4 + 0.6 * level) * flicker
                    * (1.0 - smoothstep(0.45 * spread, spread, dist));  // gone before the item edge
            gl_FragColor = vec4(tint * g, 0.0) * qt_Opacity;
        }"
}
