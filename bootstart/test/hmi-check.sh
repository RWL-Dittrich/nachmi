#!/bin/sh
# Laptop build of newhmi/ into a temp dir (not newhmi/build-host, which another session may be using; same flags
# as newhmi/build-host.sh), then its self-checks (NACHMI_SELFTEST). Passes when the early start's boot set-up
# (src/projection/VendorBootConfig) matches the vendor's D-Bus types: "boot config selftest: ok".
set -e
export NACHMI_BTADDR=02:00:00:00:00:01  # made-up car Bluetooth address: the laptop has no conti_pan (ADR-0018)
H=$(cd "$(dirname "$0")/../../newhmi" && pwd)
Q=~/nachmi/work/qt55-host
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
FLAGS="$(PKG_CONFIG_PATH=$Q/lib/pkgconfig pkg-config --cflags --libs Qt5Quick Qt5Qml Qt5DBus Qt5Gui Qt5Sql) -Wl,-rpath,$Q/lib"
# newhmi/objs.mk with its own objects (obj-hmicheck/): parallel, and only what changed since the last run
make -s -C "$H" -f objs.mk -j16 OBJ=obj-hmicheck BIN="$T/nachmi-hmi" DEPS="objs.mk" CXX=g++ MOC="$Q/bin/moc" MOCFLAGS=-DNACHMI_NO_IVI \
    CXXFLAGS="-std=c++11 -O2 -fPIC -DNACHMI_NO_IVI $FLAGS" LDFLAGS="$FLAGS"
[ -n "${KEEP_HMI:-}" ] && cp "$T/nachmi-hmi" "$KEEP_HMI"  # e.g. to run a newhmi/test check against this build
env -i LC_ALL=C NACHMI_SELFTEST=1 "$T/nachmi-hmi" >"$T/out" 2>&1 || true
cat "$T/out"
grep -qx "boot config selftest: ok" "$T/out" || { echo "hmi-check: FAIL (selftest)"; exit 1; }

