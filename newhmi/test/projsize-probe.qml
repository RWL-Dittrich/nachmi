// Projection size part of projsize-check.sh (design SettingsDisplay; src/projection/ProjectionScreen `size`): starts
// the sources with the stored size "both", plugs the fake iPhone (port from the "port:" argument), then switches to
// "full" while CarPlay runs: it must reconnect at the new size.
import QtQuick 2.5
import QtQuick.Window 2.2

Window {
    width: 10; height: 10
    property int step: 0
    function line(s) { console.log("probe: " + s) }
    function emu(action) {
        var port = "8818"
        for (var i = 0; i < Qt.application.arguments.length; ++i)
            if (Qt.application.arguments[i].indexOf("port:") === 0) port = Qt.application.arguments[i].substring(5)
        var x = new XMLHttpRequest()
        x.open("POST", "http://127.0.0.1:" + port + "/api/aa")
        x.send(JSON.stringify({ action: action }))
    }
    Timer {
        interval: 700; repeat: true; running: true
        onTriggered: {
            switch (step++) {
            case 0: line("stored " + projection.size); projection.startSources(); break
            case 2: emu("cpplug"); break
            case 5: line("carplay " + projection.carPlay + " area " + projection.areaX + " " + projection.areaWidth)
                    projection.size = "full"; break
            case 9: line("after full: carplay " + projection.carPlay + " area " + projection.areaX + " " + projection.areaWidth)
                    projection.size = "nonsense"; break
            case 10: line("size " + projection.size); Qt.quit()
            }
        }
    }
}
