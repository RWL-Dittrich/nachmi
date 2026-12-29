#!/bin/sh
# Vehicle settings (car/VehicleSettings, the Vehicle tab; notes/car-settings.md) against the emulator's Sensor
# Framework, which answers a settings write by changing the read id: laptop build, off-screen.
set -e
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
PORT=8791
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"  # no X: with all checks at once it sometimes failed (BadWindow)
cleanup() { kill $EP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; rm -rf "$TMP"; }
trap cleanup EXIT
NACHMI_MMS_DIR=$TMP/mms /usr/bin/python3 "$R/tools-src/car-emulator/emulator.py" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "vehicle-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done
raw() { curl -s -X POST -d "{\"id\": $1, \"hex\": \"$2\"}" http://127.0.0.1:$PORT/api/raw >/dev/null; }
raw 368 0500; raw 662 02  # moving; rear left low
(sleep 3; raw 368 0000) &  # stopped: the tyre reset may go out
DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen NACHMI_WRITES=86,54,77 NACHMI_STATE=$TMP/s.json \
    timeout 30 "$R/newhmi/build-host/nachmi-hmi" "$D/vehicle-probe.qml" >"$TMP/hmi.log" 2>&1 || true
ok=1
check() { grep -qF -- "$2" "$1" || { echo "missing in $(basename "$1"): $2"; ok=0; }; }
for want in "vehicle: settings writable: mirrors" "probe: menu 11 mirrors 0 present 1 can true false" "probe: pending right after the tap 0" "probe: mirrors now 1 shown 0 pending -1" "probe: other settings kept true" \
            "vehicle: keyless=0 not sent" "vehicle: mirrors=5 not sent" "probe: keyless still 1" \
            "vehicle: settings writable: mirrors, tyre reset" "probe: tyres 117 wheels 16 16 2 16 writable true stopped false" \
            "vehicle: tyre reset not sent (writes 1, present 1, stopped 0, waiting 0)" "probe: reset state 1" \
            "vehicle: tyre reset: the car answered (602 = 1, 664 = 4)" "probe: after reset general 4 answer 1"; do
    check "$TMP/hmi.log" "$want"
done
check "$TMP/emu.log" "PARAM 86=01 54=01"
check "$TMP/emu.log" "PARAM 77=01 54=01"
# a car without the settings reset (539 = 0): the push 128, pressed and released
# and the automatic high beam key (120): a tap presses and releases it, the car toggles 626
raw 539 00; raw 664 07; raw 626 00
DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen NACHMI_WRITES=128,120 NACHMI_STATE=$TMP/s.json \
    timeout 30 "$R/newhmi/build-host/nachmi-hmi" "$D/vehicle-probe.qml" >"$TMP/push.log" 2>&1 || true
for want in "vehicle: tyre reset: push pressed (128=1) sent" \
            "vehicle: tyre reset: push released (128=0) sent" "vehicle: tyre reset: the car answered" \
            "vehicle: smartBeam=1 (write 120 pressed) sent" "vehicle: smartBeam: released (120=0) sent" "probe: smartBeam now 1 pending -1"; do
    check "$TMP/push.log" "$want"
done
# the probe resets twice in this run (at its start and at step 3): each a press and a release
[ "$(grep '^ORDER 128' "$TMP/emu.log" | cut -d' ' -f3 | tr -d '\n')" = 1010 ] || { echo "ORDER 128: want 1 0 1 0"; ok=0; }
[ "$(grep '^ORDER 120' "$TMP/emu.log" | cut -d' ' -f3 | tr -d '\n')" = 10 ] || { echo "ORDER 120: want 1 0"; ok=0; }
[ "$(grep -c '^PARAM' "$TMP/emu.log")" = 2 ] || { echo "PARAM writes: $(grep -c '^PARAM' "$TMP/emu.log"), want 2"; ok=0; }
if [ $ok = 1 ]; then echo "vehicle-check: OK"; else echo "vehicle-check: FAIL"; grep "^PARAM\|^ORDER" "$TMP/emu.log"; grep "probe:\|vehicle:\|qml" "$TMP/hmi.log" "$TMP/push.log"; exit 1; fi
