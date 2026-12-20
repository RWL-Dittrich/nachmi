// A setting with a switch (design: SoundScreen, Vehicle tab): title, a one-line detail under it in text-dim, the
// switch on the right. `checked` follows the car; a tap on the switch emits clicked.
import QtQuick 2.5
import ".."

Item {
    id: row
    property string title
    property string detail
    property bool checked: false
    property bool pending: false  // see Switch
    property bool available: true
    property int titleSize: Theme.fontControl  // a long title wraps to a second line (the detail then hides)
    signal clicked()
    height: 72
    Column {
        anchors { left: parent.left; leftMargin: 16; right: sw.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
        Text { id: t; width: parent.width; text: row.title; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight
               lineHeight: 0.95; font.family: Theme.fontFamily; font.pixelSize: row.titleSize; color: row.available ? Theme.text : Theme.textDim }
        Text { width: parent.width; text: row.detail; elide: Text.ElideRight; visible: text !== "" && t.lineCount < 2; font.family: Theme.fontFamily; font.pixelSize: 17; color: Theme.textDim }
    }
    Switch { id: sw; anchors { right: parent.right; verticalCenter: parent.verticalCenter } checked: row.checked; pending: row.pending; enabled: row.available; onClicked: row.clicked() }
}
