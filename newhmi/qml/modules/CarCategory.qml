// A Car settings category page (design: CarLighting): one card per group of the category, each a header and a
// scrolling list of the settings this car has (presence id 1); Driving aids adds the Tyres card (TyresCard) when the
// car has it. `host` is Car.qml (present(it), menuOn).
import QtQuick 2.5
import ".."
import "../components"

Row {
    id: page
    property var host
    property string category
    spacing: Theme.gap
    readonly property var icons: ({ "Headlights": "lights", "Leaving and arriving": "car", "Interior": "interior", "Unlocking": "lock",
                                    "Keys and boot": "lock", "When locking": "lock", "Collision": "aids", "Awareness": "aids",
                                    "Parking": "parking", "Reversing": "parking", "Signs": "speed", "Sounds": "sound" })
    readonly property var groups: {
        var g = [], l = host ? host.inCategory(category) : []
        for (var i = 0; i < l.length; ++i)
            if (g.indexOf(l[i].group) < 0)
                g.push(l[i].group)
        return g
    }

    readonly property bool tyres: category === "Driving aids" && !!host && host.tyresShown
    readonly property int cards: groups.length + (tyres ? 1 : 0)

    Repeater {
        model: page.groups
        Card {
            id: card
            readonly property var rows: !page.host ? [] : page.host.inCategory(page.category).filter(function(it) { return it.group === modelData })
            readonly property int count: { var n = 0; for (var i = 0; i < rows.length; ++i) if (page.host.present(rows[i])) n++; return vehicle.revision >= 0 ? n : 0 }
            width: (page.width - (page.cards - 1) * page.spacing) / Math.max(1, page.cards)
            height: page.height
            CardTitle {
                id: head
                height: 40
                icon: page.icons[modelData] || "car"
                text: modelData
            }
            Text {
                anchors.centerIn: parent
                visible: card.count === 0
                text: page.host.menuOn ? "None on this car" : "Waiting for the car"
                font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim
            }
            Flickable {
                id: groupFlick
                ScrollFrames { view: groupFlick }
                anchors { top: head.bottom; topMargin: 12; left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: -16 }
                contentHeight: list.height
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                Column {
                    id: list
                    width: parent.width
                    Repeater {
                        model: card.rows
                        Item {
                            visible: page.host.present(modelData)
                            width: list.width
                            height: visible ? row.height : 0
                            Rectangle { width: parent.width - 16; x: 16; height: 1; color: Theme.hairline; visible: index > 0 && modelData.parent === "" }
                            CarSettingRow { id: row; width: parent.width; it: modelData; menuOn: page.host.menuOn }
                        }
                    }
                }
            }
        }
    }
    TyresCard {
        visible: page.tyres
        host: page.host
        width: (page.width - (page.cards - 1) * page.spacing) / Math.max(1, page.cards)
        height: page.height
    }
}
