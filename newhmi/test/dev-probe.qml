// Developer settings part of dev-check.sh: drives devNetwork like the Settings screen does, then quits (the HMI's
// exit must undo everything: devnet.sh restore).
import QtQuick 2.5
import QtQuick.Window 2.2

Window {
    width: 10; height: 10
    Component.onCompleted: devNetwork.active = true
    function path(name) {
        for (var i = 0; i < devNetwork.networks.length; ++i)
            if (devNetwork.networks[i].name === name) return devNetwork.networks[i].path
        return ""
    }
    Timer { interval: 1500; running: true; onTriggered: devNetwork.join(path("Workshop-5G"), "wrong-pass") }
    Timer { interval: 3000; running: true; onTriggered: { console.log("probe: after wrong password: " + devNetwork.wifiState); devNetwork.join(path("Workshop-5G"), "bluebird-42") } }
    Timer { interval: 4500; running: true; onTriggered: { console.log("probe: joined: " + devNetwork.wifiState + " " + devNetwork.wifiName + " " + devNetwork.wifiAddress); devNetwork.setHotspot(true) } }
    Timer { interval: 6000; running: true; onTriggered: console.log("probe: hotspot " + devNetwork.hotspotName + " / " + devNetwork.hotspotPassword + ", password " + devNetwork.password.length) }
    // dev-check.sh drops the network at 6.5 s and brings it back at 8 s (emulator wifidrop / wifiback)
    Timer { interval: 7500; running: true; onTriggered: console.log("probe: after drop: " + devNetwork.wifiState + " [" + devNetwork.wifiAddress + "]") }
    Timer { interval: 9500; running: true; onTriggered: { console.log("probe: after back: " + devNetwork.wifiState + " " + devNetwork.wifiAddress); Qt.quit() } }
}
