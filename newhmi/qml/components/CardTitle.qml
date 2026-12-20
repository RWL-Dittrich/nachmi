// A card's title (design SettingsScreen, CarLighting): the accent line icon and the name in the title style.
import QtQuick 2.5
import ".."

Row {
    id: t
    property string icon
    property string text
    spacing: 14
    Icon { name: t.icon; size: 32; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
    Text { text: t.text; font.family: Theme.fontFamily; font.pixelSize: Theme.fontTitle; color: Theme.text; anchors.verticalCenter: parent.verticalCenter }
}
