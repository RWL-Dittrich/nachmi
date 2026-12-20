#!/bin/sh
# CarPlay sessions and the car going off and on (projection/VendorCarPlay: registerDevice, setCarOn, sessionUp) against
# the emulator's daemon, which does what the car's does (notes/projection.md "CarPlay: what the daemon's connect and
# disconnect really do", car 2026-11-24): laptop build, off-screen, private bus.
# 1. iPhone plugged in, car on: named to the daemon at once, the session's video answered, the picture shows.
# 2. Car off and on with that session: no disconnect, and the picture is back at car on.
# 3. A session whose picture comes but whose "connected" does not: taken as connected (the audio session is set up).
# 4. iPhone plugged in while the car is off: the session comes up and its video is answered all the same (on the car
#    an unanswered one cost the picture for the whole boot), and at car on it is shown.
# No disconnect is ever sent, and the daemon never stops asking for the video. About 25 s.
set -e
export NACHMI_BTADDR=02:00:00:00:00:01  # made-up car Bluetooth address, as cp-check.sh: the HMI then gives the daemon its display (ADR-0018)
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
PORT=8821
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"
cleanup() { kill $EP $HP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; rm -rf "$TMP"; }
trap cleanup EXIT
/usr/bin/python3 "$R/tools-src/car-emulator/emulator.py" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "cpconnect-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done
car() { curl -s -X POST -d "{\"action\":\"$1\"}" http://127.0.0.1:$PORT/api/aa >/dev/null; }
DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen "$R/newhmi/build-host/nachmi-hmi" >"$TMP/hmi.log" 2>&1 & HP=$!
sleep 3
car cpplug; sleep 2.5
car ignoff; sleep 2; car ignon; sleep 3
car cpunplug; sleep 1; car cpnostate; car cpplug; sleep 2.5
car cpunplug; sleep 1; car ignoff; sleep 2; car cpplug; sleep 2.5; off_picture=$(grep '^CP picture' "$TMP/emu.log" | tail -1); car ignon; sleep 4
kill $HP; wait $HP 2>/dev/null || true
ok=1
check() { grep -qF -- "$2" "$1" || { echo "missing in $(basename "$1"): $2"; ok=0; }; }
no() { ! grep -qF -- "$2" "$1" || { echo "in $(basename "$1"), must not be: $(grep -F -- "$2" "$1" | head -1)"; ok=0; }; }
check "$TMP/emu.log" "CP connect ipod_"
no "$TMP/emu.log" "CP disconnect"
no "$TMP/emu.log" "CP video dead"
no "$TMP/emu.log" "CP video failed"
no "$TMP/hmi.log" "not taken (3)"
[ "$(grep -c 'carplay: car on: the iPhone.s session is up, showing it' "$TMP/hmi.log")" = 2 ] || { echo "sessions shown at car on: $(grep -c 'session is up, showing it' "$TMP/hmi.log"), want 2"; ok=0; }
check "$TMP/hmi.log" "without a connection state: taken as connected"
check "$TMP/hmi.log" "carplay: connection state 2 (error 0), car off"
[ "$off_picture" = "CP picture on" ] || { echo "the video of a session that came up with the car off: '$off_picture', want it answered (CP picture on)"; ok=0; }
[ "$(grep '^CP picture' "$TMP/emu.log" | tail -1)" = "CP picture on" ] || { echo "after the last car on: $(grep '^CP picture' "$TMP/emu.log" | tail -1), want CP picture on"; ok=0; }
[ "$(grep -c "^CP requestUI ''" "$TMP/emu.log")" -ge 2 ] || { echo "requestUI at car on: $(grep -c "^CP requestUI" "$TMP/emu.log"), want 2 or more"; ok=0; }
if [ $ok = 1 ]; then echo "cpconnect-check: OK"; else grep -E "carplay: (connect|connection|session|no session|car on|video|modes)|without a conn|power: car" "$TMP/hmi.log"; grep "^CP \(connect\|disconnect\|video\|picture\|requestUI\|setVideoActivation\)" "$TMP/emu.log"; echo "cpconnect-check: FAIL"; exit 1; fi
