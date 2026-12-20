#!/bin/sh
# Android Auto & CarPlay size (design SettingsDisplay; src/projection/ProjectionScreen, OwnAndroidAuto, VendorCarPlay)
# against the emulator's fake CarPlay daemon and a key FIFO standing in for nachmi-aa: laptop build, off-screen. The
# stored size "both" reaches both at start (nachmi-aa "size 1344", CarPlay's display 1344x720); "full" while CarPlay
# runs sends "size 1920", the 1920x720 display, and ends the session, which connects again; the size is stored.
set -e
export NACHMI_BTADDR=02:00:00:00:00:01  # made-up car Bluetooth address: the laptop has no conti_pan (ADR-0018)
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
PORT=8818
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"
cleanup() { [ -n "$KEEP" ] && cp "$TMP"/*.log "$KEEP"/; kill $EP $KP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; rm -rf "$TMP"; }
trap cleanup EXIT
NACHMI_MMS_DIR=$TMP/mms /usr/bin/python3 "$R/tools-src/car-emulator/emulator.py" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "projsize-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done
mkfifo "$TMP/keys"; sh -c 'exec 3<>"$1"; exec cat <&3' _ "$TMP/keys" >"$TMP/keys.txt" & KP=$!  # as nachmi-aa: never EOF
echo '{"projectionSize": "both"}' >"$TMP/system.json"
DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen NACHMI_STATE=$TMP/sound.json NACHMI_AA_KEYS=$TMP/keys \
    timeout 30 "$R/newhmi/build-host/nachmi-hmi" port:$PORT "$D/projsize-probe.qml" >"$TMP/hmi.log" 2>&1 || true
ok=1
check() { grep -qF -- "$2" "$1" || { echo "missing in $(basename "$1"): $2"; ok=0; }; }
for want in "probe: stored both" "probe: carplay true area 288 1344" "projection: size full (1920x720)" \
            "carplay: size 1920: for the iPhone's next session (plug it in again)" "probe: after full: carplay true area 0 1920" "probe: size full"; do
    check "$TMP/hmi.log" "$want"
done
check "$TMP/emu.log" "CP setClientProperties 1344x720 px"
check "$TMP/emu.log" "CP setClientProperties 1920x720 px"
! grep -q "^CP disconnect" "$TMP/emu.log" || { echo "a disconnect was sent to the CarPlay daemon (it ends nothing, car 2026-11-24)"; ok=0; }
[ "$(grep -c '^CP connect ' "$TMP/emu.log")" = 1 ] || { echo "CarPlay connects: $(grep -c '^CP connect ' "$TMP/emu.log"), want 1 (the new size is for the next session)"; ok=0; }
[ "$(tr '\n' ' ' <"$TMP/keys.txt" | grep -o 'size [0-9]*' | tr '\n' ' ')" = "size 1344 size 1920 " ] || { echo "nachmi-aa keys: $(tr '\n' ' ' <"$TMP/keys.txt")"; ok=0; }
grep -q '"projectionSize": *"full"' "$TMP/system.json" || { echo "not stored: $(cat "$TMP/system.json")"; ok=0; }
if [ $ok = 1 ]; then echo "projsize-check: OK"; else echo "projsize-check: FAIL"; grep "^CP \|CARPLAY" "$TMP/emu.log" | tail -20; grep "probe:\|projection:\|carplay:" "$TMP/hmi.log"; exit 1; fi
