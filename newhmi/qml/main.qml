// Shell of our HMI (ADR-0007), as designed in the "nachmi HMI" design system: top bar, side columns that keep
// climate in reach on every screen, and the active module in the centre. Panel is 1920x720; main.cpp shows the
// window fullscreen. Climate values come read-only from the Sensor Framework (main.cpp, ADR-0004): they show "--"
// without data, and controls stay "Not implemented" until we can write to the car.
import QtQuick 2.5
import QtQuick.Window 2.2
import QtGraphicalEffects 1.0
import "."
import "components"
import "modules" as Modules

Window {
    id: win
    width: 1920
    height: 720
    visible: true
    color: "transparent"  // an alpha window (main.cpp): the reverse camera's picture lies under it
    title: "nachmi"

    property string module: "Home"
    property string settingsSection: ""  // the System settings section shown ("" = the hub)
    property string carSection: ""       // the Car settings category shown ("" = the hub)
    property string phoneSection: ""     // the phone app tab shown ("" = the Phone menu)
    readonly property bool cameraShown: typeof camera !== "undefined" && camera.shown
    property date now: new Date()

    // Car state from main.cpp (`carData`); an empty stand-in in a preview without our binary. Climate value codes as
    // in the vendor status line (car-controls/climate-endpoints.md §3, §6.2); outsideTemp (°C), soc (%), range (km)
    // are numbers, undefined when the car reports none.
    readonly property var car: typeof carData === "undefined" ? ({ online: false }) : carData
    // Commands and state from main.cpp's objects, with inert stand-ins in a preview: climate orders (car/CarOrders),
    // the frame rate (shell/FrameRate), the phone projection (projection/ProjectionScreen).
    readonly property var orders: typeof carOrders === "undefined" ? ({ canWrite: function() { return false }, send: function() {} }) : carOrders
    readonly property var frames: typeof frameRate === "undefined" ? ({ animating: false }) : frameRate
    readonly property var phone: typeof projection === "undefined"
                                 ? ({ shown: false, androidAuto: undefined, carPlay: false, show: function() {}, hide: function() {}, setBehind: function() {},
                                      size: "left", areaX: 288, areaWidth: 1632,
                                      startSources: function() {}, title: "", artist: "", album: "", cover: "", playing: false,
                                      position: 0, duration: 0 }) : projection
    readonly property var dev: typeof devNetwork === "undefined"
                               ? ({ active: false, password: "", sshAvailable: false, networks: [], wifiState: "", wifiName: "", wifiAddress: "",
                                    hotspotOn: false, hotspotName: "", hotspotPassword: "", hotspotAddress: "", hotspotDevices: -1,
                                    sshWifi: false, sshHotspot: false, busy: "", join: function() {}, leave: function() {},
                                    setHotspot: function() {}, setSshWifi: function() {}, setSshHotspot: function() {} })
                               : devNetwork  // developer settings (src/dev/DevNetwork)
    readonly property bool projShown: phone.shown === true  // Android Auto or CarPlay
    // full screen (design SettingsDisplay): the picture covers our columns too
    readonly property bool projFull: projShown && phone.areaX === 0
    // A Bluetooth call (src/phone/PhoneCalls, design PhoneCall): its screen covers the centre area until the driver
    // leaves it (callLeft); then the top bar shows the call pill (PhoneCallBar). Android Auto and CarPlay show their own
    // call once answered; while it rings ours comes over them (owner, 2026-11-03: Android Auto may show no call card,
    // nachmi-aa cannot tell the phone that calls go over the car's Bluetooth), and they come back after.
    readonly property string callState: typeof calls === "undefined" ? "" : calls.state
    property bool callLeft: false
    readonly property bool callShown: callState !== "" && !callLeft && !projShown
    property bool projHiddenForCall: false  // we hid Android Auto / CarPlay for a ringing call: show it again after
    // the caller from the phone book (src/phone/Contacts), else "" (reading contacts.list makes it follow a new phone book)
    readonly property string callName: typeof calls === "undefined" || typeof contacts === "undefined" || calls.number === ""
                                       || contacts.list.length < 0 ? "" : contacts.nameFor(calls.number)
    // The volume drawer over Android Auto / CarPlay: their picture lies under our window (projection.setBehind), which is
    // see-through right of the left column except for the drawer and its dimming. In full screen the same while the
    // volume display shows (it lies over the left column, which the picture covers then); our columns are hidden.
    readonly property bool projBehind: projShown && ((volumeDrawer.visible && volumeDrawer.projectionWasShown)
                                                     || (projFull && volumeDisplay.showing))
    property int callSeconds: 0
    onCallStateChanged: {
        if (callState === "" || callState === "incoming")
            callLeft = false
        if (callState === "incoming" && projShown) {
            console.log("call: ringing over the projection")
            projHiddenForCall = true
            phone.hide()
        } else if (callState !== "incoming" && projHiddenForCall) {
            projHiddenForCall = false
            if (phone.androidAuto === "connected" || phone.carPlay) {
                console.log("call: back to the projection")
                phone.show()
            }
        }
    }
    Timer {
        interval: 1000; repeat: true; triggeredOnStart: true
        running: win.callState !== "" && calls.activeSince > 0
        onTriggered: win.callSeconds = Math.max(0, Math.round((Date.now() - calls.activeSince) / 1000))
    }
    // Media (src/media): which source plays (AudioManager), the radio (brsCore), USB and Bluetooth (mms)
    readonly property var route: typeof audioRoute === "undefined" ? ({ source: 1, paused: false, start: function() {}, select: function() {},
                                                                               pause: function() {}, resume: function() {} }) : audioRoute
    readonly property var tuner: typeof radio === "undefined"
                                 ? ({ available: false, band: "", name: "", ensemble: "", programme: "", text: "", frequency: 0, signal: -1, logo: "",
                                      favourite: false, seeking: false, updating: false, updateCount: 0, updateProgress: 0, presets: [], stations: [],
                                      start: function() {}, setBand: function() {}, seek: function() {}, tune: function() {},
                                      recall: function() {}, store: function() {}, addFavourite: function() { return -1 },
                                      removeFavourite: function() { return -1 }, stepPreset: function() {},
                                      updateList: function() {}, cancelUpdate: function() {} }) : radio
    readonly property var media: typeof player === "undefined"
                                 ? ({ usb: "", usbSync: 0, bluetooth: "", device: "", title: "", artist: "", album: "", duration: 0,
                                      position: 0, playing: false, cover: "", shuffle: false, repeat: 1, start: function() {},
                                      select: function() {}, play: function() {}, pause: function() {}, next: function() {},
                                      previous: function() {}, seekTo: function() {}, toggleShuffle: function() {}, cycleRepeat: function() {},
                                      browse: function() { return [] }, playTrack: function() { return false } }) : player
    readonly property bool mediaOn: typeof player !== "undefined"  // NACHMI_MEDIA (main.cpp)
    // One line for what plays now (Home tile)
    readonly property string nowPlaying: route.source === 1 ? (tuner.name !== "" ? tuner.name + (tuner.text !== "" ? " · " + tuner.text : "") : "Radio")
                                       : (route.source === 48 || route.source === 50) && media.title !== "" ? media.title + (media.artist !== "" ? " · " + media.artist : "")
                                       : (route.source === 39 || route.source === 35) && phone.title !== "" ? phone.title + (phone.artist !== "" ? " · " + phone.artist : "")
                                       : route.source === 39 ? "Android Auto" : route.source === 35 ? "CarPlay" : "Nothing playing"

    // Frame rate (design README Motion, ADR-0002): 50 fps while a large animation runs (they report with
    // motion(running)), while a list scrolls (components/ScrollFrames) and while Android Auto / CarPlay is shown;
    // small animations stay at 25 fps.
    property int largeMotion: 0
    function motion(running) { largeMotion = Math.max(0, largeMotion + (running ? 1 : -1)) }
    // (car) 50 fps while the G-ball glides in its own window on Performance (moving), and while the launch effect or the
    // shake runs: only those windows redraw at that rate. (Laptop: the effect in our window, which on the unit only made
    // 25-36 fps unevenly, so there it stays at the panel's 25.)
    readonly property bool fastFrames: largeMotion > 0 || projShown
                                       || (fxWindows && (launchOn || jolt > 0 || (module === "Performance" && perf.speed > 0)))
    Binding { target: perf; property: "slow"; value: win.fxWindows && win.launchOn }  // our window at 10 Hz under the flames

    // Launch (design PerformanceScreen; owner, 2026-11-05): a full-throttle pull on Performance sets flames down both
    // side columns and shakes the screen a few pixels. From launchStart (below; no hold under it); launchLevel
    // is full at 90 % of perf.gFull, the car's best sustained pull at this speed, learned while driving (owner: full
    // flames on a steady full-throttle pull at any speed, whatever the car can do).
    property bool launchHot: false
    property bool perfSettings: false  // Performance shows its settings page (modules/PerformanceSettings): no launch there
    readonly property bool launchOn: launchHot && perf.flames && module === "Performance" && !perfSettings && !preloading
                                     && !projShown && !cameraShown && !callShown
    // The effect in windows of its own over the side columns (the car: ivi.available; owner, 2026-11-06 "is there really
    // no other way"): our window alone takes ~25 ms a frame on the unit (gpuprobe, notes/display-framerate.md), so with
    // the effect in it nothing passed ~25 fps. In their own windows only they redraw each frame, the compositor stacks
    // them over ours (z 20 over our 10), and the shake moves the windows (ivi.offset) instead of redrawing ours; so the
    // effect asks for 50 fps again. Laptop: in our window as before (NACHMI_FX_WINDOWS=1 opens the windows to try them).
    readonly property bool fxWindows: ivi.available
    // where the flames start: 0.15 g, or half of what the car pulls at this speed if that is less (owner, 2026-11-06: a
    // full pull at 100 km/h+ is only ~0.18 g, and the flames must still show big then)
    readonly property real launchStart: Math.min(0.15, 0.5 * perf.gFull)
    readonly property real launchLevel: launchOn ? Math.max(0.2, Math.min(1, (perf.gLong - launchStart) / Math.max(0.05, 0.9 * perf.gFull - launchStart))) : 0
    // The shake also on hard braking or in a hard turn (owner, 2026-11-06): from 0.30 g, full at 0.50 g, the stronger of
    // the two; no flames. Moving on Performance, with the effect on (Flames switch), as the launch.
    readonly property real jolt: perf.flames && perf.speed > 0 && module === "Performance" && !perfSettings && !preloading && !projShown
                                 && !cameraShown && !callShown
                                 ? Math.max(0, Math.min(1, (Math.max(-perf.gLong, Math.abs(perf.gLat)) - 0.30) / 0.20)) : 0
    readonly property real shakeLevel: Math.max(launchOn ? launchLevel : 0, jolt)
    readonly property bool jolting: jolt > 0
    onJoltingChanged: console.log("performance: brake/turn shake " + (jolting ? "on" : "off"))
    // the flames stream faster with the car's speed (owner, 2026-11-05): 1.3x at 0, 2.3x at 60 km/h, at most 5x
    readonly property real flameRate: Math.min(5, 1.3 + Math.max(0, perf.speed) / 60)
    Connections {
        target: perf
        onChanged: win.launchHot = perf.speed > 0 && perf.gLong > win.launchStart
    }
    onLaunchOnChanged: console.log("performance: launch " + (launchOn ? "on" : "off"))
    // Benchmark on Performance (owner, 2026-11-06: "benchmark effectively while standing still"): the top bar shows the
    // frames drawn per second; a tap on it while standing runs perf's scripted drive (perf.bench: four pulls, one per
    // variant below, braking hard after each, then a hard turn; ~60 s), so the screen, the G-ball and the launch effect
    // run as on a real pull; a tap again stops it. hmi.out logs every second and a summary per phase; a toast shows it.
    readonly property var fxModes: ["all", "no glow", "no flames", "no shake"]
    readonly property string bench: perf.bench
    readonly property string fxNow: bench.indexOf("pull") === 0 ? fxModes[parseInt(bench.substring(4)) - 1] : "all"
    property var benchSums: ({})  // phase -> [seconds moving, effect fps sum, seconds of launch, UI fps sum, ball fps sum]
    function benchTap() {
        if (bench !== "")
            perf.stopBench()
        else if (perf.speed <= 0) {
            benchSums = {}
            perf.startBench()
        }
    }
    function benchName(phase) { return phase.indexOf("pull") === 0 ? phase + " (" + fxModes[parseInt(phase.substring(4)) - 1] + ")" : phase }
    onBenchChanged: {
        if (bench !== "")
            return
        var lines = [], flames = [], ui = 0, ball = 0
        for (var p in benchSums) {
            var t = benchSums[p]
            var fx = t[2] ? Math.round(t[1] / t[2]) : 0
            lines.push(benchName(p) + ": effect " + (t[2] ? fx + " fps" : "-") + ", UI " + Math.round(t[3] / Math.max(1, t[0]))
                       + " fps, ball " + Math.round(t[4] / Math.max(1, t[0])) + " fps (moving)")
            if (p.indexOf("pull") === 0)
                flames.push(t[2] ? fx : "-")
            if (p === "pull1") {
                ui = Math.round(t[3] / Math.max(1, t[0]))
                ball = Math.round(t[4] / Math.max(1, t[0]))
            }
        }
        for (var k = 0; k < lines.length; ++k)
            console.log("bench summary: " + lines[k])
        if (lines.length)
            notify("Benchmark: effect " + flames.join(" / ") + " fps (all / no glow / no flames / no shake), UI " + ui
                   + ", ball " + ball + " fps")
    }
    property int fps: 0  // what the readout shows: the effect windows' rate during a launch, else ours
    // once a second, only while the counter is on (Developer settings): the readout, the bench and the launch log
    Connections {
        target: frameCounter
        onTick: {
            var fx = frameCounter.effect, ui = frameCounter.ui, ball = frameCounter.ball
            win.fps = win.fxWindows && win.launchOn ? fx : ui
            if (win.bench !== "") {
                // averaged over the seconds moving (standing, nothing has to move) and the effect over the launch ones
                var t = win.benchSums[win.bench] || [0, 0, 0, 0, 0], moving = perf.speed > 0 ? 1 : 0
                t = [t[0] + moving, t[1] + (win.launchOn ? fx : 0), t[2] + (win.launchOn ? 1 : 0),
                     t[3] + moving * ui, t[4] + moving * ball]
                var sums = win.benchSums
                sums[win.bench] = t
                win.benchSums = sums
                console.log("bench " + win.benchName(win.bench) + ": effect " + (win.launchOn ? fx : 0) + " fps, UI "
                            + ui + " fps, ball " + ball + " fps, " + Math.round(perf.speed) + " km/h")
            } else if (win.launchOn)
                console.log("performance: " + win.fps + " fps" + (win.fxWindows ? ", UI " + ui + " fps" : ""))
        }
    }
    // The shake: a new random target every 40 ms, up to 1-4 px by shakeLevel, reached in two 20 ms steps (halfway, then
    // there): as fast as before, 50 positions a second (owner, 2026-11-06). On the car each step only moves the windows.
    Timer {
        id: shake
        interval: 20; repeat: true; running: (win.launchOn || win.jolt > 0) && win.fxNow !== "no shake"
        property real fromX: 0
        property real fromY: 0
        property real toX: 0
        property real toY: 0
        property bool half: false  // the next step is the halfway one
        onTriggered: {
            half = !half
            if (half) {
                var a = 1 + 3 * win.shakeLevel
                fromX = toX; fromY = toY
                toX = (Math.random() * 2 - 1) * a; toY = (Math.random() * 2 - 1) * a
            }
            var dx = Math.round(half ? (fromX + toX) / 2 : toX), dy = Math.round(half ? (fromY + toY) / 2 : toY)
            if (win.fxWindows)
                ivi.offset(dx, dy)  // the compositor moves the windows: nothing redraws
            else
                ui.x = dx, ui.y = dy
        }
        onRunningChanged: if (!running) {
            toX = 0; toY = 0; half = false
            ui.x = 0; ui.y = 0
            if (win.fxWindows) ivi.offset(0, 0)
        }
    }
    onFastFramesChanged: frames.animating = fastFrames
    readonly property bool climateOff: car.online && car.active === false
    readonly property bool autoOn: car.online && car.auto === "1"
    readonly property bool acOn: car.online && (car.ac === "0" || car.ac === "1")  // 2 = OFF
    readonly property bool acMaxOn: car.online && car.acMax === "1"
    readonly property bool recircOn: car.online && car.recycling === "1"
    // Fan: "0" = AUTO, "1".."9" = speed 0..8, anything else = no data.
    readonly property int fanSpeed: car.online && car.fanLevel >= 1 && car.fanLevel <= 9 ? car.fanLevel - 1 : -1
    readonly property string fanText: car.online && car.fanLevel === "0" ? "AUTO" : fanSpeed >= 0 ? "" + fanSpeed : "--"

    // Car writes (ADR-0009): only order ids NACHMI_WRITES allows are sent; the rest stay "Not implemented".
    // A press sends (id, 1), the release (id, 0).
    function canWrite(id) { return car.online === true && orders.canWrite(id) }
    function sendOrder(id, value) { if (canWrite(id)) orders.send(id, value) }

    // Set temperature as text: degrees in 0.5 steps, "LO"/"HI" as they are, -1 = off.
    // True when tempText shows a number (the ° sign goes only with numbers, not LO/HI/OFF/--).
    function tempIsNumber(t) { return car.online && !isNaN(parseFloat(t)) && t !== "-1" }
    function tempText(t) { return !car.online || !t ? "--.-" : t === "-1" ? "OFF" : isNaN(parseFloat(t)) ? t : parseFloat(t).toFixed(1) }
    // True when the air distribution includes one of the given EAirFlowDirectionVal codes.
    function airTo(codes) { return car.online && codes.indexOf(parseInt(car.direction)) >= 0 }

    // Units from System settings > Language (src/car/VehicleSettings: distance 573, temperature 1052 = what we wrote to 52)
    readonly property bool miles: typeof vehicle !== "undefined" && vehicle.revision >= 0 && vehicle.raw(573) === 1
    readonly property bool fahrenheit: typeof vehicle !== "undefined" && vehicle.revision >= 0 && vehicle.raw(1052) === 1
    function distance(km) { return Math.round(miles ? km / 1.609344 : km) }
    function temperature(c) { return Math.round(fahrenheit ? c * 9 / 5 + 32 : c) }

    function open(name) { leaveCall(); module = name }
    // Settings and Car open on their hub unless a section is asked for (PhoneScreen: Bluetooth; a pairing request)
    function openSettings(section) { leaveCall(); settingsSection = section; module = "Settings" }
    function openCar(section) { leaveCall(); carSection = section; module = "Car" }
    // the Phone menu ("") or a tab of the phone app: Contacts, Recents, Keypad (modules/Phone)
    function openPhone(section) { leaveCall(); phoneSection = section; module = "Phone" }
    function leaveCall() { if (callShown && callState !== "incoming") callLeft = true }
    // Every control without a function calls this instead of doing anything.
    function notImplemented(what) { notify((what !== "" ? what + ": " : "") + "not implemented yet") }
    function notify(text) {
        toast.text = text
        toast.opacity = 1
        toastTimer.restart()
    }

    // Steering-wheel source / list keys open the Media screen, mute pauses (src/car/WheelKeys; seek is handled in
    // main.cpp); those only with the media player on.
    // The keys under the screen open their menu (src/car/WheelKeys "panel"): Navigation and Phone bring Android Auto or
    // CarPlay back, Apps is Home, Energy is the Energy screen.
    function panelKey(key) {
        var projection = key === "navigation" || key === "phoneMenu"
        if (projection) {
            if (win.phone.carPlay || win.phone.androidAuto === "connected")
                win.phone.show()
            else
                win.notify((key === "navigation" ? "Navigation" : "Phone") + ": connect a phone with Android Auto or CarPlay")
            return
        }
        if (win.projShown)
            win.phone.hide()
        if (key === "climate") win.open("Climate")
        else if (key === "car") win.openCar("")
        else if (key === "energy") win.open("Energy")
        else if (key === "apps") win.open("Home")
        else if (key === "media") win.mediaOn ? win.open("Media") : win.notImplemented("Media")
    }
    readonly property var panelKeys: ["climate", "navigation", "car", "media", "apps", "phoneMenu", "energy"]

    Connections {
        target: typeof wheelKeys === "undefined" ? null : wheelKeys
        onPressed: {
            if (win.preloading)
                return
            if (win.panelKeys.indexOf(key) >= 0)
                return win.panelKey(key)
            if (key === "voice") {  // main.cpp starts the assistant; show the phone so its answer is seen
                if (win.phone.carPlay || win.phone.androidAuto === "connected")
                    win.phone.show()
                else
                    win.notify("Assistant: connect a phone with Android Auto or CarPlay")
                return
            }
            // the phone key with no call (PhoneCalls takes it during one): the projected phone when there is one
            // (owner, 2026-11-08; main.cpp also sends it the call key), else the Phone menu
            if (key === "phone" && win.callState === "") {
                if (win.phone.carPlay || win.phone.androidAuto === "connected")
                    return win.phone.show()
                if (win.projShown)
                    win.phone.hide()
                return win.openPhone("")
            }
            if (!win.mediaOn)
                return
            if (key === "source" || key === "list") {
                if (win.projShown)
                    win.phone.hide()
                win.open("Media")
            } else if (key === "mute") {
                win.route.paused ? win.route.resume() : win.route.pause()
            }
        }
    }

    // A phone asks to pair (src/settings/BluetoothSettings): only we can answer, so System settings > Bluetooth opens
    // with the pairing sheet.
    Connections {
        target: typeof bluetooth === "undefined" ? null : bluetooth
        onPairingRequested: {
            if (win.preloading)
                return
            if (win.projShown)
                win.phone.hide()
            win.openSettings("Bluetooth")
        }
    }

    // Labels only show minutes: looked at every second, so the clock is at most 1 s late, and `now` only changes with
    // the minute (or when the car sets the clock: a jump), so nothing is rebound in between.
    Timer {
        interval: 1000; running: true; repeat: true
        onTriggered: {
            var d = new Date()
            if (d.getMinutes() !== win.now.getMinutes() || Math.abs(d.getTime() - win.now.getTime()) >= 60000)
                win.now = d
        }
    }

    // Startup: Home shows as soon as it has been drawn once (the black startup screen fades onto it) and the vendor
    // daemons start then. Every other module is built behind it, one after the other, without holding up the screen
    // (an asynchronous Loader in `page`), and drawn once under the module on screen, so its first visit is as quick
    // as the next (Qt 5.5 compiles QML and shaders on first use). Built before the car 2026-11-10 they took ~15 s
    // behind a loading bar. A module the driver opens before its turn is built at once (its Loader in `page`).
    property bool preloading: true  // the startup screen is up: no keys, no volume display, no launch
    readonly property var preloadModules: ["Climate", "Media", "Settings", "Car", "Performance", "Energy", "Phone"]
    property int preloadIndex: 0    // modules up to this one (1 = the first of preloadModules) are built or being built
    property bool preloadSeen: false  // the module at preloadIndex was seen ready (logged, drawn once)
    property bool prepared: false   // every module is built
    // the module drawn once under the one on screen ("": none). A module starts nothing while this names it: it
    // reacts to being visible, and this is not a visit.
    property string warming: ""
    property bool warmShown: false  // set after `warming` and cleared before it, so the module never sees a visit
    readonly property double startedAt: Date.now()
    property double preloadAt: 0
    function startupDone() {  // Home's first frame is on the screen
        if (startupFade.running || startup.opacity < 1)
            return
        startupFade.start()  // preloading ends when the startup screen has faded out
        console.log("startup: Home shown after " + (Date.now() - startedAt) + " ms")
        phone.startSources()
        route.start()
        tuner.start()
        media.start()
        if (typeof wheelKeys !== "undefined")
            wheelKeys.start()
    }
    function preloadStep() {  // every 100 ms until every module is built
        warmShown = false
        warming = ""
        if (preloadIndex > 0) {
            var name = preloadModules[preloadIndex - 1], slot = slots.itemAt(preloadIndex)
            if (slot.status === Loader.Loading)
                return
            if (!preloadSeen) {
                preloadSeen = true
                console.log("startup: " + name + " built in " + (Date.now() - preloadAt) + " ms")
                if (slot.status === Loader.Ready && page.current !== name) {  // else the driver opened it: drawn already
                    warming = name
                    warmShown = true
                    return
                }
            }
        }
        if (preloadIndex < preloadModules.length) {
            preloadIndex++  // builds the next module (its Loader in `page` becomes active)
            preloadSeen = false
            preloadAt = Date.now()
            return
        }
        prepared = true
        console.log("startup: screens prepared in " + (Date.now() - startedAt) + " ms")
    }
    Timer { interval: 100; repeat: true; running: !win.preloading && !win.prepared; onTriggered: win.preloadStep() }
    // the first frame; gone after that, so nothing runs per frame
    Loader {
        active: win.preloading
        sourceComponent: Connections {
            target: win
            onFrameSwapped: win.startupDone()
        }
    }

    // Everything of ours; hidden while the reverse camera shows (its picture lies under our transparent window).
    Item {
        id: ui
        width: parent.width; height: parent.height  // not anchored: the launch shake moves x / y
        visible: !win.cameraShown
        Rectangle { width: win.projBehind ? (win.projFull ? 0 : Theme.columnWidth) : parent.width; height: parent.height; color: Theme.background }

        // Top bar: outside temperature, title, clock.
        Item {
            id: topBar
            visible: !(win.projBehind && win.projFull)
            width: parent.width
            height: Theme.topBarHeight
            Row {
                anchors { left: parent.left; leftMargin: 40; verticalCenter: parent.verticalCenter }
                spacing: 6
                Text { id: outside; text: win.car.online && win.car.outsideTemp !== undefined ? win.temperature(win.car.outsideTemp) + "°" : "--°"; font.family: Theme.fontFamily; font.pixelSize: 32; color: Theme.text }
                Text {
                    text: "outside"; anchors.baseline: outside.baseline
                    font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; color: Theme.textDim
                }
            }
            // the frame-rate counter (Developer settings): frames drawn per second, on every screen; not created while off.
            // On Performance a tap while standing runs the benchmark (win.benchTap).
            Loader {
                active: frameCounter.enabled && !win.projBehind
                anchors { right: parent.right; rightMargin: 260; verticalCenter: parent.verticalCenter }
                sourceComponent: Text {
                    text: win.fps + " fps" + (win.bench !== "" ? " · bench " + win.benchName(win.bench) : "")
                    font.family: Theme.fontFamily; font.pixelSize: Theme.fontLabel; font.letterSpacing: 2
                    font.capitalization: Font.AllUppercase; color: Theme.textDim
                    MouseArea {
                        enabled: win.module === "Performance"
                        anchors.centerIn: parent; width: Math.max(parent.width + 40, 140); height: Theme.touchMin
                        onClicked: win.benchTap()
                    }
                }
            }
            // the call pill (design PhoneCallBar) instead of the title while a call goes on behind another screen
            Rectangle {
                id: callPill
                visible: win.callState !== "" && !win.callShown && !win.projShown && !volumeDrawer.visible
                anchors.centerIn: parent
                width: pillRow.width + 50; height: 56; radius: 28
                color: Theme.accentGlow; border.color: Theme.accent; border.width: 1
                Row {
                    id: pillRow
                    anchors.centerIn: parent
                    spacing: 14
                    Icon { name: "call"; size: 26; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: win.callName !== "" ? win.callName : calls.number !== "" ? calls.number : "Call"; font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.text; anchors.verticalCenter: parent.verticalCenter }
                    Text {
                        visible: calls.activeSince > 0
                        text: Math.floor(win.callSeconds / 60) + ":" + (win.callSeconds % 60 < 10 ? "0" : "") + win.callSeconds % 60
                        font.family: Theme.fontFamily; font.pixelSize: 22; color: Theme.textDim; anchors.verticalCenter: parent.verticalCenter
                    }
                }
                MouseArea { anchors.fill: parent; anchors.margins: -8; onClicked: win.callLeft = false }
            }
            Text {
                visible: !callPill.visible && !win.projBehind
                anchors.centerIn: parent
                text: volumeDrawer.visible ? "Volume" : win.module === "Home" ? Qt.formatDate(win.now, "ddd d MMM") : win.module
                font.family: Theme.fontFamily
                font.pixelSize: 22
                font.weight: Font.DemiBold
                font.letterSpacing: 3.5
                font.capitalization: Font.AllUppercase
                color: Theme.accent
            }
            Text {
                visible: !win.projBehind
                anchors { right: parent.right; rightMargin: 40; verticalCenter: parent.verticalCenter }
                text: Qt.formatTime(win.now, "HH:mm")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontClock
                font.letterSpacing: 1.5
                color: Theme.text
            }
        }

        // Left column: home, driver temperature.
        SideColumn {
            id: left
            visible: !(win.projBehind && win.projFull)
            x: Theme.gap
            HmiButton {
                anchors.horizontalCenter: parent.horizontalCenter
                y: (left.topZone - height) / 2
                width: 64; height: 64
                // the whole top zone of the column is its touch area
                touchLeft: (left.width - width) / 2; touchRight: touchLeft; touchTop: y; touchBottom: left.topZone - y - height
                icon: "home"; flat: true
                active: win.module === "Home" && !win.projShown
                onClicked: {
                    if (win.projShown)
                        win.phone.hide()  // back from Android Auto / CarPlay
                    win.open("Home")
                }
            }
            Column {
                id: tempCol
                anchors.horizontalCenter: parent.horizontalCenter
                y: (left.height - height) / 2  // centred in the whole column, level with the fan (owner, 2026-11-01)
                spacing: 4
                // chevrons: the full column width, up to the divider above / down to the one below (the number between
                // stays untouched)
                HmiButton { anchors.horizontalCenter: parent.horizontalCenter; width: 96; height: 56; icon: "chevron-up"; notice: "Temperature"; flat: true; order: 253; caption: false
                            touchLeft: (left.width - width) / 2; touchRight: touchLeft; touchTop: tempCol.y - left.topZone; touchBottom: 2 }
                Item {  // 88 high like the fan's row, so both columns' chevrons line up (owner, 2026-11-01)
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: tempRow.width; height: 88
                    Row {
                        id: tempRow
                        anchors.centerIn: parent
                        Text { text: win.tempText(win.car.tempLeft); font.family: Theme.fontFamily; font.pixelSize: Theme.fontColumn; font.weight: Font.Light; color: Theme.text }
                        Text { visible: win.tempIsNumber(win.car.tempLeft); text: "°"; font.family: Theme.fontFamily; font.pixelSize: 28; color: Theme.textDim }
                    }
                }
                HmiButton { id: tempDown; anchors.horizontalCenter: parent.horizontalCenter; width: 96; height: 56; icon: "chevron-down"; notice: "Temperature"; flat: true; order: 254; caption: false
                            touchLeft: (left.width - width) / 2; touchRight: touchLeft; touchTop: 2
                            touchBottom: left.height - tempCol.y - y - height }
                NotImplemented { anchors.horizontalCenter: parent.horizontalCenter; visible: !win.canWrite(253) }
            }
        }

        // Right column: settings, fan with AUTO and A/C under it (mirrors the left column).
        SideColumn {
            id: right
            visible: !win.projBehind
            x: parent.width - width - Theme.gap
            Column {
                anchors.horizontalCenter: parent.horizontalCenter
                y: (right.topZone - height) / 2
                HmiButton {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 64; height: 64
                    // the whole top zone of the column is its touch area
                    touchLeft: (right.width - width) / 2; touchRight: touchLeft; touchTop: (right.topZone - height) / 2; touchBottom: touchTop
                    icon: "settings"; flat: true
                    active: win.module === "Settings" && !win.projShown
                    onClicked: {
                        if (win.projShown)
                            win.phone.hide()
                        win.openSettings("")
                    }
                }
            }
            Column {
                id: fanCol
                anchors.horizontalCenter: parent.horizontalCenter
                // centred in the whole column height like the temperature; AUTO / A/C hang below it (owner, 2026-11-01)
                y: (right.height - height) / 2
                spacing: 4
                // fan down and AUTO / A/C share the space between them half and half
                readonly property real split: (quickCol.y - fanCol.y - fanDown.y - fanDown.height) / 2
                // as on the left (same height, so the chevrons line up); AUTO and A/C sit below, outside the centring
                HmiButton { anchors.horizontalCenter: parent.horizontalCenter; width: 96; height: 56; icon: "chevron-up"; notice: "Fan"; flat: true; order: 257; caption: false
                            touchLeft: (right.width - width) / 2; touchRight: touchLeft; touchTop: fanCol.y - right.topZone; touchBottom: 2 }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 14
                    Icon { name: "fan"; size: 44; color: Theme.textDim; anchors.verticalCenter: parent.verticalCenter }
                    Text { height: 88; verticalAlignment: Text.AlignVCenter; text: win.fanText; font.family: Theme.fontFamily; font.pixelSize: win.fanText === "AUTO" ? 44 : Theme.fontColumn; font.weight: Font.Light; color: Theme.text }
                }
                HmiButton { id: fanDown; anchors.horizontalCenter: parent.horizontalCenter; width: 96; height: 56; icon: "chevron-down"; notice: "Fan"; flat: true; order: 258; caption: false
                            touchLeft: (right.width - width) / 2; touchRight: touchLeft; touchTop: 2; touchBottom: fanCol.split }
                NotImplemented { anchors.horizontalCenter: parent.horizontalCenter; visible: !win.canWrite(257) }
            }
            Column {
                id: quickCol
                anchors { horizontalCenter: parent.horizontalCenter; top: fanCol.bottom; topMargin: 16 }
                Row {
                    id: quickRow
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 8
                    // out to the column's edges, 4px each into the gap between them, down to the column's bottom
                    readonly property real edge: (right.width - width) / 2
                    readonly property real below: right.height - quickCol.y - y - height
                    HmiButton { width: 112; height: 56; text: "AUTO"; fontSize: 20; active: win.autoOn; flat: true; order: 266; caption: false
                                touchLeft: quickRow.edge; touchRight: 4; touchTop: fanCol.split; touchBottom: quickRow.below }
                    HmiButton { width: 112; height: 56; text: "A/C"; fontSize: 20; active: win.acOn; flat: true; order: 265; caption: false
                                touchLeft: 4; touchRight: quickRow.edge; touchTop: fanCol.split; touchBottom: quickRow.below }
                }
                NotImplemented { anchors.horizontalCenter: parent.horizontalCenter; visible: !win.canWrite(266) && !win.canWrite(265) }
            }
        }

        // The modules fill the centre area. Each is built once (Home at start, the others by the startup preload) and
        // kept, only hidden: rebuilding on every visit cost up to 0.6 s on the car (Media; Settings over 1.5 s), keeping
        // costs almost nothing (car values notify only on change, hidden items are not drawn). Modules react to being
        // shown (onVisibleChanged), not to being created. A switch fades the old module out, then fades the new one in
        // while it rises 24px; the animation sets `current`, so it is not bound to win.module.
        Item {  // opacity 0 while the projection's picture is under us (modules keep `visible`, which they react to)
            anchors.fill: parent
            opacity: win.projBehind ? 0 : 1
        Item {
            id: page
            x: Theme.columnWidth
            y: Theme.topBarHeight
            width: parent.width - 2 * Theme.columnWidth
            height: parent.height - Theme.topBarHeight - Theme.gap
            transform: Translate { id: pageShift }
            property string current: ""  // the module on screen; follows win.module when the swap reaches it
            Component.onCompleted: current = win.module
            Connections { target: win; onModuleChanged: pageSwap.restart() }
            Repeater {
                id: slots
                model: ["Home"].concat(win.preloadModules)
                Loader {
                    // drawn once under the module on screen and a black cover (not during a swap: `page` is see-through then)
                    readonly property bool warm: win.warmShown && win.warming === modelData && page.current !== modelData && !pageSwap.running
                    anchors.fill: parent
                    active: index === 0 || win.preloadIndex >= index || win.module === modelData
                    // built in slices between frames; at once when the driver asks for it (also ends a build under way)
                    asynchronous: index > 0 && win.module !== modelData
                    visible: page.current === modelData || warm
                    z: warm ? -2 : 0
                    source: "modules/" + modelData + ".qml"
                }
            }
            Rectangle { anchors.fill: parent; z: -1; color: Theme.background; visible: win.warmShown }
            SequentialAnimation {
                id: pageSwap
                onRunningChanged: win.motion(running)  // large motion: 50 fps while it runs
                NumberAnimation { target: page; property: "opacity"; to: 0; duration: 120; easing.type: Easing.InQuad }
                ScriptAction { script: { page.current = win.module; pageShift.y = 24 } }
                ParallelAnimation {
                    NumberAnimation { target: page; property: "opacity"; to: 1; duration: 220; easing.type: Easing.OutCubic }
                    NumberAnimation { target: pageShift; property: "y"; to: 0; duration: 220; easing.type: Easing.OutCubic }
                }
            }
        }

        }

        // The launch fire over the top bar, the columns and the cards (owner, 2026-11-05): the glow on top of everything,
        // the flames over the glow, inside each column's outline. The call screen and the panels below come over it.
        // (in our window only on the laptop: on the car they are in the effect windows, fxWindow below)
        FlameGlow { column: left; flames: flamesLeft; visible: !win.fxWindows && level > 0.01 && win.fxNow !== "no glow" }
        FlameGlow { column: right; flames: flamesRight; visible: !win.fxWindows && level > 0.01 && win.fxNow !== "no glow" }
        Flames { id: flamesLeft; column: left; level: win.fxWindows ? 0 : win.launchLevel; rate: win.flameRate; colour: perf.flameColour; visible: level > 0.01 && win.fxNow !== "no flames" }
        Flames { id: flamesRight; column: right; level: win.fxWindows ? 0 : win.launchLevel; rate: win.flameRate; colour: perf.flameColour; visible: level > 0.01 && win.fxNow !== "no flames" }
        // The call screen over the centre area (modules/PhoneCall); taps between its cards reach nothing below.
        Item {
            x: page.x; y: page.y; width: page.width; height: page.height
            opacity: win.callShown ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: win.callShown ? 220 : 120; easing.type: win.callShown ? Easing.OutCubic : Easing.InQuad } }
            Rectangle { anchors.fill: parent; color: Theme.background }
            MouseArea { anchors.fill: parent }
            Modules.PhoneCall { anchors.fill: parent; seconds: win.callSeconds }
        }

        // Android Auto / CarPlay (ADR-0011): on the car its own surface lies over this area (main.cpp placeProjection); the left column
        // stays ours. Black here so the bands above and below its picture are quiet; the text is only seen on the laptop.
        Rectangle {
            visible: win.projShown
            x: win.phone.areaX
            width: win.phone.areaWidth
            height: parent.height
            color: win.projBehind ? "transparent" : Theme.background
            Text { visible: !win.projBehind; anchors.centerIn: parent; text: win.phone.carPlay ? "CarPlay" : "Android Auto"; font.family: Theme.fontFamily; font.pixelSize: Theme.fontTitle; color: Theme.textDim }
            MouseArea { anchors.fill: parent }  // nothing under it reacts
        }

        Timer { interval: 10000; running: win.preloading; onTriggered: win.startupDone() }  // if no frame comes
        Rectangle {
            id: startup
            anchors.fill: parent
            visible: win.preloading
            color: Theme.background
            // large motion: fades out onto Home
            NumberAnimation {
                id: startupFade
                target: startup; property: "opacity"; to: 0; duration: 120; easing.type: Easing.InQuad
                onRunningChanged: { win.motion(running); if (!running) win.preloading = false }
            }
            MouseArea { anchors.fill: parent }  // nothing under it reacts yet
        }

        // Volume over the left column for 2 s after the car changes it (knob, steering wheel); not during startup.
        // Its drawer (media, navigation, calls) over the centre area; over Android Auto / CarPlay their picture stays,
        // under our window and dimmed (projBehind).
        MouseArea {  // a tap outside the drawer closes it
            anchors.fill: parent
            visible: volumeDrawer.visible
            onClicked: volumeDrawer.close()
        }
        Rectangle {  // the screen under the drawer, dimmed (design: centre area at 35 %; over a projection all its picture)
            x: Theme.columnWidth
            y: win.projBehind ? 0 : Theme.topBarHeight
            width: win.projBehind ? parent.width - x : parent.width - 2 * Theme.columnWidth
            height: parent.height - y
            color: Theme.background
            opacity: volumeDrawer.opacity * 0.65
            visible: volumeDrawer.visible
        }
        ParkPanel {  // park sensors while the car asks for them and the camera is off (signal 381)
            x: Theme.gap
            shown: typeof camera !== "undefined" && camera.parkDemand && !win.cameraShown
        }
        VolumeDisplay {
            id: volumeDisplay
            x: Theme.gap
            volume: carVolume.shown
            lane: carVolume.lane
            muted: carVolume.muted && carVolume.lane == "media"
            maximum: carVolume.maximum
            drawerOpen: volumeDrawer.visible
            Connections { target: carVolume; onChanged: if (!win.preloading) volumeDisplay.show() }
            // full screen: the picture goes under our window while the volume shows (not while the drawer has it there)
            onShowingChanged: if (win.projFull && !volumeDrawer.visible) win.phone.setBehind(showing)
            onMore: {
                if (volumeDrawer.visible) {
                    volumeDrawer.close()
                    return
                }
                volumeDrawer.projectionWasShown = win.projShown
                if (win.projShown)
                    win.phone.setBehind(true)
                volumeDrawer.open()
            }
        }
        VolumeDrawer {
            id: volumeDrawer
            property bool projectionWasShown: false
            volume: carVolume
            onClosed: if (projectionWasShown) win.phone.setBehind(false)
        }

        Rectangle {
            id: toast
            property alias text: toastText.text
            opacity: 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }  // small motion
            anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 48 }
            width: toastText.implicitWidth + 2 * Theme.gutter
            height: 64
            radius: height / 2
            color: Theme.raised
            border.color: Theme.hairlineStrong
            Text { id: toastText; anchors.centerIn: parent; font.family: Theme.fontFamily; font.pixelSize: Theme.fontControl; color: Theme.text }
            Timer { id: toastTimer; interval: 2500; onTriggered: toast.opacity = 0 }
        }
    }

    // Reverse camera (src/car/ReverseCamera as `camera`, design ReverseCamera): over parkaid's picture.
    ReverseCamera {
        anchors.fill: parent
        visible: win.cameraShown
    }

    // The camera takes the screen from Android Auto / CarPlay for as long as it shows (their sessions stay).
    property bool projectionBeforeCamera: false
    onCameraShownChanged: {
        if (cameraShown && projShown) { projectionBeforeCamera = true; phone.hide() }
        else if (!cameraShown && projectionBeforeCamera) { projectionBeforeCamera = false; phone.show() }
    }

    // Screen off from System settings > Display (the vendor's DARK screen, src/settings/DisplaySettings): the panel is
    // off; a touch, a steering-wheel key or the volume knob wakes it.
    Rectangle {
        anchors.fill: parent
        color: "black"
        visible: typeof display !== "undefined" && display.dark
        MouseArea { anchors.fill: parent; onPressed: display.wake() }
        Connections { target: typeof wheelKeys === "undefined" ? null : wheelKeys; onPressed: if (display.dark) display.wake() }
        Connections { target: typeof carVolume === "undefined" ? null : carVolume; onChanged: if (display.dark) display.wake() }
    }

    // Car switched off (src/car/PowerState): black over everything and no input, before the panel goes off.
    Rectangle {
        anchors.fill: parent
        color: "black"
        visible: typeof carPower !== "undefined" && !carPower.screenOn
        MouseArea { anchors.fill: parent }
        // a projection's surface lies above our window: hide it too
        onVisibleChanged: if (visible && win.projShown) win.phone.hide()
    }

    // The effect windows (fxWindows above): one per side column, 500 x 720 from the screen edge, so the glow reaches the
    // top bar and ~200 px into the cards as in our window. Shown by the compositor only while the flames burn.
    Component {
        id: fxWindow
        Window {
            id: fxw
            property Item column  // the SideColumn in our window it burns over
            property int baseX  // where it sits on the screen
            property string fxId  // its IVI name
            width: 500; height: 720
            color: "transparent"
            Item {  // the column, in this window's coordinates
                id: col
                x: fxw.column.x - fxw.baseX; y: fxw.column.y
                width: fxw.column.width; height: fxw.column.height
                readonly property real radius: fxw.column.radius
            }
            FlameGlow { column: col; flames: fxFlames; visible: level > 0.01 && win.fxNow !== "no glow" }
            Flames {
                id: fxFlames
                column: col; level: win.launchLevel; rate: win.flameRate; colour: perf.flameColour
                visible: level > 0.01 && win.fxNow !== "no flames"
            }
            readonly property bool burning: fxFlames.level > 0.01
            onBurningChanged: ivi.show(fxId, burning)
            Component.onCompleted: { ivi.addWindow(fxw, fxId, baseX, 0, 20); frameCounter.watch(fxw, "effect") }
        }
    }
    Component.onCompleted: {
        frameCounter.watch(win, "ui")  // this window (in a probe run the root object is the probe's)
        if (!fxWindows)
            return
        fxWindow.createObject(win, { column: left, baseX: 0, fxId: "nachmi-fx-l" })
        fxWindow.createObject(win, { column: right, baseX: win.width - 500, fxId: "nachmi-fx-r" })
    }
}
