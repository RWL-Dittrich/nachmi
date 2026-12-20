#!/bin/sh
# Developer settings (src/dev/DevNetwork, scripts/devnet.sh) against the emulator's fake connman and wifimgr
# (tools-src/car-emulator/wifi.py): laptop build, off-screen, private D-Bus session bus as the system bus.
# A wrong password fails with "wrong password", the right one joins (through our connman agent), the hotspot is
# switched on; at the HMI's exit devnet.sh restore leaves and forgets the network and switches the hotspot off.
# SSH is not run here (it would bind-mount over the laptop's /etc/passwd); its script part is dry-run on the unit.
set -e
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
PORT=8798
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"  # no X: with all checks at once it sometimes failed (BadWindow)
cleanup() { kill $EP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; rm -rf "$TMP"; }
trap cleanup EXIT
/usr/bin/python3 "$R/tools-src/car-emulator/emulator.py" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "dev-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done
NACHMI_DEV_DIR="$TMP/dev" DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen \
    timeout 30 "$R/newhmi/build-host/nachmi-hmi" "$D/dev-probe.qml" >"$TMP/hmi.log" 2>&1 & HP=$!
wifi() { curl -s -X POST -d "{\"action\":\"$1\"}" http://127.0.0.1:$PORT/api/aa >/dev/null; }
sleep 6.5; wifi wifidrop; sleep 1.5; wifi wifiback
wait $HP || true
ok=1
check() { grep -qF -- "$2" "$1" || { echo "missing in $(basename "$1"): $2"; ok=0; }; }
for want in "WIFI agent registered" "WIFI scan" "WIFI agent passphrase wrong-pass" "WIFI agent passphrase bluebird-42" \
            "WIFI joined Workshop-5G" "WIFI ap enable" "WIFI tether 1" "WIFI disconnect Workshop-5G" "WIFI remove Workshop-5G" \
            "WIFI tether 2" "WIFI ap disable"; do
    check "$TMP/emu.log" "$want"
done
for want in "probe: after wrong password: wrong password" "probe: joined: connected Workshop-5G 192.168.1.57" \
            "probe: hotspot Peugeot-208-hotspot / devpass-123, password 14" "probe: after drop: connection lost []" \
            "probe: after back: connected 192.168.1.57" "dev: network settings restored"; do
    check "$TMP/hmi.log" "$want"
done
if [ $ok = 1 ]; then echo "dev-check: OK"; else echo "dev-check: FAIL"; grep "^WIFI" "$TMP/emu.log"; grep "dev:\|probe:" "$TMP/hmi.log"; exit 1; fi
