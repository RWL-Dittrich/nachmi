// Centre-area card: surface, large radius, 1px hairline outline. Children go in a gutter-padded area.
import QtQuick 2.5
import ".."

Rectangle {
    default property alias content: inner.data
    color: Theme.surface
    radius: Theme.radiusLg
    border.color: Theme.hairline
    border.width: 1
    Item {
        id: inner
        anchors.fill: parent
        anchors.margins: Theme.gutter
    }
}
