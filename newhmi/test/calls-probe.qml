// Calls part of calls-check.sh: src/phone/PhoneCalls (`calls`) against the emulator's fake TelephonyService. The
// emulator rings (POST /api/aa callin, port from the "port:" argument); answered, muted, a keypad key, hung up; rung
// again and declined.
import QtQuick 2.5
import QtQuick.Window 2.2

Window {
    width: 10; height: 10
    property int step: 0
    function line(s) { console.log("probe: " + s) }
    function emu(action) {
        var port = "8802"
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
            case 0: emu("callrefuse"); break  // the car refuses the call's first route once (2026-11-04): tried again
            case 1: line("idle '" + calls.state + "' phone " + calls.phoneName); emu("callin"); break
            case 2: line("ringing " + calls.state + " " + calls.number); calls.answer(); break
            case 3: line("answered " + calls.state + " since " + (calls.activeSince > 0)); calls.setMuted(true); calls.dtmf("5"); break
            case 4: line("muted " + calls.muted); calls.hangUp(); break
            case 5: line("ended '" + calls.state + "' muted " + calls.muted); emu("callin"); break
            case 6: calls.decline(); break
            case 7: line("declined '" + calls.state + "'"); Qt.quit()
            }
        }
    }
}
