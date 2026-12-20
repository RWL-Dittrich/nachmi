#!/bin/sh
# Reverse camera (car/ReverseCamera; notes/reverse-camera.md) against the emulator: signal 483, the park sensors
# 375-380 and the fake parkaid (close, view). Laptop build, off-screen.
set -e
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
PORT=8790
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"  # no X: with all checks at once it sometimes failed (BadWindow)
cleanup() { kill $EP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; rm -rf "$TMP"; }
trap cleanup EXIT
NACHMI_MMS_DIR=$TMP/mms /usr/bin/python3 "$R/tools-src/car-emulator/emulator.py" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "camera-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done
ctl() { curl -s -X POST -d "{\"key\":\"$1\",\"value\":$2}" http://127.0.0.1:$PORT/api/control >/dev/null; }
DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen NACHMI_STATE=$TMP/s.json \
    timeout 30 "$R/newhmi/build-host/nachmi-hmi" "$D/camera-probe.qml" >"$TMP/hmi.log" 2>&1 & HP=$!
sleep 1; ctl odsRM 1; ctl odsRL 0; ctl reverse 1
sleep 3; ctl reverse 0
sleep 1; ctl reverse 1
wait $HP || true
ok=1
check() { grep -qF -- "$2" "$1" || { echo "missing in $(basename "$1"): $2"; ok=0; }; }
for want in "probe: shown true zones 0,1,-1,-1,-1,-1" "probe: after close false" "probe: next reverse true" "probe: view 4 visioPark true" "camera: on"; do
    check "$TMP/hmi.log" "$want"
done
check "$TMP/emu.log" "PARKAID setRenderingState False"
check "$TMP/emu.log" "PARKAID setRenderingView 4"
if [ $ok = 1 ]; then echo "camera-check: OK"; else echo "camera-check: FAIL"; grep "^PARKAID" "$TMP/emu.log"; grep "probe:\|camera:\|qml" "$TMP/hmi.log"; exit 1; fi
