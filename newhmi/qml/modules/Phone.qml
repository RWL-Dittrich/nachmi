// The Phone menu and the phone app (design: PhoneScreen, PhoneContacts). win.phoneSection says which shows: "" the
// menu (the connected phone, its favourites, Android Auto / CarPlay, Contacts and Calls tiles, Bluetooth settings),
// "Contacts", "Recents" or "Keypad" the app with its tab bar. Values: `calls` (src/phone/PhoneCalls: the phone,
// dialling), `contacts` (src/phone/Contacts: the phone book and call list the car syncs over Bluetooth), `bluetooth`
// (which profiles are connected). A call opens the call screen (main.qml).
// shortcut: no search yet (the design's keyboard sheet; while parked only, to decide with the owner).
import QtQuick 2.5
import QtGraphicalEffects 1.0
import ".."
import "../components"

Item {
    id: phoneMod
    readonly property string shown: win.phoneSection
    readonly property var book: typeof contacts === "undefined" ? null : contacts
    readonly property var btPhone: {  // the phone connected for calls, from System settings' device list
        var l = typeof bluetooth === "undefined" ? [] : bluetooth.devices
        for (var i = 0; i < l.length; ++i) if (l[i].calls) return l[i]
        return null
    }
    readonly property string phoneName: btPhone ? btPhone.name : calls.phoneName

    function initials(name) {
        var p = String(name).replace(/[^A-Za-z0-9À-ž ]/g, " ").split(" ").filter(function(s) { return s !== "" })
        return p.length === 0 ? "#" : (p[0][0] + (p.length > 1 ? p[p.length - 1][0] : "")).toUpperCase()
    }
    function call(number) { if (number) calls.dial(number) }
    onShownChanged: if (shown === "Recents" && book) book.seenRecents()
    // the device list is read when asked (System settings does the same when it opens)
    onVisibleChanged: if (visible && typeof bluetooth !== "undefined") bluetooth.refresh()

    // ---- the menu ---------------------------------------------------------------------------------------------
    Row {
        visible: phoneMod.shown === ""
        anchors.fill: parent
        spacing: Theme.gap

        Card {
            id: phoneCard
            width: (parent.width - Theme.gap) * 1 / 2.15
            height: parent.height
            clip: true
            Column {
                width: parent.width
                spacing: 14
                Label { text: "Connected phone" }
                Text {
                    width: parent.width; elide: Text.ElideRight
                    text: phoneMod.phoneName !== "" ? phoneMod.phoneName : "No phone connected"
                    font.family: Theme.fontFamily; font.pixelSize: 56; font.weight: Font.Light; color: Theme.text
                }
                Row {  // network bars, operator, battery (TelephonyService Phone)
                    visible: phoneMod.btPhone !== null && calls.operatorName !== ""
                    spacing: 36
                    Row {
                        spacing: 10
                        Row {
                            spacing: 4; anchors.bottom: parent.bottom; anchors.bottomMargin: 4
                            Repeater { model: 5; Rectangle { width: 6; height: 6 + index * 4; radius: 2; anchors.bottom: parent.bottom
                                                              color: index < calls.signalBars ? Theme.accent : Theme.raised } }
                        }
                        Text { text: calls.operatorName; font.family: Theme.fontFamily; font.pixelSize: 24; color: Theme.text }
                    }
                    Row {
                        visible: calls.battery >= 0
                        spacing: 10
                        Label { text: "Battery"; anchors.verticalCenter: parent.verticalCenter }
                        Row {  // the phone reports 0-5 bars, not a percentage
                            id: pct; spacing: 3; anchors.verticalCenter: parent.verticalCenter
                            Repeater { model: 5; Rectangle { width: 10; height: 18; radius: 2; color: index < calls.battery ? Theme.accent : Theme.raised } }
                        }
                    }
                }
                StateText {
                    visible: phoneMod.btPhone !== null
                    ok: true
                    text: phoneMod.btPhone && phoneMod.btPhone.music ? "Calls and music over Bluetooth" : "Calls over Bluetooth"
                }
                Item { width: 1; height: 6 }
                Label { text: "Favourites"; visible: favs.count > 0 }
                Row {
                    spacing: 12
                    Repeater {
                        id: favs
                        model: phoneMod.book && phoneMod.btPhone ? phoneMod.book.favourites.slice(0, 4) : []
                        Rectangle {
                            width: (phoneCard.width - 2 * Theme.gutter - 36) / 4; height: 140; radius: Theme.radiusMd; color: Theme.raised
                            opacity: favMouse.pressed ? 0.7 : 1
                            Column {
                                anchors.centerIn: parent; spacing: 10
                                Rectangle {
                                    width: 84; height: 84; radius: 42; color: Theme.surface; border.color: Theme.hairlineStrong; border.width: 1
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    Text { anchors.centerIn: parent; text: phoneMod.initials(modelData.name); font.family: Theme.fontFamily; font.pixelSize: 32; color: Theme.text }
                                }
                                Text { width: parent.parent.width - 16; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
                                       text: modelData.name.split(" ")[0]; font.family: Theme.fontFamily; font.pixelSize: 20; color: Theme.text }
                            }
                            MouseArea { id: favMouse; anchors.fill: parent; onClicked: phoneMod.call(modelData.number) }
                        }
                    }
                }
            }
            Rectangle {  // the way to System settings > Bluetooth
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: 96; radius: Theme.radiusMd; color: Theme.raised
                opacity: btMouse.pressed ? 0.7 : 1
                Row {
                    anchors { left: parent.left; leftMargin: 28; verticalCenter: parent.verticalCenter }
                    spacing: 20
                    Icon { name: "bluetooth"; size: 32; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        Text { text: "Bluetooth"; font.family: Theme.fontFamily; font.pixelSize: 26; color: Theme.text }
                        Text { text: phoneMod.btPhone ? "Pair a phone · switch phones" : "Pair a phone"; font.family: Theme.fontFamily; font.pixelSize: 18; color: Theme.textDim }
                    }
                }
                Row {
                    anchors { right: parent.right; rightMargin: 20; verticalCenter: parent.verticalCenter }
                    spacing: 12
                    Label { text: "Settings"; anchors.verticalCenter: parent.verticalCenter }
                    Icon { name: "chevron-right"; size: 28; color: Theme.textDim; anchors.verticalCenter: parent.verticalCenter }
                }
                MouseArea { id: btMouse; anchors.fill: parent; onClicked: win.openSettings("Bluetooth") }
            }
        }

        Column {
            width: (parent.width - Theme.gap) * 1.15 / 2.15
            height: parent.height
            spacing: Theme.gap
            Card {  // Android Auto or CarPlay
                id: projCard
                readonly property bool cp: win.phone.carPlay
                readonly property bool on: cp || win.phone.androidAuto === "connected"
                width: parent.width
                height: (parent.height - Theme.gap) * 1.25 / 2.25
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width
                    spacing: 32
                    Rectangle {
                        width: 120; height: 120; radius: Theme.radiusLg; color: projCard.on ? Theme.accent : Theme.raised
                        Icon { anchors.centerIn: parent; name: projCard.cp ? "carplay" : "android-auto"; size: 64; color: projCard.on ? Theme.onAccent : Theme.textDim }
                    }
                    Column {
                        width: parent.width - 120 - 32 - (open.visible ? open.width + 32 : 0)
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 10
                        Label { text: "Projection" }
                        Text { text: projCard.cp ? "CarPlay" : "Android Auto"; font.family: Theme.fontFamily; font.pixelSize: 40; color: Theme.text }
                        StateText { visible: projCard.on; ok: true; text: "Connected · tap to open" }
                        Text {
                            visible: !projCard.on
                            width: parent.width; wrapMode: Text.WordWrap
                            text: win.phone.androidAuto === "connecting" ? "Connecting…"
                                : phoneMod.btPhone ? "Not connected · plug in the USB cable" : "Plug in a phone with Android Auto, or an iPhone for CarPlay"
                            font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim
                        }
                    }
                    HmiButton {
                        id: open
                        visible: projCard.on
                        anchors.verticalCenter: parent.verticalCenter
                        width: 150; height: Theme.touchMin; radius: height / 2
                        text: "Open"; active: true
                        onClicked: win.phone.show()
                    }
                }
            }
            Row {
                width: parent.width
                height: (parent.height - Theme.gap) / 2.25
                spacing: Theme.gap
                Repeater {
                    model: [{ name: "Contacts", icon: "contacts" }, { name: "Calls", icon: "clock" }]
                    Card {
                        width: (parent.width - Theme.gap) / 2; height: parent.height
                        opacity: tileMouse.pressed ? 0.7 : 1
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 12
                            Icon { name: modelData.icon; size: 40; color: Theme.accent }
                            Text { text: modelData.name; font.family: Theme.fontFamily; font.pixelSize: Theme.fontTitle; color: Theme.text }
                            Text {
                                font.family: Theme.fontFamily; font.pixelSize: 20; color: Theme.textDim
                                text: index === 0 ? (!phoneMod.book || phoneMod.book.count < 0 ? "Not synced yet" : phoneMod.book.count + " from the phone")
                                    : phoneMod.book && phoneMod.book.missed > 0 ? phoneMod.book.missed + " missed · keypad" : "Recents · keypad"
                            }
                        }
                        MouseArea { id: tileMouse; anchors.fill: parent; onClicked: win.openPhone(index === 0 ? "Contacts" : "Recents") }
                    }
                }
            }
        }
    }

    // ---- the phone app: tab bar, then the tab ------------------------------------------------------------------
    Item {
        visible: phoneMod.shown !== ""
        anchors.fill: parent
        Row {
            id: tabBar
            height: Theme.touchMin
            spacing: 8
            HmiButton { width: Theme.touchMin; height: Theme.touchMin; radius: height / 2; icon: "chevron-left"; fill: Theme.surface; onClicked: win.openPhone("") }
            Item { width: 14; height: 1 }
            Repeater {
                model: [{ name: "Contacts", icon: "contacts" }, { name: "Recents", icon: "clock" }, { name: "Keypad", icon: "keypad" }]
                HmiButton {
                    width: 230; height: Theme.touchMin; radius: height / 2
                    text: modelData.name; icon: modelData.icon; fill: Theme.surface
                    active: phoneMod.shown === modelData.name
                    onClicked: win.openPhone(modelData.name)
                }
            }
        }

        Item {
            y: tabBar.height + Theme.gap
            width: parent.width
            height: parent.height - y

            // Contacts: the list with letter headers and an A-Z rail, the chosen contact's numbers on the right
            Row {
                id: contactsTab
                visible: phoneMod.shown === "Contacts"
                anchors.fill: parent
                spacing: Theme.gap
                property int chosen: -1  // index into book.list
                readonly property var chosenContact: chosen >= 0 && phoneMod.book && chosen < phoneMod.book.list.length ? phoneMod.book.list[chosen] : null
                readonly property var rows: {  // headers and contacts in one flat list (a JS array has no sections in 5.5)
                    var out = [], l = phoneMod.book ? phoneMod.book.list : [], last = ""
                    for (var i = 0; i < l.length; ++i) {
                        var c = l[i].name.length ? l[i].name[0].toUpperCase() : "#"
                        if (!/[A-Z]/.test(c)) c = "#"
                        if (c !== last) { out.push({ header: c }); last = c }
                        out.push({ header: "", index: i, name: l[i].name, kinds: l[i].numbers.map(function(n) { return n.kind }).join(" · ") })
                    }
                    return out
                }
                Card {
                    width: (parent.width - Theme.gap) * 1.25 / 2.25
                    height: parent.height
                    Text {
                        anchors.centerIn: parent
                        visible: contactsTab.rows.length === 0
                        text: !phoneMod.btPhone ? "No phone connected" : phoneMod.book && phoneMod.book.syncing ? "Getting the contacts from the phone…" : "No contacts from the phone"
                        font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim
                    }
                    ListView {
                        id: contactList
                        anchors { left: parent.left; top: parent.top; bottom: parent.bottom; right: rail.left; rightMargin: 12; topMargin: -16; bottomMargin: -16 }
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        model: contactsTab.rows
                        delegate: Item {
                            width: contactList.width
                            height: modelData.header !== "" ? 48 : 84
                            Text { visible: modelData.header !== ""; anchors.bottom: parent.bottom; anchors.bottomMargin: 6; text: modelData.header
                                   font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold; font.letterSpacing: 2.5; color: Theme.accent }
                            Rectangle {
                                visible: modelData.header === ""
                                anchors.fill: parent; radius: Theme.radiusMd
                                readonly property bool on: modelData.index === contactsTab.chosen
                                color: on ? Theme.accentGlow : "transparent"  // (a horizontal gradient needs Qt 5.12)
                                Row {
                                    anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter }
                                    spacing: 20
                                    Rectangle {
                                        width: 56; height: 56; radius: 28; color: Theme.raised; border.color: Theme.hairlineStrong; border.width: 1
                                        Text { anchors.centerIn: parent; text: phoneMod.initials(modelData.name || ""); font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim }
                                    }
                                    Text { width: contactList.width - 56 - 20 - 12 - kinds.width - 32; elide: Text.ElideRight; anchors.verticalCenter: parent.verticalCenter
                                           text: modelData.name || ""; font.family: Theme.fontFamily; font.pixelSize: 26; color: parent.parent.on ? Theme.accent : Theme.text }
                                }
                                Text { id: kinds; anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                                       text: modelData.kinds || ""; font.family: Theme.fontFamily; font.pixelSize: 18; color: Theme.textDim }
                                MouseArea { anchors.fill: parent; onClicked: contactsTab.chosen = modelData.index }
                            }
                        }
                    }
                    Rectangle {  // A-Z: a tap or a drag jumps to the letter
                        id: rail
                        anchors { right: parent.right; top: parent.top; bottom: parent.bottom; rightMargin: -20; topMargin: -16; bottomMargin: -16 }
                        width: 44; radius: 22; color: Theme.raised
                        visible: contactsTab.rows.length > 0
                        readonly property var letters: "ABCDEFGHIJKLMNOPQRSTUVWXYZ".split("")
                        property string current: ""
                        Column {
                            anchors.centerIn: parent
                            Repeater {
                                model: rail.letters
                                Text { width: 44; height: (rail.height - 16) / 26; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                                       text: modelData; font.family: Theme.fontFamily; font.pixelSize: 15; font.weight: Font.DemiBold
                                       color: modelData === rail.current ? Theme.accent : Theme.textDim }
                            }
                        }
                        MouseArea {
                            anchors.fill: parent; anchors.leftMargin: -20
                            function jump(y) {
                                var i = Math.max(0, Math.min(25, Math.floor((y - 8) / ((rail.height - 16) / 26))))
                                var l = rail.letters[i], rows = contactsTab.rows
                                for (var r = 0; r < rows.length; ++r)
                                    if (rows[r].header !== "" && rows[r].header >= l) { contactList.positionViewAtIndex(r, ListView.Beginning); rail.current = rows[r].header; return }
                            }
                            onPressed: jump(mouse.y)
                            onPositionChanged: jump(mouse.y)
                        }
                    }
                }
                Card {
                    width: (parent.width - Theme.gap) / 2.25
                    height: parent.height
                    Text {
                        anchors.centerIn: parent
                        visible: contactsTab.chosenContact === null
                        text: "Choose a contact"; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim
                    }
                    Column {
                        visible: contactsTab.chosenContact !== null
                        anchors.centerIn: parent
                        width: parent.width
                        spacing: 14
                        Rectangle {
                            width: 144; height: 144; radius: 72; color: Theme.raised; border.color: Theme.hairlineStrong; border.width: 1
                            anchors.horizontalCenter: parent.horizontalCenter
                            Text { anchors.centerIn: parent; text: contactsTab.chosenContact ? phoneMod.initials(contactsTab.chosenContact.name) : ""
                                   font.family: Theme.fontFamily; font.pixelSize: 56; font.weight: Font.Light; color: Theme.textDim }
                        }
                        Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
                               text: contactsTab.chosenContact ? contactsTab.chosenContact.name : ""
                               font.family: Theme.fontFamily; font.pixelSize: 48; font.weight: Font.Light; color: Theme.text }
                        Rectangle {
                            width: parent.width; height: numbers.height; radius: Theme.radiusMd; color: Theme.raised
                            Column {
                                id: numbers
                                width: parent.width
                                Repeater {
                                    model: contactsTab.chosenContact ? contactsTab.chosenContact.numbers : []
                                    Item {
                                        width: numbers.width; height: 96
                                        Rectangle { visible: index > 0; width: parent.width; height: 1; color: Theme.hairline }
                                        Column {
                                            anchors { left: parent.left; leftMargin: 28; verticalCenter: parent.verticalCenter }
                                            spacing: 4
                                            Label { text: modelData.kind; font.pixelSize: 16 }
                                            Text { text: modelData.number; font.family: Theme.fontFamily; font.pixelSize: Theme.fontTitle; color: Theme.text }
                                        }
                                        HmiButton {
                                            anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
                                            width: 84; height: 84; radius: 42; icon: "call"; iconSize: 34
                                            active: index === 0; tint: Theme.accent
                                            onClicked: phoneMod.call(modelData.number)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Recents: the phone's call list
            Card {
                visible: phoneMod.shown === "Recents"
                anchors.fill: parent
                Text {
                    anchors.centerIn: parent
                    visible: recentList.count === 0
                    text: !phoneMod.btPhone ? "No phone connected" : phoneMod.book && phoneMod.book.syncing ? "Getting the calls from the phone…" : "No calls"
                    font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim
                }
                ListView {
                    id: recentList
                    anchors.fill: parent; anchors.topMargin: -16; anchors.bottomMargin: -16
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: phoneMod.book ? phoneMod.book.recents : []
                    delegate: Item {
                        width: recentList.width; height: 84
                        Rectangle { visible: index > 0; width: parent.width; height: 1; color: Theme.hairline }
                        Row {
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 20
                            Rectangle {
                                width: 56; height: 56; radius: 28; color: Theme.raised; border.color: Theme.hairlineStrong; border.width: 1
                                Text { anchors.centerIn: parent; text: modelData.name !== "" ? phoneMod.initials(modelData.name) : "#"; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim }
                            }
                            Column {
                                anchors.verticalCenter: parent.verticalCenter
                                Text { text: modelData.name !== "" ? modelData.name : modelData.number; font.family: Theme.fontFamily; font.pixelSize: 26; color: Theme.text }
                                Text { text: ({ missed: "Missed", incoming: "Incoming", outgoing: "Outgoing" })[modelData.kind] || ""
                                       font.family: Theme.fontFamily; font.pixelSize: 18; color: modelData.kind === "missed" ? Theme.text : Theme.textDim }
                            }
                        }
                        Row {
                            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                            spacing: 24
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: modelData.time > 0 ? (new Date(modelData.time).toDateString() === new Date().toDateString()
                                      ? Qt.formatTime(new Date(modelData.time), "HH:mm") : Qt.formatDate(new Date(modelData.time), "d MMM")) : ""
                                font.family: Theme.fontFamily; font.pixelSize: 20; color: Theme.textDim
                            }
                            HmiButton { width: 72; height: 72; radius: 36; icon: "call"; iconSize: 30; tint: Theme.accent; onClicked: phoneMod.call(modelData.number) }
                        }
                    }
                }
            }

            // Keypad: the typed number, the keys, call
            Row {
                visible: phoneMod.shown === "Keypad"
                anchors.fill: parent
                spacing: Theme.gap
                property string typed: ""
                id: keypadTab
                Card {
                    width: (parent.width - Theme.gap) / 2; height: parent.height
                    Text {
                        anchors.centerIn: parent
                        width: parent.width - 120
                        horizontalAlignment: Text.AlignHCenter
                        fontSizeMode: Text.HorizontalFit; minimumPixelSize: 36
                        text: keypadTab.typed !== "" ? keypadTab.typed : "Number"
                        font.family: Theme.fontFamily; font.pixelSize: 72; font.weight: Font.Light
                        color: keypadTab.typed !== "" ? Theme.text : Theme.textDim
                    }
                    HmiButton {
                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        visible: keypadTab.typed !== ""
                        width: Theme.touchMin; height: Theme.touchMin; radius: height / 2; icon: "backspace"; flat: true
                        onClicked: keypadTab.typed = keypadTab.typed.slice(0, -1)
                    }
                }
                Card {
                    width: (parent.width - Theme.gap) / 2; height: parent.height
                    Column {
                        anchors.centerIn: parent
                        spacing: 14
                        Grid {
                            columns: 3; columnSpacing: 40; rowSpacing: 10
                            Repeater {
                                model: [["1", ""], ["2", "ABC"], ["3", "DEF"], ["4", "GHI"], ["5", "JKL"], ["6", "MNO"], ["7", "PQRS"], ["8", "TUV"], ["9", "WXYZ"], ["*", ""], ["0", "+"], ["#", ""]]
                                Item {
                                    width: 84; height: 84
                                    HmiButton { anchors.fill: parent; radius: width / 2; onClicked: keypadTab.typed += modelData[0] }
                                    Column {
                                        anchors.centerIn: parent
                                        Text { anchors.horizontalCenter: parent.horizontalCenter; text: modelData[0]; font.family: Theme.fontFamily; font.pixelSize: 40; font.weight: Font.Light; color: Theme.text }
                                        Text { anchors.horizontalCenter: parent.horizontalCenter; visible: modelData[1] !== ""; text: modelData[1]; font.family: Theme.fontFamily; font.pixelSize: 12; font.letterSpacing: 1.5; color: Theme.textDim }
                                    }
                                }
                            }
                        }
                        HmiButton {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 84; height: 84; radius: 42; icon: "call"; iconSize: 36; active: keypadTab.typed !== ""
                            onClicked: phoneMod.call(keypadTab.typed)
                        }
                    }
                }
            }
        }
    }
}
