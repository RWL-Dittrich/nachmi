#!/bin/sh
# Volume display (car/CarVolume, VolumeDisplay, VolumeDrawer) against the emulator's fake AudioManager
# (tools-src/car-emulator/androidauto.py): laptop build, off-screen, private D-Bus session bus as the system bus.
# The car's own drop of the music (a park beep: one jump down and back) shows no panel; the knob turned up three
# times shows it with the new volume and hides it 2 s later; the drawer reads the
# sink volumes and steps navigation (sinks 12 and 18 together) and calls (sink 3); mute shows the muted look.
# Last, three knob steps (a FIFO in place of /dev/vuc_key) that the AudioManager does not answer: logged once (car 2026-11-23).
set -e
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
PORT=8799
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"  # no X: with all checks at once it sometimes failed (BadWindow)
cleanup() { kill $EP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; rm -rf "$TMP"; }
trap cleanup EXIT
export NACHMI_WHEEL_KEYS=$TMP/vuc_key
mkfifo "$NACHMI_WHEEL_KEYS"; exec 3<>"$NACHMI_WHEEL_KEYS"
/usr/bin/python3 "$R/tools-src/car-emulator/emulator.py" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "volume-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done
DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen \
    timeout 30 "$R/newhmi/build-host/nachmi-hmi" "$D/volume-probe.qml" >"$TMP/hmi.log" 2>&1 & HP=$!
car() { curl -s -X POST -d "{\"action\":\"$1\"}" http://127.0.0.1:$PORT/api/aa >/dev/null; }
n=0; until grep -q "volume: listening" "$TMP/hmi.log" 2>/dev/null || [ $n -gt 50 ]; do n=$((n + 1)); sleep 0.1; done
sleep 0.3; car duck; sleep 0.7  # the car's own drop for a park beep (10 -> 5 -> 10): no panel
car volup; car volup; car volup
n=0; until grep -q "probe: after steps" "$TMP/hmi.log" 2>/dev/null || [ $n -gt 100 ]; do n=$((n + 1)); sleep 0.1; done
car mute
sleep 1.5; for i in 1 2 3; do printf '\000\002\000\377\000' >&3; sleep 0.1; done  # knob down, rotary 0
wait $HP || true
ok=1
check() { grep -qF -- "$2" "$1" || { echo "missing in $(basename "$1"): $2"; ok=0; }; }
for want in "AudioManager.SetVolume 1 13" "AudioManager.SetVolume 12 19" "AudioManager.SetVolume 18 19" \
            "AudioManager.SetVolume 3 8" "AudioManager.mute True"; do
    check "$TMP/emu.log" "$want"
done
check "$TMP/hmi.log" "volume: sink 1: 5 (the car's own change: not shown)"
check "$TMP/hmi.log" "volume: sink 1: 10 (the car's own change: not shown)"
[ "$(grep -m1 "probe: showing true" "$TMP/hmi.log" | sed 's/.*probe: //')" = "showing true volume 11" ] || { echo "panel first shown: $(grep -m1 "probe: showing true" "$TMP/hmi.log"), want at the knob (volume 11)"; ok=0; }
[ "$(grep -c "volume: knob turned" "$TMP/hmi.log")" = 1 ] || { echo "dead knob logged $(grep -c "volume: knob turned" "$TMP/hmi.log") times, want 1 (not for the answered steps)"; ok=0; }
for want in "volume: knob turned, no volume change (3 steps in 2 s)" "volume: listening" "probe: shown true 13" "probe: hidden true" "probe: drawer true media 13 navigation 18 calls 9" \
            "probe: after steps navigation 19 calls 8 panel calls 8" "probe: muted true shown true panel media" "probe: drawer closed by itself true"; do
    check "$TMP/hmi.log" "$want"
done
if [ $ok = 1 ]; then echo "volume-check: OK"; else echo "volume-check: FAIL"; grep "^AAP" "$TMP/emu.log"; grep "volume:\|probe:\|qml\|QML" "$TMP/hmi.log"; exit 1; fi
