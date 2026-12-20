// Side column panel: the vendor's blue glass, toned down (panelEdge -> panel -> surface), with a divider under the
// 104px top zone. Children place themselves under it. No bottom zone: the seat-heating dots were removed (owner,
// 2026-11-01: seat heating is a physical key the car takes only from its own panel).
import QtQuick 2.5
import ".."

Rectangle {
    readonly property int topZone: 104
    y: Theme.topBarHeight
    width: Theme.columnWidth - 2 * Theme.gap
    height: parent.height - Theme.topBarHeight - Theme.gap
    radius: Theme.radiusLg
    border.color: Theme.hairline
    border.width: 1
    gradient: Gradient {
        GradientStop { position: 0; color: Theme.panelEdge }
        GradientStop { position: 0.45; color: Theme.panel }
        GradientStop { position: 1; color: Theme.surface }
    }
    Rectangle { y: parent.topZone; width: parent.width; height: 1; color: Theme.hairline }
}
