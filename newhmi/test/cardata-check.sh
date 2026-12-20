#!/bin/sh
# Car data to the phones (CarDataFeed, notes/projection-vehicle-data.md) against the emulator: laptop build,
# off-screen, private D-Bus session bus.
# 1. nachmi-aa's state file: GPS from the fake positioning service, battery, range, outside temperature.
# 2. CarPlay: the HMI declares GPGGA/GPRMC, then sends valid sentences once the iPhone asks for location
#    (the emulator checks checksum and length); the vehicle status goes to mms SetVehicleInfo.
# 3. The unserved new sensor ids (447, ...) are left out and the rest keeps coming.
set -e
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
EMU=$R/tools-src/car-emulator/emulator.py
HMI=$R/newhmi/build-host/nachmi-hmi
PORT=8801
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"
cleanup() { kill $EP $HP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; rm -rf "$TMP"; }
trap cleanup EXIT
/usr/bin/python3 "$EMU" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "cardata-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done
raw() { curl -s -X POST -d "{\"id\":$1,\"hex\":\"$2\"}" http://127.0.0.1:$PORT/api/raw >/dev/null; }
raw 744 41; raw 755 ffff; raw 346 0069; raw 405 5f   # 65 %, range only on 346 as on the car (105 x 2 = 210 km), 7.5 °C
raw 404 01e240                   # odometer 12345.6 km
raw 444 01                       # parking brake applied
raw 4097 00000000000000000000c0400000000000000000000000000f00000000000000  # gyro: yaw 6 deg/s at byte 8 (float), valid bit

DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen NACHMI_AA_CAR_FILE=$TMP/car \
    "$HMI" "$R/newhmi/qml/main.qml" >"$TMP/hmi.log" 2>&1 & HP=$!
sleep 4
curl -s -X POST -d '{"action":"cpplug"}' http://127.0.0.1:$PORT/api/aa >/dev/null
sleep 4
cp "$TMP/car" "$TMP/car.seen" 2>/dev/null || true
raw 346 01ff; sleep 2.5          # below 16 km the car sends 01ff, no value (car 2026-12-04: we showed 1022 km)
cp "$TMP/car" "$TMP/car.low" 2>/dev/null || true

ok=1
check() { grep -qF -- "$2" "$1" || { echo "missing in $(basename "$1"): $2"; ok=0; }; }
for want in "fix=1" "lat=52.25" "lon=5.50" "heading=270" "speed=3.5" "satUsed=7" "soc=65" "range=210" "outsideTemp=7.5" "odometer=12345.6" "parkingBrake=1" "yawRate=6"; do
    check "$TMP/car.seen" "$want"
done
CP=ipod_00008110-000A1C
for want in "CP setGPSDataTypeAvailability [(1, 1), (2, 1), (5, 2)] 3" "CP setGPSLocationData 1 ok \$GPGGA,"  \
            "CP setGPSLocationData 2 ok \$GPRMC," ",5215.0000,N,0053" "MMS SetVehicleInfo $CP Outside Temp=8 Range=210"; do
    check "$TMP/emu.log" "$want"
done
check "$TMP/hmi.log" "carplay: location requested: GPGGA 1, GPRMC 1"
grep -q "^range=" "$TMP/car.low" && { echo "range with 346 = 01ff: $(grep ^range= "$TMP/car.low"), want none"; ok=0; }
check "$TMP/hmi.log" "sensor: leaving out 447"
grep -q "NMEA self-check FAILED" "$TMP/hmi.log" && { echo "NMEA self-check failed"; ok=0; }
grep -q "setGPSLocationData . bad" "$TMP/emu.log" && { echo "bad NMEA sentence"; ok=0; }
kill $HP; wait $HP 2>/dev/null || true
[ -f "$TMP/car" ] && { echo "state file left behind"; ok=0; }
if [ $ok = 1 ]; then echo "cardata-check: OK"; else
    echo "cardata-check: FAIL"; echo "--- car"; cat "$TMP/car.seen"; echo "--- emu"; grep -E "CP |MMS Set" "$TMP/emu.log" | head -20
    echo "--- hmi"; grep -E "carplay|position|sensor|carfeed" "$TMP/hmi.log" | head -30; exit 1; fi
