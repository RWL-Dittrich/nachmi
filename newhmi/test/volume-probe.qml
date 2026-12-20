// Volume part of volume-check.sh: the real VolumeDisplay and VolumeDrawer on carVolume, against the emulator's
// AudioManager. volume-check.sh ducks the music once (the car's own jump: no panel), turns the knob up three times at about 1.5 s and mutes once the drawer steps are logged.
import QtQuick 2.5
import QtQuick.Window 2.2
import "../qml/components"

Window {
    id: win
    width: 1920; height: 720
    function motion(running) {}
    function canWrite(id) { return false }
    Component.onCompleted: wheelKeys.start()  // main.qml does it: the knob records for the dead-knob line

    VolumeDisplay { id: display; x: 16; volume: carVolume.shown; lane: carVolume.lane; muted: carVolume.muted && carVolume.lane == "media"; drawerOpen: drawer.visible
        Connections { target: carVolume; onChanged: display.show() } }
    VolumeDrawer { id: drawer; volume: carVolume }
    Connections { target: display; onShowingChanged: console.log("probe: showing " + display.showing + " volume " + carVolume.volume) }

    // the panel 300 ms after the knob's three steps reached 13 (not at a fixed time: with every check running at once the
    // HMI can take long enough to start that the steps come after 3 s)
    Timer { id: shownCheck; interval: 300; onTriggered: console.log("probe: shown " + display.showing + " " + carVolume.volume) }
    property bool shownChecked: false
    Connections { target: carVolume; onVolumeChanged: if (carVolume.volume === 13 && !shownChecked) { shownChecked = true; shownCheck.start() } }
    Timer { interval: 5000; running: true; onTriggered: { console.log("probe: hidden " + !display.showing); drawer.open() } }
    Timer { interval: 5800; running: true; onTriggered: {
        console.log("probe: drawer " + drawer.visible + " media " + carVolume.media + " navigation " + carVolume.navigation + " calls " + carVolume.calls)
        carVolume.step("navigation", 1); carVolume.step("calls", -1) } }
    Timer { interval: 6600; running: true; onTriggered: console.log("probe: after steps navigation " + carVolume.navigation + " calls " + carVolume.calls + " panel " + display.lane + " " + display.volume) }
    Timer { interval: 7600; running: true; onTriggered: console.log("probe: muted " + carVolume.muted + " shown " + display.showing + " panel " + display.lane) }
    Timer { interval: 16000; running: true; onTriggered: { console.log("probe: drawer closed by itself " + !drawer.visible); Qt.quit() } }
}
