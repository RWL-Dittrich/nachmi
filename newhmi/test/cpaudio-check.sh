#!/bin/sh
# CarPlay audio whose route the car refuses (projection/VendorCarPlay: route, routeFailed, answerWithoutRoute) against
# the emulator, which refuses every CarPlay route while the car is off and whose daemon, as the car's, stops a stream
# it gets no setAudioActivationState for within 5 s and ends the session 5 s later (car 2026-11-30 16:57, 2026-12-04
# 09:59): laptop build, off-screen, private bus.
# 1. Car off, the iPhone starts music and then a call: their routes are refused, the daemon is answered all the same,
#    the session stays. 2. Car on: the call's and the music's routes are made.
# 3. Car off and on with music: the car refuses our route and makes it itself 95 ms later (car 2026-12-04 07:37:44): the
#    next try gets "already there" and that route is taken as ours, so the next car off removes it. About 32 s.
set -e
export NACHMI_BTADDR=02:00:00:00:00:01  # made-up car Bluetooth address, as cp-check.sh (ADR-0018)
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
PORT=8822
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"
cleanup() { kill $EP $HP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; [ -n "$KEEP_TMP" ] || rm -rf "$TMP"; }
trap cleanup EXIT
/usr/bin/python3 "$R/tools-src/car-emulator/emulator.py" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "cpaudio-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done
car() { curl -s -X POST -d "{\"action\":\"$1\"}" http://127.0.0.1:$PORT/api/aa >/dev/null; }
DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen "$R/newhmi/build-host/nachmi-hmi" >"$TMP/hmi.log" 2>&1 & HP=$!
sleep 3
car cpplug; sleep 2.5                                  # music plays, routed
car ignoff; sleep 1; car cpmusicstop; car cpmusic; sleep 6  # 1. music again with the car off
car cpcall; sleep 7                                    #    and a call
car ignon; sleep 2                                     # 2.
car cpcallend; sleep 1
car ignoff; sleep 1.5; car cprace; car ignon; sleep 3.5  # 3.
car ignoff; sleep 1
kill $HP; wait $HP 2>/dev/null || true
ok=1
check() { grep -qF -- "$2" "$1" || { echo "missing in $(basename "$1"): $2"; ok=0; }; }
no() { ! grep -qF -- "$2" "$1" || { echo "in $(basename "$1"), must not be: $(grep -F -- "$2" "$1" | head -1)"; ok=0; }; }
no "$TMP/emu.log" "CP audio failed"
no "$TMP/emu.log" "CP session dropped"
check "$TMP/hmi.log" "carplay: audio route 35->1 not made (try 1, car off): trying again at car on"
check "$TMP/hmi.log" "carplay: dipo_media: answering the daemon without a route"
check "$TMP/hmi.log" "carplay: dipo_phone: answering the daemon without a route"
check "$TMP/hmi.log" "carplay: audio route 17->44 not made (try 1, car off)"
check "$TMP/hmi.log" "carplay: car on: dipo_phone plays"
check "$TMP/hmi.log" "carplay: audio route 36->3: connection"
check "$TMP/hmi.log" "carplay: audio route 17->44: connection"
check "$TMP/hmi.log" "  dipo_phone ran"
check "$TMP/hmi.log" "carplay: audio route 35->1 not made (try 1): trying again in 1 s"
check "$TMP/hmi.log" "carplay: audio route 35->1 is there already as connection 6: taken as ours"
[ "$(grep -c 'carplay: audio route 6 disconnected' "$TMP/hmi.log")" -ge 2 ] || { echo "routes 35->1 removed at car off: $(grep -c 'carplay: audio route 6 disconnected' "$TMP/hmi.log"), want 2 or more (the adopted one too)"; ok=0; }
[ "$(grep -c 'carplay: connection state 2' "$TMP/hmi.log")" = 1 ] || { echo "sessions: $(grep -c 'carplay: connection state 2' "$TMP/hmi.log"), want 1"; ok=0; }
if [ $ok = 1 ]; then echo "cpaudio-check: OK"; else grep -E "carplay: (audio|car on|connection|session|dipo_)|  dipo_|power: car" "$TMP/hmi.log"; grep "^CP \(audio\|session\|setAudio\)\|AudioManager.Connect" "$TMP/emu.log"; echo "cpaudio-check: FAIL"; exit 1; fi
