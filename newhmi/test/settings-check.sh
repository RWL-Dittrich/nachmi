#!/bin/sh
# System settings (src/settings/: date and time, display, Bluetooth; the units in src/car/VehicleSettings) against the
# emulator's fake CarInfo, DisplayManager and Bluetooth manager (tools-src/car-emulator/syssettings.py): laptop build,
# off-screen, private D-Bus session bus as the system bus. Units, ambient colour and delayed
# charging with NACHMI_WRITES=49,52,54,163,165,215,216 (consumption 50 refused).
set -e
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
PORT=8805
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"
cleanup() { [ -n "$KEEP" ] && cp "$TMP"/*.log "$KEEP"/; kill $EP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; rm -rf "$TMP"; }
trap cleanup EXIT
NACHMI_MMS_DIR=$TMP/mms /usr/bin/python3 "$R/tools-src/car-emulator/emulator.py" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "settings-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done
# the fake phone asks to pair once the probe has forgotten a phone (it then waits two steps)
(n=0; until grep -q "probe: after forget" "$TMP/hmi.log" 2>/dev/null || [ $n -gt 600 ]; do n=$((n + 1)); sleep 0.1; done
 curl -s -X POST -d '{"action":"btpair"}' http://127.0.0.1:$PORT/api/aa >/dev/null) &
DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen NACHMI_STATE=$TMP/sound.json NACHMI_WRITES=49,52,54,163,165,215,216 \
    timeout 60 "$R/newhmi/build-host/nachmi-hmi" "$D/settings-probe.qml" >"$TMP/hmi.log" 2>&1 || true
ok=1
check() { grep -qF -- "$2" "$1" || { echo "missing in $(basename "$1"): $2"; ok=0; }; }
for want in "probe: time gps true h24 true format 0 zone 60" "datetime: time not set: it comes from GPS" "probe: gps now false" \
            "probe: format h24 false date 2" "probe: zone 120" "probe: summer true zone 120" \
            "probe: display true brightness 7 night false" "probe: brightness now 4" "probe: dark true" "probe: dark after wake false host PEUGEOT 208" \
            "probe: phones Pixel 8+calls+music,iPhone 13,Galaxy A54" "probe: after connect Pixel 8+music,iPhone 13+calls+music,Galaxy A54" \
            "probe: after music off Pixel 8+music,iPhone 13+calls,Galaxy A54" "probe: after forget 2" "probe: pairing Galaxy S24 482913" \
            "probe: pair result paired phones 3" "probe: units can truefalsetrue" "probe: units distance 1 temperature 1 consumption 0" \
            "probe: ambient colour 1 charge true 1410" "probe: ambient colour now 5 charge start 375" "probe: charge delayed false" "probe: privacy 2 pending 0" "probe: privacy now 0 ambient colour 5"; do
    check "$TMP/hmi.log" "$want"
done
for want in "CARINFO SetTime 2026 11 1 14 32 0" "CARINFO SetGpsSynchro 0" "CARINFO SetDisplayFormat 0 2 0" "CARINFO SetTimeZone 2 0" \
            "CARINFO SetTimeZone 3 0" "DISPLAY SetHMIBacklight 4" "DISPLAY SetHMIDarkMode 1" "DISPLAY SetHMIDarkMode 0" \
            "BT Connect" "BT Disconnect" "BT RemoveDevice" "BT AcceptPasskey d0c1b2a39484 1" "PARAM 49=01 54=01" "PARAM 52=01 54=01" "PARAM 163=05 54=01" "PARAM 165=00 54=01" "PARAM 216=0177 215=01" "PARAM 216=0177 215=00"; do
    check "$TMP/emu.log" "$want"
done
grep -q "summerTime" "$TMP/system.json" 2>/dev/null || { echo "summer time not stored"; ok=0; }
if [ $ok = 1 ]; then echo "settings-check: OK"; else echo "settings-check: FAIL"; grep "CARINFO\|DISPLAY\|BT \|PARAM" "$TMP/emu.log"; grep "probe:\|datetime:\|display:\|bluetooth:\|qml" "$TMP/hmi.log"; exit 1; fi
