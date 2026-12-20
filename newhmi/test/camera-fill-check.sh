#!/bin/sh
# Reverse camera ground memory (car/CameraFill) against a fake screen (fakefb.py: parkaid's top views with the ground
# moving up as when reversing) and the emulator in reverse. Laptop build, off-screen.
# OUT=<png>: also keep a picture of the whole screen (our window over the fake picture).
set -e
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
PORT=8793
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"
cleanup() { kill $EP $FP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; [ -n "$KEEP" ] && echo "kept $TMP" || rm -rf "$TMP"; }
trap cleanup EXIT
NACHMI_MMS_DIR=$TMP/mms /usr/bin/python3 "$R/tools-src/car-emulator/emulator.py" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "camera-fill-check: FAIL (emulator)"; exit 1; }; sleep 0.2; done
ctl() { curl -s -X POST -d "{\"key\":\"$1\",\"value\":$2}" http://127.0.0.1:$PORT/api/control >/dev/null; }
ctl odsRM 1; ctl odsRR 0; ctl reverse 1  # obstacle behind: the car and its zones on the top view
python3 "$D/fakefb.py" "$TMP/fb.raw" 40 & FP=$!
n=0; until [ -s "$TMP/fb.raw" ]; do n=$((n + 1)); [ $n -gt 50 ] && { echo "camera-fill-check: FAIL (fakefb)"; exit 1; }; sleep 0.1; done
cd "$TMP"
DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=${QPA:-offscreen} NACHMI_STATE=$TMP/s.json NACHMI_FB=$TMP/fb.raw \
    timeout 45 "$R/newhmi/build-host/nachmi-hmi" module:Home delay:16000 out:$TMP/shot.png "$D/shot.qml" >"$TMP/hmi.log" 2>&1 & HP=$!
n=0; until grep -q 'camera: on' "$TMP/hmi.log" 2>/dev/null; do n=$((n + 1)); [ $n -gt 150 ] && break; sleep 0.1; done
sleep 1  # parkaid in zoom (3): the main view from above, so its memory and car run too
dbus-send --session --print-reply --dest=com.contiautomotive.ParkAidService /ParkAidServer com.contiautomotive.ParkAidInterface.setRenderingView byte:3
wait $HP || true
ok=1
for want in "camera: on" "fill: view 0 on" "fill: view 1 on" "shot: saved true"; do
    grep -qF -- "$want" "$TMP/hmi.log" || { echo "missing: $want"; ok=0; }
done
if [ -n "$OUT" ] && [ -f "$TMP/shot.png" ]; then python3 "$D/fakefb.py" "$TMP/fb.raw" 0 composite "$TMP/shot.png" "$OUT"; fi
if [ $ok = 1 ]; then echo "camera-fill-check: OK"; else echo "camera-fill-check: FAIL"; grep "camera\|qml\|shot" "$TMP/hmi.log"; exit 1; fi
