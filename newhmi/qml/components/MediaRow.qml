// One 88px row of a media list (design MediaStations / MediaUsb): logo or number tile, name, a dim line under it,
// something on the right (duration, star). `current` fills it with accent-glow and turns the name accent.
import QtQuick 2.5
import ".."

Item {
    id: r
    property string title
    property string sub
    property string logo        // image url
    property string tile        // text in the tile (initials come from title when logo and tile are empty)
    property string tileIcon    // icon in the tile (folder)
    property bool showTile: true
    property string trailing    // text on the right
    property int star: -1       // -1 none, 0 empty star, 1 filled
    property bool current: false
    property bool chevron: false
    property bool divider: false  // hairline above (every row but the first)
    signal clicked()
    signal starClicked()

    height: 88
    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusMd
        color: r.current ? Theme.accentGlow : mouse.pressed ? Theme.raised : "transparent"
    }
    Rectangle { visible: !r.current && r.divider; width: parent.width; height: 1; color: Theme.hairline }
    LogoTile {
        id: tile
        visible: r.showTile
        x: 16
        anchors.verticalCenter: parent.verticalCenter
        width: 60; height: 60
        source: r.logo
        name: r.tile !== "" ? r.tile : r.title
        icon: r.tileIcon
    }
    Column {
        anchors { left: r.showTile ? tile.right : parent.left; leftMargin: r.showTile ? 20 : 16; right: side.left; rightMargin: 16
                  verticalCenter: parent.verticalCenter }
        Text {
            width: parent.width
            text: r.title
            elide: Text.ElideRight
            font.family: Theme.fontFamily; font.pixelSize: 26
            color: r.current ? Theme.accent : Theme.text
        }
        Text {
            visible: r.sub !== ""
            width: parent.width
            text: r.sub
            elide: Text.ElideRight
            font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel
            color: Theme.textDim
        }
    }
    MouseArea { id: mouse; anchors.fill: parent; onClicked: r.clicked() }
    Row {
        id: side
        anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
        spacing: 16
        Icon { visible: r.current && r.trailing !== ""; name: "level"; size: 28; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
        Text {
            visible: r.trailing !== ""
            text: r.trailing
            font.family: Theme.fontFamily; font.pixelSize: 20
            color: r.current ? Theme.accent : Theme.textDim
            anchors.verticalCenter: parent.verticalCenter
        }
        Icon { visible: r.chevron; name: "chevron-right"; size: 28; color: Theme.textDim; anchors.verticalCenter: parent.verticalCenter }
        Item {
            visible: r.star >= 0
            width: Theme.touchMin; height: Theme.touchMin
            Icon { anchors.centerIn: parent; name: r.star === 1 ? "star-filled" : "star"; size: 28
                   color: r.star === 1 ? Theme.accent : Theme.textDim; opacity: r.star === 1 ? 1 : 0.6 }
            MouseArea { anchors.fill: parent; onClicked: r.starClicked() }
        }
    }
}
