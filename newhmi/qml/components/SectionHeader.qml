// Section header of System and Car settings (design: SystemSettings "Section header"): an 84px round back button to
// the hub, the section icon (accent) and name in title size, and on the right a text-dim hint and the children (at
// most one accent pill).
import QtQuick 2.5
import ".."

Item {
    id: h
    property string icon
    property string title
    property string hint
    default property alias actions: right.data
    signal back()
    height: Theme.touchMin

    Rectangle {
        id: backBtn
        width: Theme.touchMin; height: width; radius: width / 2
        color: Theme.surface
        border.color: Theme.hairlineStrong; border.width: 1
        opacity: backArea.pressed ? 0.7 : 1
        Behavior on opacity { enabled: !backArea.pressed; NumberAnimation { duration: 120 } }
        Icon { anchors.centerIn: parent; name: "chevron-left"; size: 32 }
        MouseArea { id: backArea; anchors.fill: parent; onClicked: h.back() }
    }
    CardTitle {
        anchors { left: backBtn.right; leftMargin: 22; verticalCenter: parent.verticalCenter }
        icon: h.icon
        text: h.title
    }
    Row {
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        spacing: 16
        Text { text: h.hint; visible: text !== ""; textFormat: Text.StyledText; font.family: Theme.fontFamily; font.pixelSize: 20; color: Theme.textDim; anchors.verticalCenter: parent.verticalCenter }
        Row { id: right; spacing: 16; anchors.verticalCenter: parent.verticalCenter }
    }
}
