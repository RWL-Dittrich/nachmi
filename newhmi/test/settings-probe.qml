// System settings part of settings-check.sh: DateTimeSettings (`dateTime`), DisplaySettings (`display`) and
// BluetoothSettings (`bluetooth`) against the emulator's fake CarInfo, DisplayManager and Bluetooth manager
// (tools-src/car-emulator/syssettings.py); through VehicleSettings the units, the ambient colour and delayed charging
// (NACHMI_WRITES=49,52,54,163,165,215,216).
import QtQuick 2.5
import QtQuick.Window 2.2

Window {
    width: 10; height: 10
    property int step: 0
    function line(s) { console.log("probe: " + s) }
    function phones() { return bluetooth.devices.map(function(d) { return d.name + (d.calls ? "+calls" : "") + (d.music ? "+music" : "") }).join(",") }
    Timer {
        interval: 500; repeat: true; running: true
        onTriggered: {
            switch (step++) {
            case 0: dateTime.refresh(); display.refresh(); bluetooth.refresh(); break
            case 1: line("time gps " + dateTime.gps + " h24 " + dateTime.hour24 + " format " + dateTime.dateFormat + " zone " + dateTime.zoneMinutes)
                    dateTime.setTime(2026, 11, 1, 14, 32); dateTime.setGps(false); break
            case 2: line("gps now " + dateTime.gps); dateTime.setTime(2026, 11, 1, 14, 32); dateTime.setHour24(false); dateTime.setDateFormat(2); break
            case 3: line("format h24 " + dateTime.hour24 + " date " + dateTime.dateFormat); dateTime.setZone(120); break
            case 4: line("zone " + dateTime.zoneMinutes); dateTime.setSummer(true); break
            case 5: line("summer " + dateTime.summer + " zone " + dateTime.zoneMinutes)
                    line("display " + display.available + " brightness " + display.brightness + " night " + display.night); display.setBrightness(4); break
            case 6: line("brightness now " + display.brightness); display.screenOff(); break
            case 7: line("dark " + display.dark); display.wake(); break
            case 8: line("dark after wake " + display.dark + " host " + bluetooth.hostName); line("phones " + phones())
                    bluetooth.connectPhone(bluetooth.devices[1].address); break
            case 9: break
            case 10: line("after connect " + phones()); bluetooth.setProfile(bluetooth.devices[1].address, "music", false); break
            case 11: break
            case 12: line("after music off " + phones()); bluetooth.forget(bluetooth.devices[2].address); break
            case 13: line("after forget " + bluetooth.devices.length); break  // settings-check.sh asks the fake phone to pair now
            case 14: break
            case 15: line("pairing " + bluetooth.pairing.name + " " + bluetooth.pairing.pin); bluetooth.answerPairing(true); break
            case 16: line("pair result " + bluetooth.pairResult + " phones " + bluetooth.devices.length)
                    line("units can " + vehicle.canWrite("distance") + vehicle.canWrite("consumption") + vehicle.canWrite("temperature"))
                    vehicle.write("distance", 1); vehicle.write("temperature", 1); vehicle.write("consumption", 1); break
            case 17: break
            case 18: line("units distance " + vehicle.raw(573) + " temperature " + vehicle.raw(1052) + " consumption " + vehicle.raw(574))
                     line("ambient colour " + vehicle.raw(665) + " charge " + vehicle.chargeDelayed + " " + vehicle.chargeStart)
                     vehicle.write("ambientColour", 5); vehicle.setCharging(true, 6 * 60 + 15); break
            case 19: break
            case 20: line("ambient colour now " + vehicle.raw(665) + " charge start " + vehicle.chargeStart); vehicle.setCharging(false, 6 * 60 + 15); break
            case 21: break
            case 22: line("charge delayed " + vehicle.chargeDelayed)
                     var was = vehicle.raw(668); vehicle.write("privacy", 0); line("privacy " + was + " pending " + vehicle.pending("privacy")); break
            case 23: break
            case 24: line("privacy now " + vehicle.raw(668) + " ambient colour " + vehicle.raw(665)); Qt.quit()
            }
        }
    }
}
