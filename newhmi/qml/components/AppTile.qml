// Home screen app tile: icon top left, name and one status line bottom left.
import QtQuick 2.5
import ".."

Rectangle {
    id: t
    property string name
    property string icon
    property string status
    property bool implemented: true
    signal clicked()

    color: Theme.surface
    radius: Theme.radiusLg
    border.color: Theme.hairline
    border.width: 1
    opacity: mouse.pressed ? 0.7 : 1
    Behavior on opacity { enabled: !mouse.pressed; NumberAnimation { duration: 120 } }  // the return fades

    Item {
        anchors.fill: parent
        anchors.margins: Theme.gutter
        opacity: t.implemented ? 1 : 0.4
        Icon { name: t.icon; size: 40; color: Theme.accent }
        Column {
            anchors.bottom: parent.bottom
            width: parent.width
            spacing: 6
            Text { text: t.name; font.family: Theme.fontFamily; font.pixelSize: Theme.fontTitle; color: Theme.text }
            Text {
                text: t.status
                width: parent.width
                elide: Text.ElideRight
                font.family: Theme.fontFamily
                font.pixelSize: 22
                color: Theme.textDim
            }
        }
    }
    NotImplemented {
        visible: !t.implemented
        anchors { right: parent.right; top: parent.top; margins: Theme.gutter }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        onClicked: t.implemented ? t.clicked() : win.notImplemented(t.name)
    }
}
