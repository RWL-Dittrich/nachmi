#!/bin/sh
# A screenshot of the laptop HMI (newhmi/build-host, newhmi/test/shot.qml) against its own car emulator, for comparing
# a screen with its design-system preview (scripts/ds-render.py). Own emulator port and private bus, so several can
# run at once. Needs the WSLg display (the off-screen platform draws nothing here).
# usage: scripts/ds-shot.sh <port> <out.png> [shot.qml arguments: module:Settings tab:Bluetooth delay:4000 ...]
#   DS_HOOK   a shell snippet run 2 s after the HMI started, with PORT set: e.g.
#             DS_HOOK='curl -s -X POST -d "{\"action\":\"cpplug\"}" http://127.0.0.1:$PORT/api/aa'
#   DS_PRESET an emulator preset (tools-src/car-emulator/presets/<name>.json)
#   other environment (NACHMI_LOGS, NACHMI_STATE ...) goes to the HMI as it is
PORT=$1; OUT=$2; shift 2
R=$(cd "$(dirname "$0")/.." && pwd)
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"
trap 'kill $EP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; rm -rf "$TMP"' EXIT
export NACHMI_MMS_DIR=${NACHMI_MMS_DIR-$TMP/mms}  # the emulator's music library, for it and for the HMI (else "No music found")
/usr/bin/python3 "$R/tools-src/car-emulator/emulator.py" --port "$PORT" ${DS_PRESET:+--preset "$DS_PRESET"} >"$TMP/emu.log" 2>&1 & EP=$!
n=0; until curl -s "http://127.0.0.1:$PORT/api/state" >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "ds-shot: emulator did not start"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done
export PORT
# as on the car: the controls the car's install allows (the last archived boot's list), Media on; own state files
W=$(grep -h "car writes allowed for:" ~/nachmi/work/stick-archive/*/NACHMI-BOOT/now/run.log 2>/dev/null | tail -n 1 | sed 's/.*allowed for: //')
export NACHMI_WRITES=${NACHMI_WRITES-${W:-all}} NACHMI_MEDIA=${NACHMI_MEDIA-1} NACHMI_STATE=${NACHMI_STATE-$TMP/state/s.json}
mkdir -p "$(dirname "$NACHMI_STATE")"
[ -n "$DS_HOOK" ] && (sleep 2; sh -c "$DS_HOOK") &
(cd "$TMP" && DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS timeout 90 "$R/newhmi/build-host/nachmi-hmi" "$@" "out:$OUT" "$R/newhmi/test/shot.qml" >"$TMP/hmi.log" 2>&1)
grep -h "shot: saved\|Error\|unavailable" "$TMP/hmi.log" | head -5
[ -s "$OUT" ] || { echo "ds-shot: no picture"; tail -5 "$TMP/hmi.log"; exit 1; }
