#!/bin/sh
# Screen off with the car (car/PowerState, notes/hmi-power-off.md) against the emulator's fake Node State Manager
# (tools-src/car-emulator/power.py): laptop build, off-screen, private D-Bus session bus as the system bus.
# Car switched off: the HMI reports the panel off (HmiSessionState 2) and shows black; on again: 3. Exit: 3.
# An HMI started while the car is off starts dark.
# The car switched on while the HMI's first GetSessionState is answered (car 2026-12-15: the 32 signal, then a 48
# reply): the screen stays on ("ignrace").
# Projection (notes/hmi-power-off.md "Projection"): with Android Auto (vendor daemon) and CarPlay connected, car off
# sends CEDevice.disconnect to Android Auto's daemon and "quit" to nachmi-aa's key FIFO; car on sends "resume".
# CarPlay gets no disconnect (it ends nothing and costs the picture, car 2026-11-24): its session stays, the music's
# route goes at car off and is taken again at car on. "quit" waits 1 s: an off/on blip (every boot) sends nothing.
set -e
export NACHMI_BTADDR=02:00:00:00:00:01  # made-up car Bluetooth address, as cp-check.sh: the HMI then gives the daemon its display (ADR-0018)
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
PORT=8794
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"  # no X: with all checks at once it sometimes failed (BadWindow)
cleanup() { kill $EP $KP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; [ -n "$KEEP_TMP" ] || rm -rf "$TMP"; }
trap cleanup EXIT
/usr/bin/python3 "$R/tools-src/car-emulator/emulator.py" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "power-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done
mkfifo "$TMP/keys"; sh -c 'exec 3<>"$1"; exec cat <&3' _ "$TMP/keys" >"$TMP/keys.txt" & KP=$!  # as nachmi-aa: never EOF
car() { curl -s -X POST -d "{\"action\":\"$1\"}" http://127.0.0.1:$PORT/api/aa >/dev/null; }
hmi() { NACHMI_AA_KEYS=$TMP/keys DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen "$R/newhmi/build-host/nachmi-hmi" >"$1" 2>&1 & HP=$!; }
hmi "$TMP/hmi1.log"; sleep 3
car ignoff; car ignon; sleep 2            # the boot's off/on blip (car 2026-11-09): no quit, no resume
car plug; car cpplug; sleep 3
car ignoff; sleep 2; panel1=$(curl -s http://127.0.0.1:$PORT/api/state | python3 -c 'import json,sys; print(json.load(sys.stdin)["power"]["panel"])')
car ignon; sleep 4; panel2=$(curl -s http://127.0.0.1:$PORT/api/state | python3 -c 'import json,sys; print(json.load(sys.stdin)["power"]["panel"])')
car cpunplug; sleep 3                     # the CarPlay session ends: Bluetooth, off for it, is set up again (chip asleep first)
car ignoff; sleep 2                       # quit goes 1 s after car off (OwnAndroidAuto::setCarOn)
kill $HP; wait $HP 2>/dev/null || true   # exit while off: the panel goes back on for the vendor HMI
panel3=$(curl -s http://127.0.0.1:$PORT/api/state | python3 -c 'import json,sys; print(json.load(sys.stdin)["power"]["panel"])')
echo '{"sweepDrives": 3}' >"$TMP/system.json"  # the signal sweep has 3 drives to go: a boot with the car off is not one
NACHMI_STATE=$TMP/s.json hmi "$TMP/hmi2.log"; sleep 3              # started while the car is off
sweep_off=$(grep -c 'sweep: started' "$TMP/hmi2.log" || true); left_off=$(grep -o '[0-9]' "$TMP/system.json" | head -1)
panel4=$(curl -s http://127.0.0.1:$PORT/api/state | python3 -c 'import json,sys; print(json.load(sys.stdin)["power"]["panel"])')
cp "$TMP/keys.txt" "$TMP/keys.pre"
car ignon; sleep 2                        # now it is a drive: the sweep starts and takes one of the 3
kill $HP; wait $HP 2>/dev/null || true
connects="$(grep -c '^AAP connect ' "$TMP/emu.log") $(grep -c '^CP connect ' "$TMP/emu.log")"  # before the third start connects AA again
car ignoff; car ignrace
NACHMI_STATE=$TMP/s3.json hmi "$TMP/hmi3.log"; sleep 3             # the car goes on while the HMI asks its state
panel5=$(curl -s http://127.0.0.1:$PORT/api/state | python3 -c 'import json,sys; print(json.load(sys.stdin)["power"]["panel"])')
kill $HP; wait $HP 2>/dev/null || true
cp "$TMP/keys.pre" "$TMP/keys.txt"        # this car on's "resume" is not part of the key counts below
ok=1
[ "$sweep_off" = 0 ] && [ "$left_off" = 3 ] || { echo "sweep with the car off: started $sweep_off times, $left_off drives left (want 0 and 3)"; ok=0; }
check() { grep -qF -- "$2" "$1" || { echo "missing in $(basename "$1"): $2"; ok=0; }; }
check "$TMP/hmi1.log" "power: car off: screen off"
check "$TMP/hmi1.log" "power: car on: screen on"
check "$TMP/hmi2.log" "power: car off: screen off"
check "$TMP/hmi2.log" "sweep: started"
check "$TMP/hmi2.log" "2 more drive(s) after this one"
check "$TMP/hmi3.log" "power: start answer ignored: a session change came first"
! grep -q "power: car off" "$TMP/hmi3.log" || { echo "started during car on: the old car-off answer was applied"; ok=0; }
[ "$panel5" = on ] || { echo "started during car on: panel $panel5, want on"; ok=0; }
check "$TMP/emu.log" "NSM SetSessionState HmiSessionState HmiLc 1 2"
check "$TMP/emu.log" "NSM SetSessionState HmiSessionState HmiLc 1 3"
check "$TMP/emu.log" "AAP disconnect AAP_DEVICE_"
! grep -q "^CP disconnect" "$TMP/emu.log" || { echo "a disconnect was sent to the CarPlay daemon"; ok=0; }
# car on again with CarPlay music playing at car off: the session is still the same one, its route is taken again
[ "$(grep -c 'carplay: connection state 2' "$TMP/hmi1.log")" = 1 ] || { echo "CarPlay connection state 2: $(grep -c 'carplay: connection state 2' "$TMP/hmi1.log") times, want 1 (one session through car off and on)"; ok=0; }
check "$TMP/hmi1.log" "carplay: car on: the iPhone's session is up, showing it"
check "$TMP/hmi1.log" "music was playing at car off: routing it again"
[ "$(grep -c 'carplay: audio route 35->1: connection' "$TMP/hmi1.log")" = 2 ] || { echo "CarPlay music routes: $(grep -c 'carplay: audio route 35->1: connection' "$TMP/hmi1.log"), want 2"; ok=0; }
check "$TMP/emu.log" "BT Disable"          # Bluetooth off with the car (from the stick it starts awake)
check "$TMP/hmi1.log" "carplay: session: Bluetooth off for it"  # not woken at car on while the iPhone connects again
check "$TMP/hmi1.log" "carplay: no session: Bluetooth allowed again"
check "$TMP/emu.log" "BT boot AutoReconnect True"  # and woken again at car on
# the chip still asleep right after Enable (car on within seconds of car off): refused, then the set-up again
check "$TMP/emu.log" "BT refused SetHostName: chip is in sleep mode"
[ "$(grep -c 'BT boot AutoReconnect True' "$TMP/emu.log")" -ge 2 ] || { echo "Bluetooth set-up after the sleeping chip: AutoReconnect $(grep -c 'BT boot AutoReconnect True' "$TMP/emu.log") times, want 2 or more"; ok=0; }
check "$TMP/keys.txt" "quit"
check "$TMP/keys.txt" "resume"
keys="$(grep -cx quit "$TMP/keys.txt") $(grep -cx resume "$TMP/keys.txt")"
[ "$keys" = "3 1" ] || { echo "nachmi-aa keys (quit, resume): $keys, want 3 1 (none for the blip)"; ok=0; }
[ "$connects" = "1 2" ] || { echo "connects (AA, CarPlay): $connects, want 1 2 (CarPlay named once when plugged in; one more as it is unplugged, refused: the session's end comes before the unplug's)"; ok=0; }
[ "$panel1 $panel2 $panel3 $panel4" = "off on on off" ] || { echo "panel: $panel1 $panel2 $panel3 $panel4, want off on on off"; ok=0; }
grep -q "qrc:\|\.qml:[0-9]*:.*Error\|ReferenceError\|TypeError" "$TMP/hmi1.log" && { echo "QML errors:"; grep "Error" "$TMP/hmi1.log" | head -5; ok=0; }
if [ $ok = 1 ]; then echo "power-check: OK"; else echo "power-check: FAIL"; grep "^NSM\|^AAP connect\|^AAP disconnect\|^CP connect\|^CP disconnect" "$TMP/emu.log"; cat "$TMP/keys.txt"; grep "power:" "$TMP/hmi1.log" "$TMP/hmi2.log" "$TMP/hmi3.log"; exit 1; fi