# Against the car emulator (fake NSM, Android Auto and CarPlay daemons with the vendor's signatures), off-screen on a
# private bus: once as at the early start (NACHMI_BOOT), once as from the stick, which must send none of it.
EMU=$H/../tools-src/car-emulator/emulator.py
PORT=8847  # not used by newhmi/test (8790-8817)
eval "$(DISPLAY= dbus-launch --sh-syntax)"
trap 'kill $EP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; rm -rf "$T"' EXIT
run() {  # $1 log name, then env settings
    n=$1; shift
    /usr/bin/python3 "$EMU" --port $PORT >"$T/emu-$n.log" 2>&1 & EP=$!
    i=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do i=$((i + 1)); [ $i -gt 50 ] && { echo "hmi-check: FAIL (emulator)"; exit 1; }; sleep 0.2; done
    env "$@" DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen timeout 8 "$T/nachmi-hmi" "$H/qml/main.qml" >"$T/hmi-$n.log" 2>&1 || true
    kill $EP; wait $EP 2>/dev/null || true
}
run boot NACHMI_BOOT=1 NACHMI_HEARTBEAT="$T/heartbeat"
run stick NACHMI_STICK_RUN=1
# The unit boots when the car is opened (session 48): Bluetooth and Wi-Fi only once the car is switched on (32).
/usr/bin/python3 "$EMU" --port $PORT >"$T/emu-off.log" 2>&1 & EP=$!
i=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do i=$((i + 1)); [ $i -gt 50 ] && { echo "hmi-check: FAIL (emulator)"; exit 1; }; sleep 0.2; done
emu() { curl -s -X POST -d "{\"action\":\"$1\"}" http://127.0.0.1:$PORT/api/aa >/dev/null; }
emu ignoff; sleep 0.3
env NACHMI_BOOT=1 DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen timeout 10 "$T/nachmi-hmi" "$H/qml/main.qml" >"$T/hmi-off.log" 2>&1 & HP=$!
sleep 4; cp "$T/emu-off.log" "$T/emu-off-before.log"
emu ignon; sleep 1.5
cp "$T/emu-off.log" "$T/emu-off-on.log"
emu ignoff; sleep 1   # car off again: Bluetooth off; car on: woken again
emu ignon
wait $HP || true
kill $EP; wait $EP 2>/dev/null || true
ok=1
want() { grep -qF -- "$2" "$T/emu-$1.log" || { echo "missing in the $1 run: $2"; ok=0; }; }
for m in setBluetoothConfiguration setSystemAudioConfiguration setScreenConfiguration setNavigationConfiguration \
         setKeyConfiguration setAapIconPath setVehicleConfiguration setCertificateConfiguration setSensorConfiguration \
         setHeadUnitConfiguration setSessionConfiguration setSensorLocationCharacterization setFuelType setEvConnectorType; do
    want boot "AAP boot $m "
done
for m in setAudioFormats setAudioLatencies setAudioBuffer setAvailableKeys setAudioConfiguration setVideoConfiguration; do
    want boot "CP boot $m "
done
want boot "dbus.Boolean(False), dbus.Boolean(False), dbus.UInt32(3000), dbus.UInt32(950)]"  # session config (bbbbbuu)
want boot "CP setClientProperties 1632x720 px 208x91 mm"
# the daemon makes its video windows at the size of the client properties: properties first, once (car 2026-11-11)
[ "$(grep -n -E 'CP (setClientProperties|boot setVideoConfiguration)' "$T/emu-boot.log" | head -2 | tail -1 | grep -c setVideoConfiguration)" = 1 ] \
    && [ "$(grep -c 'CP boot setVideoConfiguration' "$T/emu-boot.log")" = 1 ] \
    || { echo "the boot run: setVideoConfiguration not once, right after the first setClientProperties"; ok=0; }
want boot "NSM RegisterSession HmiSessionState HmiLc 1 1"
# the session is registered before the first SetSessionState
[ "$(grep -m1 -oE 'NSM (RegisterSession|SetSessionState)' "$T/emu-boot.log")" = "NSM RegisterSession" ] || { echo "RegisterSession not first"; ok=0; }
grep -E "(aa|carplay|power): .*(set[A-Za-z]*(Configuration|Formats|Latencies|Buffer|Keys|IconPath|Characterization|Type)|RegisterSession).* -> [^0-9]" \
    "$T/hmi-boot.log" && { echo "a boot call got an error (above)"; ok=0; }
grep -E "AAP boot|CP boot|NSM RegisterSession" "$T/emu-stick.log" && { echo "the stick run sent boot set-up (above)"; ok=0; }
want stick "AAP setSvcActivationState 1"
want boot "BT boot Enable"  # Bluetooth, as the vendor ConnectivityApplication at boot (wakes the chip)
want boot "BT boot SetHostName BT_PEUGEOT"
want boot "BT boot EnterPairableMode 0"
want boot "BT boot WriteReconnectionSequencer sig a(ayyy)a(uyyy)(yyyy) (3c286d1a2b01,3,5) (a4c3f0552e17,1,5) (3c286d1a2b01,3,5) (a4c3f0552e17,1,5) (4383,2,1,5) (4362,2,1,5) (5,30,100,5)"
want boot "BT boot AutoReconnect True"
grep -q "BT boot" "$T/emu-stick.log" && { echo "the stick run sent the Bluetooth boot set-up"; ok=0; }
want boot "WIFI enable"  # as the vendor Internet app at boot; without it no unifi0
grep -q "WIFI enable" "$T/emu-stick.log" && { echo "the stick run sent Wi-Fi Enable"; ok=0; }
grep -E "BT boot|WIFI enable" "$T/emu-off-before.log" && { echo "Bluetooth or Wi-Fi woken with the car off (above)"; ok=0; }
want off "BT boot AutoReconnect True"
want off "WIFI enable"
grep -q "BT Disable" "$T/emu-off-on.log" && { echo "Bluetooth disabled before the car went off"; ok=0; }
want off "BT Disable"
# 2 or more: the chip is still asleep right after the second Enable (car 2026-11-11), so the set-up goes again
[ "$(grep -c 'BT boot Enable' "$T/emu-off.log")" -ge 2 ] || { echo "Bluetooth not woken again at the second car on"; ok=0; }
[ "$(grep -c 'WIFI enable' "$T/emu-off.log")" = 1 ] || { echo "Wi-Fi Enable not sent exactly once"; ok=0; }
want boot "AAP AudioManager.SetMainSinkSoundProperty 1 26 1"  # AVC on, as the vendor audio app at boot
grep -q "AudioManager.SetMainSinkSoundProperty 1 26" "$T/emu-stick.log" && { echo "the stick run sent AVC"; ok=0; }
# heartbeat (run.sh's hang check): every 5 s, so at least 1 in the 8 s run
[ "$(cat "$T/heartbeat" 2>/dev/null)" -ge 1 ] 2>/dev/null || { echo "no heartbeat written"; ok=0; }
[ $ok = 1 ] && echo "hmi-check: OK" || { echo "--- HMI bluetooth (boot run)"; grep "bluetooth:" "$T/hmi-boot.log"; echo "--- emulator (boot run)"; tail -40 "$T/emu-boot.log"; echo "hmi-check: FAIL"; exit 1; }
