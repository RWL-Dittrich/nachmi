#!/bin/sh
# CarPlay's video answer (projection/VendorCarPlay) against the emulator's daemon, which has the car daemon's rules
# (tools-src/car-emulator/carplay.py, notes/projection.md "The daemon's video approve, decoded"): an answer within 5 s
# of every video status 1, the approved window kept through a session's end, the video off at every session start.
# After each step the driver must see the picture ("CP picture on" is the emulator's last word on it) and no video
# status may stay unanswered. Laptop build, off-screen. The steps are the cases that left the window empty before
# 2026-11-12 (car: CarPlay area dark for a whole drive):
# 1. the iPhone takes the screen while the reverse camera shows: answered at once, shown when the camera ends;
# 2. it gives the screen back and takes it again at once, the old video's stop arriving after the new take;
# 3. its video comes 1.5 s after it took the screen;
# 4. unplugged while the picture shows and plugged in again (the daemon still holds the approved window);
# 5. car off and on.
set -e
export NACHMI_BTADDR=02:00:00:00:00:01  # made-up car Bluetooth address: the laptop has no conti_pan (ADR-0018)
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
HMI=${NACHMI_HMI:-$R/newhmi/build-host/nachmi-hmi}  # NACHMI_HMI: another build, to see the check fail on it
PORT=8820
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"  # no X: with all checks at once it sometimes failed (BadWindow)
cleanup() { kill $EP $HP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; rm -rf "$TMP"; }
trap cleanup EXIT
NACHMI_MMS_DIR=${NACHMI_MMS_DIR:-$TMP/mms} /usr/bin/python3 "$R/tools-src/car-emulator/emulator.py" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "cpvideo-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done
ctl() { curl -s -X POST -d "{\"key\":\"$1\",\"value\":$2}" http://127.0.0.1:$PORT/api/control >/dev/null; }
aa() { curl -s -X POST -d "{\"action\":\"$1\"}" http://127.0.0.1:$PORT/api/aa >/dev/null; }
DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen NACHMI_STATE=$TMP/s.json \
    timeout 40 "$HMI" "$R/newhmi/qml/main.qml" >"$TMP/hmi.log" 2>&1 & HP=$!
ok=1
check() { grep -qF -- "$2" "$1" || { echo "missing in $(basename "$1"): $2"; ok=0; }; }
picture() {
    last=$(grep "^CP picture" "$TMP/emu.log" | tail -1)
    [ "$last" = "CP picture on" ] || { echo "$1: no picture (${last:-never on})"; ok=0; }
}
sleep 4
ctl reverse 1; sleep 1
aa cpplug; sleep 1.5
check "$TMP/hmi.log" "projection: not shown over the reverse camera"
picture "screen taken under the reverse camera"
ctl reverse 0; sleep 0.5
check "$TMP/hmi.log" "projection: shown after the reverse camera"
aa cpretake; sleep 0.8
picture "screen given back and taken again at once"
aa cpretakeslow; sleep 2.3
picture "video 1.5 s after the take"
aa cpunplug; sleep 0.5; aa cpplug; sleep 1.5
picture "plugged in again"
aa ignoff; sleep 1; aa ignon; sleep 4  # the connect goes 2 s after car on
picture "car off and on"
kill $HP; wait $HP 2>/dev/null || true
grep "^CP video failed" "$TMP/emu.log" | sort | uniq -c | while read n what; do echo "$n x $what"; done >"$TMP/failed"
[ -s "$TMP/failed" ] && { cat "$TMP/failed"; ok=0; }
if [ $ok = 1 ]; then echo "cpvideo-check: OK"; else echo "cpvideo-check: FAIL"; grep "^CP \(connect\|disconnect\|setVideo\|picture\|video\)" "$TMP/emu.log"; grep " carplay: \(connection\|modes\|video\)\| projection: \| camera: o" "$TMP/hmi.log"; exit 1; fi
