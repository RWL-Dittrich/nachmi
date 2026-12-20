// Camera part of camera-check.sh: ReverseCamera (`camera`) against the emulator. camera-check.sh puts the car in
// reverse with two park sensors at 1 s, closes nothing itself; this probe logs, closes at 3 s; the script takes
// reverse out at 4 s and in again at 5 s.
import QtQuick 2.5
import QtQuick.Window 2.2

Window {
    width: 10; height: 10
    function line(s) { console.log("probe: " + s) }
    Timer { interval: 2500; running: true; onTriggered: { line("shown " + camera.shown + " zones " + camera.zones.join(",")); camera.close() } }
    Timer { interval: 3300; running: true; onTriggered: line("after close " + camera.shown) }
    Timer { interval: 6200; running: true; onTriggered: { line("next reverse " + camera.shown); camera.setView(4) } }
    Timer { interval: 7000; running: true; onTriggered: { line("view " + camera.view + " visioPark " + camera.visioPark); Qt.quit() } }
}
