// A 96px settings row that opens a sub-page (design DeveloperSettings: Wi-Fi & SSH, Cluster diagnostics): the title,
// a state line under it (StyledText: what is on in `text`, the rest `text-dim`) and a right chevron; a tap anywhere
// opens it and it dims while pressed.
import QtQuick 2.5
import ".."

Item {
    id: row
    property string title
    property string detail
    signal clicked()
    width: parent.width; height: 96
    opacity: area.pressed ? 0.6 : 1  // pressed shows at once, the return fades
    Behavior on opacity { enabled: !area.pressed; NumberAnimation { duration: 120 } }
    Column {
        anchors { left: parent.left; right: chevron.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
        Text { text: row.title; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.text }
        Text {
            width: parent.width; elide: Text.ElideRight; textFormat: Text.StyledText
            text: row.detail; font.family: Theme.fontFamily; font.pixelSize: 17; color: Theme.textDim
        }
    }
    Icon { id: chevron; anchors { right: parent.right; verticalCenter: parent.verticalCenter } name: "chevron-right"; size: 28; color: Theme.textDim }
    MouseArea { id: area; anchors.fill: parent; onClicked: row.clicked() }
}
