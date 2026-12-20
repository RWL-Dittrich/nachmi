// Part of perf-check.sh: the Performance data (`perf`, src/car/Performance) against the emulator's scripted launch
// (emulator.py drive_thread). Turns the fast polling on, logs the stored bests at start and the result 1 s after the run ends, then quits.
import QtQuick 2.5
import QtQuick.Window 2.2

Window {
    width: 10; height: 10
    function line(s) { console.log("probe: " + s) }
    Component.onCompleted: perf.active = true
    property bool sawCircle: false
    Connections { target: perf; onChanged: if (perf.lateral) sawCircle = true }
    Timer { interval: 6000; running: true; onTriggered: line("mid " + perf.state + " live " + perf.times[1].live) }
    function best() { line("best " + perf.times.map(function (r) { return r.best.toFixed(2) }).join(",")) }
    Timer { interval: 500; running: true; onTriggered: best() }
    // the second run (killed at 4 s; it starts with the first run's bests): the settings page's choices and resets
    // (PerformanceSettings), kept for the third run
    Timer {
        interval: 3000; running: true
        onTriggered: {
            if (perf.times[0].best < 0)
                return
            perf.flameColour = 2
            perf.meter = 2
            perf.resetTimes()
            perf.resetCalibration()
            line("after reset " + perf.times.map(function (r) { return r.best.toFixed(2) }).join(",")
                 + " peak " + perf.peaks.accel + " colour " + perf.flameColour + " meter " + perf.meter + " flames " + perf.flames)
        }
    }
    Timer {
        interval: 1000; running: perf.state === "done"
        onTriggered: {
            var p = perf.peaks
            line("end " + perf.state + " lateral " + sawCircle + " left " + (p.left > 0.4) + " right " + (p.right < 0.05)
                 + " accel " + (Math.abs(p.accel - 0.354) < 0.02) + " brake " + (p.brake > 0.7))
            best()
            Qt.quit()
        }
    }
}
