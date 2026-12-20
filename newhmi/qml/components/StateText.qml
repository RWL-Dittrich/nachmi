// A card's state line (design: SettingsScreen): text-dim, or text with a glowing accent dot when `ok`, or `warning`
// text with a warning dot when `warn` (a car warning, CarTyres).
import QtQuick 2.5
import QtGraphicalEffects 1.0
import ".."

Row {
    property alias text: t.text
    property bool ok: false
    property bool warn: false
    spacing: 10
    Item {
        width: 8; height: 8
        visible: parent.ok || parent.warn
        anchors.verticalCenter: parent.verticalCenter
        RectangularGlow { anchors.fill: dot; glowRadius: 6; color: dot.color; cornerRadius: 4 + glowRadius }
        Rectangle { id: dot; anchors.fill: parent; radius: 4; color: parent.parent.warn ? Theme.warning : Theme.accent }
    }
    Text { id: t; font.family: Theme.fontFamily; font.pixelSize: 22; color: parent.warn ? Theme.warning : parent.ok ? Theme.text : Theme.textDim }
}
