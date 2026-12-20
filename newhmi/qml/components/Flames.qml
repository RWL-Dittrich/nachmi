// Flames hanging from the top of a side column and streaming down, for a full-throttle pull on Performance (design
// PerformanceScreen, Launch; owner, 2026-11-05). `level` 0..1: how hard the pull is (eased here); 0 draws nothing.
// Drawn over the column (`column`, a sibling SideColumn) and its controls, over FlameGlow.
// One fragment shader (value noise, three octaves, scrolling down) so it costs no images and no CPU per frame.
// Drawn at half resolution into a layer and scaled up (a quarter of the fragments; owner, 2026-11-06: low frame rate
// with the effects on). The noise comes from noise.png (64 x 64 random grey, Python random.seed(7)) instead of a hash:
// on the car (gpuprobe 2026-11-06) the hashed version took ~17 ms of GPU per frame, the GPU 92-95 % busy.
import QtQuick 2.5

ShaderEffect {
    id: fx
    property Item column
    x: column ? column.x + 1 : 0
    y: column ? column.y + 1 : 0
    width: column ? column.width - 2 : 0
    height: column ? column.height - 2 : 0
    property real level: 0
    Behavior on level { NumberAnimation { duration: 250; easing.type: Easing.OutCubic } }
    visible: level > 0.01
    layer.enabled: visible
    layer.textureSize: Qt.size(Math.ceil(width / 2), Math.ceil(height / 2))
    layer.smooth: true
    property real rate: 1  // how fast they stream (main.qml: faster with the car's speed)
    // the colour (design PerformanceSettings): 0 fire, 1 red, 2 blue, 3 green. Each channel is min(1, k * h^p) of the
    // heat h, so a ramp runs from dark tips to a near-white core; glow is FlameGlow's light
    property int colour: 0
    readonly property var ramps: [
        { k: Qt.vector3d(2.0, 0.9, 0.6), p: Qt.vector3d(1.0, 1.6, 4.0), glow: Qt.vector3d(1.0, 0.45, 0.1) },
        { k: Qt.vector3d(2.0, 0.45, 0.4), p: Qt.vector3d(1.0, 2.4, 3.0), glow: Qt.vector3d(1.0, 0.15, 0.08) },
        { k: Qt.vector3d(0.6, 1.0, 2.0), p: Qt.vector3d(3.0, 1.6, 1.0), glow: Qt.vector3d(0.15, 0.45, 1.0) },
        { k: Qt.vector3d(0.9, 2.0, 0.5), p: Qt.vector3d(2.2, 1.0, 3.0), glow: Qt.vector3d(0.25, 1.0, 0.3) }]
    readonly property vector3d rampK: ramps[colour].k
    readonly property vector3d rampP: ramps[colour].p
    readonly property vector3d glow: ramps[colour].glow
    // the flame clock advances by rate, so a new rate changes the pace without a jump
    property real time: 0
    property real clock: 0
    property real last: 0
    NumberAnimation on clock { from: 0; to: 1000; duration: 1000000; loops: Animation.Infinite; running: fx.visible }
    onClockChanged: { var d = clock - last; last = clock; if (d > 0 && d < 0.5) time = (time + d * rate) % 1000 }
    onVisibleChanged: if (!visible) time = 0
    // the glow's flicker (FlameGlow), from the flame clock: faster when the flames run faster
    readonly property real flicker: 0.8 + 0.1 * Math.sin(time * 7.3) + 0.1 * Math.sin(time * 13.1 + 1.0)
    readonly property real aspect: height / Math.max(1, width)
    // the noise texture: through a ShaderEffectSource for Repeat (and so it is never in an atlas); rendered once
    property variant noiseTex: ShaderEffectSource {
        sourceItem: Image { source: "noise.png"; smooth: true }
        wrapMode: ShaderEffectSource.Repeat
        live: false; hideSource: true; smooth: true; visible: false
    }

    fragmentShader: "
        #ifdef GL_ES
        precision highp float;
        #endif
        varying vec2 qt_TexCoord0;
        uniform float qt_Opacity;
        uniform float time;
        uniform float level;
        uniform float aspect;
        uniform vec3 rampK;
        uniform vec3 rampP;
        uniform sampler2D noiseTex;
        float noise(vec2 p) {  // value noise: one texel per lattice point, the hardware's bilinear filter does the mix;
            vec2 i = floor(p), f = fract(p);  // smoothstepping the position inside the cell keeps it as smooth as before
            f = f * f * (3.0 - 2.0 * f);
            return texture2D(noiseTex, (i + f + 0.5) / 64.0).r;
        }
        float turb(vec2 p) {  // four octaves of |noise| (ridges: the dark seams between tongues); finer ones scroll faster
            float v = 0.0, w = 0.5;
            for (int i = 0; i < 4; ++i) { v += w * abs(2.0 * noise(p) - 1.0); p = p * 2.03 + vec2(1.7, 9.2); w *= 0.5; }
            return v;
        }
        void main() {
            vec2 uv = qt_TexCoord0;
            vec2 q = vec2(uv.x * 4.0, uv.y * aspect * 1.4);
            q.x += (noise(q * vec2(1.5, 0.8) - vec2(0.0, time * 3.0)) - 0.5) * 0.7;  // sideways churn
            float n = turb(q * vec2(1.0, 0.6) - vec2(0.0, time * 2.5));  // minus time on y: moves down
            // tongues of different, flickering length across the column
            float reach = (0.3 + 0.55 * level) * (0.65 + 0.7 * noise(vec2(uv.x * 4.0, time * 3.0)));
            float g = 1.0 - uv.y / reach;
            float edge = smoothstep(0.0, 0.1, min(uv.x, 1.0 - uv.x)) * smoothstep(0.0, 0.04, uv.y);
            float h = clamp(g * 1.25 - n * 1.3, 0.0, 1.0) * edge;
            // by heat, as a fire: dark at the tips, the colour, near-white at the hottest (fire: dark red, orange, yellow-white)
            vec3 c = min(vec3(1.0), rampK * pow(vec3(h), rampP));
            float a = smoothstep(0.05, 0.45, h) * (0.6 + 0.35 * level);
            gl_FragColor = vec4(c * a, a * 0.85) * qt_Opacity;  // alpha under the colour: a little glow
        }"
}
