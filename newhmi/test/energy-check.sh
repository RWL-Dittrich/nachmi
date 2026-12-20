#!/bin/sh
# Energy screen data (car/Energy; design EnergyScreen) against the emulator: a 30 km drive in 5 km odometer steps
# (404), battery 80 -> 75 % (744), range 232 -> 204 km (346); the trip must add up (2.19 kWh at 43.7 kWh usable, the default before any learning) and
# become a finished trip at the next start (energy.json). Plus the C++ self-check (50 km at 15 kWh/100 km). Laptop
# build, off-screen. About 15 s.
set -e
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
PORT=8817
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"
cleanup() { kill $EP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; rm -rf "$TMP"; }
trap cleanup EXIT
NACHMI_MMS_DIR=$TMP/mms /usr/bin/python3 "$R/tools-src/car-emulator/emulator.py" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "energy-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done
raw() { curl -s -X POST -d "{\"id\":$1,\"hex\":\"$2\"}" http://127.0.0.1:$PORT/api/raw >/dev/null; }
hmi() {
    DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen NACHMI_STATE=$TMP/s.json \
        NACHMI_AA_EV_MODEL=$TMP/ev.bin \
        timeout $2 "$R/newhmi/build-host/nachmi-hmi" "$D/energy-probe.qml" >"$TMP/$1.log" 2>&1
}
raw 404 01e240; raw 744 50; raw 346 0074; raw 368 1388; raw 755 ffff  # 12345.6 km, 80 %, 232 km, 50 km/h; 755 reads ffff on the car
# Google Maps's model (src/projection/EvModel): the file our HMI writes for nachmi-aa is make-ev-model.py's, byte for
# byte, with the default numbers and with learned ones (needs work/ford-ev-model.bin, scripts/fetch-ev-model.sh)
FORD=~/nachmi/work/ford-ev-model.bin
model() {  # model <loss share> <W/K> <out>
    python3 -I - "$R/scripts/make-ev-model.py" "$FORD" "$@" <<'EOF'
import importlib.util, sys
spec = importlib.util.spec_from_file_location("mk", sys.argv[1]); mk = importlib.util.module_from_spec(spec); spec.loader.exec_module(mk)
mk.LOSS_SHARE, mk.AUX_PER_K = float(sys.argv[3]), float(sys.argv[4])
open(sys.argv[5], "wb").write(mk.make(open(sys.argv[2], "rb").read()))
EOF
}
[ -f "$FORD" ] && { model 0.124 381 "$TMP/default.bin"; model 0.2 300 "$TMP/learned.bin"; cp "$TMP/learned.bin" "$TMP/ev.bin"; }
hmi drive 9 & HP=$!
sleep 3
for odo in 01e272 01e2a4 01e2d6 01e308 01e33a 01e36c; do raw 404 $odo; sleep 0.5; done  # + 5 km each
raw 744 4b; raw 346 0066  # 75 %, 204 km
sleep 1.2; raw 346 01ff  # below 16 km the car sends 01ff, no value (car 2026-12-04): the range stays 204, no 1022
wait $HP || true
[ -f "$FORD" ] && { cmp -s "$TMP/ev.bin" "$TMP/default.bin" || { echo "ev.bin is not make-ev-model.py's with the default numbers"; FAILED=1; }; }
# 300 km of earlier trips whose sums give a loss share of 0.2 and 300 W/K
python3 -I - "$TMP/energy.json" <<'EOF'
import json, sys
m = json.load(open(sys.argv[1])); m["fits"] = [{"km": 300, "ww": 1, "wc": 0, "cc": 1, "yw": 0.2, "yc": 300}]
json.dump(m, open(sys.argv[1], "w"))
EOF
raw 346 0066  # the range back for the next trip
hmi next 4 || true
[ -f "$FORD" ] && { cmp -s "$TMP/ev.bin" "$TMP/learned.bin" || { echo "ev.bin is not make-ev-model.py's with the learned numbers"; FAILED=1; }; }
ok=1; [ -z "$FAILED" ] || ok=0
check() { grep -qF "$2" "$TMP/$1.log" || { echo "missing in $1: $2"; ok=0; }; }
check drive "energy: self-check ok"
check drive "energy: maps model self-check ok"
if [ -f "$FORD" ]; then
    check drive "energy: maps model: loss share 0.124, auxiliary 381 W/K below 18 °C (defaults)"
    check next "energy: maps model: loss share 0.200, auxiliary 300 W/K below 18 °C (learned from 300 km)"
fi
check drive "energy: trip start: odometer 12345.6 km, battery 80 %, range 232"
check drive "probe: trip 30.0 km 2.19 kWh soc 80>75 range 232>204 trend 2 trips 0"
check drive "energy: 30.0 km, battery 75 %, 2.19 kWh"
check next "probe: trip 0.0 km 0.00 kWh soc 75>75 range 204>204 trend 1 trips 1"
if [ $ok = 1 ]; then echo "energy-check: OK"; else echo "energy-check: FAIL"; grep "energy:\|probe:\|qml\|QML" "$TMP/drive.log" "$TMP/next.log" | head -40; exit 1; fi
