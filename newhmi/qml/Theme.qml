// Shared colours, sizes and type for all modules: the tokens of the "nachmi HMI" design system
// (https://claude.ai/artifact/2oESqmXYVJQqjfRwPUzuE7). The design system leads; keep these in step with it.
// Qt 5.5 / QtQuick 2.5: no Qt 6 syntax. Translucent colours are #AARRGGBB.
pragma Singleton
import QtQuick 2.5

QtObject {
    readonly property color background: "#000000"
    readonly property color panel: "#08131f"
    readonly property color panelEdge: "#0e2a45"
    readonly property color surface: "#0d1218"
    readonly property color raised: "#161e27"
    readonly property color pending: "#2e3a48"  // a control moved by a tap, until the car confirms it (then accent)
    readonly property color hairline: "#12ffffff"
    readonly property color hairlineStrong: "#24ffffff"
    readonly property color accent: "#2a9dff"
    readonly property color accentGlow: "#472a9dff"
    readonly property color onAccent: background
    readonly property color text: "#f2f5f8"
    readonly property color textDim: "#8995a1"
    readonly property color heat: "#ff9147"
    readonly property color heatGlow: "#80ff9147"
    readonly property color warning: heat  // car warnings only (a low or flat tyre): the same orange as heat
    readonly property color warningGlow: heatGlow

    // The firmware ships "Peugeot" in Light, Regular and Bold (/usr/lib/fonts). Light stands in for the
    // designs' weight 200.
    readonly property string fontFamily: "Peugeot"
    readonly property int fontHero: 200
    readonly property int fontDisplay: 120
    readonly property int fontColumn: 72
    readonly property int fontClock: 40
    readonly property int fontTitle: 28
    readonly property int fontControl: 24
    readonly property int fontLabel: 18
    readonly property int fontCaption: 12

    readonly property int topBarHeight: 72
    readonly property int columnWidth: 288
    readonly property int gap: 16
    readonly property int gutter: 32
    readonly property int touchMin: 84
    readonly property int stepperSize: 104

    readonly property int radiusMd: 20
    readonly property int radiusLg: 28
}
