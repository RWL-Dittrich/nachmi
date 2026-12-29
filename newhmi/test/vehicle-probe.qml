// Vehicle part of vehicle-check.sh: VehicleSettings (`vehicle`) against the emulator's Sensor Framework, with
// NACHMI_WRITES=86,54. Mirror folding (inverted: the car's byte means no folding) written and confirmed by the car; keyless entry refused (not allowed);
// mirror folding out of range refused. Tyres (NACHMI_WRITES also 77): states read; the reset refused while moving,
// sent once the shell has set the speed to 0, and answered by the car (664 learning, 602 changed). Automatic high beam
// (when 120 may be written): a tap is a press and a release of 120, and the car (emulator) toggles 626.
import QtQuick 2.5
import QtQuick.Window 2.2

Window {
    width: 10; height: 10
    property int step: 0
    property bool resetSent: false
    // every setting the car takes over with 54 = 1, but the mirrors (610) this probe writes
    function rest() {
        var o = []
        for (var i = 577; i <= 612; ++i) if (i !== 578 && i !== 602 && i !== 610) o.push(vehicle.raw(i))
        return o.concat([vehicle.raw(665), vehicle.raw(668)]).join(",")
    }
    property string before
    function line(s) { console.log("probe: " + s) }
    Timer {
        interval: 700; repeat: true; running: true
        onTriggered: {
            switch (step++) {
            case 1: line("menu " + vehicle.raw(517) + vehicle.raw(578) + " mirrors " + vehicle.raw(610) + " present " + vehicle.raw(553)
                         + " can " + vehicle.canWrite("mirrors") + " " + vehicle.canWrite("keyless"))
                    // inverted (the car's 610 = 1 means no folding): switching folding off sends 86 = 1
                    before = rest(); line("privacy " + vehicle.raw(668) + " collision " + vehicle.raw(599))
                    vehicle.write("mirrors", 0); line("pending right after the tap " + vehicle.pending("mirrors"))
                    if (vehicle.canWrite("smartBeam")) vehicle.write("smartBeam", 1)  // a key: pressed, then released
                    break
            case 2: line("mirrors now " + vehicle.raw(610) + " shown " + vehicle.raw(2610) + " pending " + vehicle.pending("mirrors"))
                    line("other settings kept " + (rest() === before) + (rest() === before ? "" : " " + before + " -> " + rest()))
                    line("smartBeam now " + vehicle.raw(626) + " pending " + vehicle.pending("smartBeam"))
                    vehicle.write("keyless", 0); vehicle.write("mirrors", 5); break
            case 3: line("keyless still " + vehicle.raw(612))
                    line("tyres " + vehicle.raw(543) + vehicle.raw(539) + vehicle.raw(664) + " wheels " + vehicle.raw(660) + " " + vehicle.raw(661)
                         + " " + vehicle.raw(662) + " " + vehicle.raw(663) + " writable " + vehicle.tyreWritable + " stopped " + vehicle.stopped)
                    vehicle.resetTyres(); break
            default:
                if (!resetSent && vehicle.stopped) {
                    vehicle.resetTyres(); resetSent = true; line("reset state " + vehicle.tyreReset)
                } else if (resetSent && vehicle.tyreReset === 0) {
                    line("after reset general " + vehicle.raw(664) + " answer " + vehicle.raw(602)); Qt.quit()
                } else if (step > 25) {
                    line("gave up: stopped " + vehicle.stopped + " reset " + vehicle.tyreReset); Qt.quit()
                }
            }
        }
    }
}
