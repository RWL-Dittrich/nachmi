// A tile of the settings hubs (design: CarSettings / SystemSettings "Hub"): 44px icon in accent top left, the count
// top right (label style), name in title size and one status line (styled: the key part in text) at the bottom,
// a right chevron (<w>: a car warning, in warning). `dim`: the category has nothing here (40 %).
import QtQuick 2.5
import ".."

Rectangle {
    id: t
    property string name
    property string icon
    property string status
    property string count
    property bool dim: false
    signal clicked()
    color: Theme.surface
    radius: Theme.radiusLg
    border.color: Theme.hairline; border.width: 1
    opacity: mouse.pressed ? 0.7 : 1
    Behavior on opacity { enabled: !mouse.pressed; NumberAnimation { duration: 120 } }

    Item {
        anchors { fill: parent; leftMargin: Theme.gutter; rightMargin: Theme.gutter; topMargin: 28; bottomMargin: 28 }
        Icon { name: t.icon; size: 44; color: Theme.accent; opacity: t.dim ? 0.4 : 1 }
        Text { anchors.right: parent.right; text: t.count; font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold
               font.letterSpacing: 2.5; font.capitalization: Font.AllUppercase; color: Theme.textDim }
        Column {
            anchors { left: parent.left; right: chev.left; rightMargin: 12; bottom: parent.bottom }
            spacing: 6
            Text { width: parent.width; text: t.name; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight; font.family: Theme.fontFamily; font.pixelSize: Theme.fontTitle
                   color: Theme.text; opacity: t.dim ? 0.4 : 1 }
            Text { width: parent.width; text: t.status.replace(/<b>/g, "<font color='" + Theme.text + "'>").replace(/<w>/g, "<font color='" + Theme.warning + "'>").replace(/<\/[bw]>/g, "</font>"); textFormat: Text.StyledText; elide: Text.ElideRight; maximumLineCount: 1
                   font.family: Theme.fontFamily; font.pixelSize: 20; color: Theme.textDim }
        }
        Icon { id: chev; anchors { right: parent.right; bottom: parent.bottom; bottomMargin: 2 } name: "chevron-right"; size: 32; color: Theme.textDim }
    }
    MouseArea { id: mouse; anchors.fill: parent; onClicked: t.clicked() }
}
