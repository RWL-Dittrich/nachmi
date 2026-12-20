#!/bin/sh
# Sound settings (media/SoundSettings, the Sound tab; notes/equalizer.md) against the emulator's fake AudioManager
# (tools-src/car-emulator/androidauto.py): laptop build, off-screen, private D-Bus session bus as the system bus.
set -e
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
PORT=8792
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"  # no X: with all checks at once it sometimes failed (BadWindow)
cleanup() { kill $EP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; rm -rf "$TMP"; }
trap cleanup EXIT
NACHMI_MMS_DIR=$TMP/mms /usr/bin/python3 "$R/tools-src/car-emulator/emulator.py" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "sound-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done
DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen NACHMI_STATE=$TMP/sound.json \
    timeout 30 "$R/newhmi/build-host/nachmi-hmi" "$D/sound-probe.qml" >"$TMP/hmi.log" 2>&1 || true
ok=1
check() { grep -qF -- "$2" "$1" || { echo "missing in $(basename "$1"): $2"; ok=0; }; }
for want in "probe: source 1 bass -1 loudness true ambiance 0" "probe: ambiance 2" "probe: bass 3 ambiance 0" "probe: loudness false" \
            "probe: active preset 1" "probe: after move preset -1" "probe: loaded bass 3 preset 1" "probe: all true treble 5" \
            "probe: balance -3 fader 2 distribution 2 speed 2"; do
    check "$TMP/hmi.log" "$want"
done
for want in "AudioManager.SetMainSourceSoundProperty 1 16 0" "AudioManager.SetMainSourceSoundProperty 1 13 3" \
            "AudioManager.SetMainSourceSoundProperty 48 15 5" "AudioManager.SetMainSourceSoundProperty 35 15 5" \
            "AudioManager.SetMainSinkSoundProperty 1 11 -3" "AudioManager.SetMainSinkSoundProperty 1 17 2" "AudioManager.SetSystemProperty 33 2"; do
    check "$TMP/emu.log" "$want"
done
grep -q "preset1" "$TMP/sound.json" 2>/dev/null || { echo "presets not stored"; ok=0; }
if [ $ok = 1 ]; then echo "sound-check: OK"; else echo "sound-check: FAIL"; grep "SoundProperty\|SystemProperty" "$TMP/emu.log"; grep "probe:\|sound:\|qml" "$TMP/hmi.log"; exit 1; fi
