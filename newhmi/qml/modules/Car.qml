// Car settings (design: CarSettings, CarLighting, CarCharging): the car's own settings, apart from the head unit's
// (Settings.qml). A hub of six categories (Home's Car tile opens it); each opens a page with the section header and
// one card per group (CarCategory), Charging its own (CarCharging). win.carSection says which shows ("" = the hub);
// a change moves like a screen change. Values from the car (src/car/VehicleSettings as `vehicle`): a setting shows
// only when the car says it has it.
import QtQuick 2.5
import ".."
import "../components"

Item {
    id: car
    property string shown: win.carSection
    readonly property bool menuOn: vehicle.revision >= 0 && vehicle.raw(517) === 1 && vehicle.raw(578) === 1
    readonly property var categories: [
        { name: "Lighting", icon: "lights" }, { name: "Locking", icon: "lock" }, { name: "Driving aids", icon: "aids" },
        { name: "Parking", icon: "parking" }, { name: "Speed & signs", icon: "speed" }, { name: "Charging", icon: "charge" }
    ]
    function iconOf(name) { for (var i = 0; i < categories.length; ++i) if (categories[i].name === name) return categories[i].icon; return "" }

    // vehicle.items builds 39 maps on every read: read once, plus each setting's read id by key and each category's list
    readonly property var items: vehicle.items
    readonly property var readOf: { var m = {}; for (var i = 0; i < items.length; ++i) m[items[i].key] = items[i].read; return m }
    readonly property var byCategory: {
        var m = {}
        for (var i = 0; i < items.length; ++i)
            (m[items[i].category] = m[items[i].category] || []).push(items[i])
        return m
    }
    // a setting shows when the car has it and, for a duration or level, while its switch is on
    function present(it) {
        if (it.push)  // a key (automatic high beam): no presence id; shown when it may be sent or the car gives its state
            return vehicle.revision >= 0 && (vehicle.canWrite(it.key) || vehicle.raw(it.read) === 0 || vehicle.raw(it.read) === 1)
        if (vehicle.revision < 0 || vehicle.raw(it.presence) !== 1)
            return false
        if (it.parent === "")
            return true
        return it.parent in readOf && vehicle.raw(readOf[it.parent]) === 1
    }
    function inCategory(name) { return byCategory[name] || [] }

    // Tyres on Driving aids (TyresCard, design CarTyres): the car's state per wheel, read only while 664 = 7 (OK)
    readonly property bool tyresShown: vehicle.revision >= 0 && (vehicle.raw(543) >= 1 && vehicle.raw(543) <= 3 || vehicle.raw(539) === 1)
    readonly property var wheelNames: ({ 660: "Front left", 661: "Front right", 662: "Rear left", 663: "Rear right" })
    function tyreState(id) {  // "ok", "low", "flat", "learn" or "off"
        var g = vehicle.revision >= 0 ? vehicle.raw(664) : -1
        if (g === 4)
            return "learn"
        if (g !== 7)
            return "off"
        var v = vehicle.raw(id)
        return v === 16 ? "ok" : v === 2 ? "low" : v === 1 || v === 4 ? "flat" : "off"
    }
    function tyreProblems() {  // flat ones first
        var l = []
        for (var id = 660; id <= 663; ++id) { var s = tyreState(id); if (s === "flat") l.push(wheelNames[id] + " flat") }
        for (id = 660; id <= 663; ++id) if (tyreState(id) === "low") l.push(wheelNames[id] + " low")
        return l
    }
    function tyreHeader() {
        var g = vehicle.revision >= 0 ? vehicle.raw(664) : -1, p = tyreProblems()
        if (vehicle.raw(543) < 1 || vehicle.raw(543) > 3)
            return { text: "", kind: "" }
        if (p.length > 0)
            return { text: p.length === 1 ? p[0] : "Check " + p.length + " tyres", kind: "warn" }
        return g === 7 ? { text: "All OK", kind: "ok" } : g === 4 ? { text: "Learning", kind: "" }
             : g === 1 ? { text: "Not monitored", kind: "" } : { text: "Waiting for the car", kind: "" }
    }
    function count(name) {
        var n = name === "Driving aids" && tyresShown ? 1 : 0, l = inCategory(name)  // the tyre reset is a setting too
        for (var i = 0; i < l.length; ++i) if (l[i].parent === "" && present(l[i])) n++
        return n
    }
    function writable(name) {
        if (name === "Driving aids" && vehicle.tyreWritable)
            return true
        var l = inCategory(name); for (var i = 0; i < l.length; ++i) if (vehicle.canWrite(l[i].key)) return true; return false
    }
    function statusOf(name) {
        if (name === "Charging")
            return charging.statusText()
        if (!menuOn)
            return "Waiting for the car"
        var l = inCategory(name), on = 0, n = 0, first = ""
        for (var i = 0; i < l.length; ++i)
            if (l[i].kind === "switch" && l[i].parent === "" && present(l[i])) {
                n++
                if (vehicle.raw(l[i].read) === 1) { on++; if (first === "") first = l[i].title }
            }
        var s = n === 0 ? "" : "<b>" + on + " of " + n + " on</b>" + (first !== "" ? " · " + first : "")
        var p = name === "Driving aids" ? tyreProblems() : []  // a car warning comes first (design CarSettings, Status)
        if (p.length > 0)
            return "<w>" + (p.length === 1 ? p[0].replace(" low", " tyre low").replace(" flat", " tyre flat") : p.length + " tyres to check") + "</w>"
                   + (s !== "" ? " · " + s : "")
        return s !== "" ? s : name === "Driving aids" && tyresShown ? tyreHeader().text : "None on this car"
    }

    Connections {
        target: win
        onCarSectionChanged: car.visible ? swap.restart() : car.shown = win.carSection
    }

    Item {
        id: body
        anchors.fill: parent
        transform: Translate { id: shift }

        Grid {
            visible: car.shown === ""
            anchors.fill: parent
            columns: 3
            spacing: Theme.gap
            Repeater {
                model: car.categories
                HubTile {
                    readonly property int n: modelData.name === "Charging" ? (charging.present ? 1 : 0) : car.count(modelData.name)
                    width: (parent.width - 2 * Theme.gap) / 3
                    height: (parent.height - Theme.gap) / 2
                    name: modelData.name
                    icon: modelData.icon
                    count: n === 1 ? "1 setting" : n + " settings"
                    dim: car.menuOn && n === 0 && modelData.name !== "Charging" && !(modelData.name === "Driving aids" && car.tyresShown)
                    status: car.statusOf(modelData.name)
                    onClicked: win.carSection = modelData.name
                }
            }
        }

        SectionHeader {
            id: header
            visible: car.shown !== ""
            width: parent.width
            icon: car.iconOf(car.shown)
            title: car.shown
            hint: car.shown === "Charging" ? charging.headerText()
                : car.shown !== "" && !car.writable(car.shown) ? "Read only: the setting ids are not in nachmi/writes" : ""
            onBack: win.carSection = ""
        }

        Item {
            y: header.height + Theme.gap
            width: parent.width
            height: parent.height - y
            visible: car.shown !== ""
            CarCategory { anchors.fill: parent; host: car; category: car.shown; visible: car.shown !== "Charging" }
            CarCharging { id: charging; anchors.fill: parent; visible: car.shown === "Charging" }
        }
    }

    // hub <-> category is a screen change (README Motion, large)
    SequentialAnimation {
        id: swap
        onRunningChanged: win.motion(running)
        NumberAnimation { target: body; property: "opacity"; to: 0; duration: 120; easing.type: Easing.InQuad }
        ScriptAction { script: { car.shown = win.carSection; shift.y = 24 } }
        ParallelAnimation {
            NumberAnimation { target: body; property: "opacity"; to: 1; duration: 220; easing.type: Easing.OutCubic }
            NumberAnimation { target: shift; property: "y"; to: 0; duration: 220; easing.type: Easing.OutCubic }
        }
    }
}
