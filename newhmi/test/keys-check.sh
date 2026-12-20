#!/bin/sh
# The keys under the screen (src/car/WheelKeys panel codes, main.qml panelKey): records through a FIFO in place of
# /dev/vuc_key, each key pressed (0) then released (9); the probe logs the screen it opened. Laptop build, no car.
D=$(cd "$(dirname "$0")" && pwd)
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
export NACHMI_WHEEL_KEYS=$TMP/vuc_key
mkfifo "$NACHMI_WHEEL_KEYS"; exec 3<>"$NACHMI_WHEEL_KEYS"
# key <octal code>: pressed (0), then released (9)
key() { printf "\\000\\001\\$1\\000\\000" >&3; sleep 0.3; printf "\\000\\001\\$1\\011\\000" >&3; sleep 1.2; }
QT_QPA_PLATFORM=offscreen DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent timeout 28 "$D/../build-host/nachmi-hmi" "$D/keys-probe.qml" >"$TMP/hmi.log" 2>&1 &
HP=$!
n=0; until grep -q "keys: reading" "$TMP/hmi.log" 2>/dev/null || [ $n -gt 100 ]; do n=$((n + 1)); sleep 0.1; done
sleep 0.5
key 000; key 003; key 002; key 044; key 041; key 005; key 001; key 006  # climate media car menu hybrid config nav phone
# the steering wheel's assistant key (30) as a wheel key comes: pressed, short, released; no phone on the laptop
printf "\\000\\001\\036\\000\\000" >&3; sleep 0.1; printf "\\000\\001\\036\\005\\000" >&3; sleep 0.1
printf "\\000\\001\\036\\011\\000" >&3; sleep 1
kill $HP; wait $HP 2>/dev/null || true  # done: the probe would only quit at 23 s
ok=1
check() { grep -qF -- "$1" "$TMP/hmi.log" || { echo "missing: $1"; ok=0; }; }
# climate, media (off on the laptop: stays), car hub, apps = Home, energy = Energy screen, config = Home, nav/phone: no phone
for want in "keys: panel climate (code 0)" "probe: Climate " "probe: Car " "probe: Home " "probe: Energy " \
            "keys: panel media (code 3)" "keys: panel apps (code 5)" "keys: panel navigation (code 1)" "keys: panel phoneMenu (code 6)" \
            "keys: voice: no CarPlay or own Android Auto connected"; do
    check "$want"
done
if [ $ok = 1 ]; then echo "keys-check: OK"; else echo "keys-check: FAIL"; grep "keys:\|probe:\|qml" "$TMP/hmi.log"; exit 1; fi
