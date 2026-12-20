// Screenshot probe: opens qml/main.qml, switches to `module` below and saves its window to shot.png in the working
// directory, then quits. Arguments: keyboard [symbols], volume (the volume panel with its drawer), module:<Name>,
// delay:<ms> (wait longer, e.g. for the car emulator's media), open:<Name> (after the delay, open that module as a tap
// would: win.open, e.g. leaving the call screen), source:<FM|DAB|USB|...> and tab:<Stations|...> (Media; Settings: a section such as Bluetooth or "Date & time"; Car: a category such as Lighting). The probe's own
// root is a small window (nachmi-hmi needs a window as root). Laptop build:
//   cd /tmp && QT_QPA_PLATFORM=offscreen ~/nachmi/newhmi/build-host/nachmi-hmi ~/nachmi/newhmi/test/shot.qml
import QtQuick 2.5
import QtQuick.Window 2.2

Window {
    width: 10; height: 10
    function arg(name, fallback) {
        var a = Qt.application.arguments
        for (var i = 0; i < a.length; ++i)
            if (a[i].indexOf(name + ":") === 0) return a[i].substring(name.length + 1)
        return fallback
    }
    property string module: arg("module", "Settings")
    // "keyboard" among the arguments: also open the password keyboard (any item with open() and `typed`)
    readonly property bool keyboard: Qt.application.arguments.indexOf("keyboard") >= 0
    // "volume": show the volume panel and open its drawer (VolumeDisplay: the item with `moreZone`)
    readonly property bool volume: Qt.application.arguments.indexOf("volume") >= 0
    function findBy(item, prop) {
        if (item[prop] !== undefined) return item
        for (var i = 0; i < item.children.length; ++i) { var k = findBy(item.children[i], prop); if (k) return k }
        return null
    }
    function findKeyboard(item) {
        if (item.typed !== undefined && item.open !== undefined && item.symbols !== undefined) return item  // only PasswordKeyboard has all three
        for (var i = 0; i < item.children.length; ++i) { var k = findKeyboard(item.children[i]); if (k) return k }
        return null
    }
    Component.onCompleted: {
        var c = Qt.createComponent(Qt.resolvedUrl("../qml/main.qml"))
        var w = c.createObject(null)
        if (!w) { console.log("shot: " + c.errorString()); Qt.quit(); return }
        w.module = module
        timer.w = w
        timer.start()
        if (volume) volumeTimer.start()
    }
    // "bench": start the Performance benchmark, retrying every second until it runs (it starts only standing; perf-check:
    // give a delay well past its ~60 s)
    Timer {
        running: Qt.application.arguments.indexOf("bench") >= 0 && perf.bench === "" && !benchStarted
        property bool benchStarted: false
        id: benchStart
        interval: 1000; repeat: true
        onTriggered: { frameCounter.enabled = true; perf.startBench(); if (perf.bench !== "") benchStarted = true }
    }
    Timer {
        id: volumeTimer
        interval: 500
        onTriggered: { var v = findBy(timer.w.contentItem, "moreZone"); if (v) { v.show(); v.more() } }
    }
    Timer {
        id: timer
        property var w
        interval: parseInt(arg("delay", "1500"))
        onTriggered: {
            var src = arg("source", ""), tab = arg("tab", "").replace(/_/g, " ")  // "_" for a space: tab:Date_&_time
            if (src !== "") { var mm = findBy(w.contentItem, "sourceAvailable"); if (mm) mm.choose(src) }
            if (tab !== "") { var l = findBy(w.contentItem, "radioTab"); if (l) l.radioTab = tab }
            if (tab !== "" && module === "Settings") w.settingsSection = tab  // a System settings section, e.g. tab:Bluetooth
            if (tab !== "" && module === "Car") w.carSection = tab  // a Car settings category, e.g. tab:Lighting
            if (tab !== "" && module === "Phone") w.phoneSection = tab  // a phone app tab, e.g. tab:Keypad
            if (tab === "Settings" && module === "Performance") w.perfSettings = true  // tab:Settings: its settings page
            if (tab === "Details" && module === "Energy") findBy(w.contentItem, "statsShown").stats = true  // tab:Details: EnergyStats
            if (tab === "Calibration" && module === "Performance") { w.perfSettings = true; findBy(w.contentItem, "shownPage").page = "calibration" }  // its calibration page
            if (arg("open", "") !== "") w.open(arg("open", ""))
            if (src !== "" || tab !== "" || arg("open", "") !== "") grabLater.start()  // let the screen settle on the new source
            else grab()
        }
        // the window's own contentItem cannot be grabbed ("no QML Engine"): move its items into an engine-made one
        function grab() {
            if (keyboard && !kbWait.done) {  // open it, then grab after its 220 ms fade-in (grabbed at once it was still invisible)
                var k = findKeyboard(w.contentItem); if (k) { k.open("", "Workshop-5G"); k.typed = "bluebird-42"; k.symbols = Qt.application.arguments.indexOf("symbols") >= 0 }
                kbWait.done = true; kbWait.start(); return
            }
            var box = Qt.createQmlObject('import QtQuick 2.5; Rectangle { color: "black" }', w.contentItem)
            box.width = w.width; box.height = w.height
            var kids = []
            for (var i = 0; i < w.contentItem.children.length; ++i)
                if (w.contentItem.children[i] !== box) kids.push(w.contentItem.children[i])
            for (var j = 0; j < kids.length; ++j) kids[j].parent = box
            box.grabToImage(function(r) { console.log("shot: saved " + r.saveToFile(arg("out", "shot.png"))); Qt.quit() })
        }
    }
    Timer { id: grabLater; interval: 1500; onTriggered: timer.grab() }
    Timer { id: kbWait; property bool done: false; interval: 800; onTriggered: timer.grab() }
}
