// Logs what main.cpp read from the (emulated) Sensor Framework, then quits. Used by test/climate-check.sh.
import QtQuick 2.5
import QtQuick.Window 2.2
Window {
    // frame rate (ADR-0002): two animations 100 ms apart must give one switch to 50 fps and one back, 500 ms later
    Timer { interval: 1000; running: true; onTriggered: frameRate.animating = true }
    Timer { interval: 1100; running: true; onTriggered: frameRate.animating = false }
    Timer { interval: 1200; running: true; onTriggered: frameRate.animating = true }
    Timer { interval: 1300; running: true; onTriggered: frameRate.animating = false }
    // presses as HmiButton sends them: recirculation down/up (the emulated car toggles it on), then an id that is
    // not an order; then a second press toggles it off again; the values are logged after that
    Timer { interval: 2500; running: true; onTriggered: { carOrders.send(262, 1); carOrders.send(262, 0); carOrders.send(999, 1) } }
    // a second press 1.8 s later, held 0.4 s: the first press's 2 s auto-release timer must not cut it short
    Timer { interval: 4300; running: true; onTriggered: carOrders.send(262, 1) }
    Timer { interval: 4700; running: true; onTriggered: carOrders.send(262, 0) }
    Timer {
        interval: 5700; running: true
        onTriggered: {
            console.log("online", carData.online, "tempLeft", carData.tempLeft, "fan", carData.fanLevel, "dir", carData.direction,
                        "auto", carData.auto, "ac", carData.ac, "acMax", carData.acMax, "recycling", carData.recycling,
                        "active", carData.active, "seatHeatLeft", carData.seatHeatLeft,
                        "outside", carData.outsideTemp, "soc", carData.soc, "range", carData.range)
            Qt.quit()
        }
    }
}
