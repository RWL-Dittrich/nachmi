#!/bin/sh
# Android Auto auto-start (main.cpp Projection, notes/projection.md) against the emulator's fake adapter
# (tools-src/car-emulator/androidauto.py): laptop build, off-screen, private D-Bus session bus.
# 1. HMI running, adapter plugged in: the HMI connects by itself, routes audio (the first route refused once), answers
#    focus, shows Android Auto. A Bluetooth call rings over it (our call screen, then Android Auto again).
#    The microphone sink answers the router's AsyncSetSinkVolume (mic on: property 36 = 1).
# 2. Android Auto's exit: the HMI hands video focus back. 3. Unplug: audio route closed; the phone's Bluetooth music
#    comes back 10 s later. Now playing: nachmi-aa's media file (written here in its place), gone when the file goes.
# The adapter plugged in before our HMI starts, and CarPlay: cp-check.sh (split off to run beside this one).
set -e
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
EMU=$R/tools-src/car-emulator/emulator.py
HMI=$R/newhmi/build-host/nachmi-hmi
PORT=8796
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"  # no X: with all checks at once it sometimes failed (BadWindow)
cleanup() { kill $EP $HP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; rm -rf "$TMP"; }
trap cleanup EXIT
NACHMI_MMS_DIR=${NACHMI_MMS_DIR:-$TMP/mms} /usr/bin/python3 "$EMU" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
aa() { curl -s -X POST -d "{\"action\":\"$1\"}" http://127.0.0.1:$PORT/api/aa >/dev/null; }
hmi() { DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen NACHMI_AA_MEDIA=$TMP/aa-media "$HMI" "$R/newhmi/qml/main.qml" >"$1" 2>&1 & HP=$!; }
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "aa-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done

hmi "$TMP/hmi1.log"; sleep 3
printf 'state=playing\nsong=Song A\nartist=AA artist\nalbum=\nduration=200\nposition=3\nart=0\n' >"$TMP/aa-media"
aa aarefuse               # the car refused the first media route once (2026-11-03): the HMI tries again
ctl() { curl -s -X POST -d "{\"key\":\"$1\",\"value\":$2}" http://127.0.0.1:$PORT/api/control >/dev/null; }
ctl reverse 1; sleep 1    # reversing while the phone connects: Android Auto must not come over the camera
aa plug; sleep 3
ctl reverse 0; sleep 1    # it shows when the camera ends
aa callin; sleep 1.5      # a Bluetooth call rings: our call screen comes over Android Auto, which comes back after
aa callend; sleep 1.5
rm "$TMP/aa-media"
# the router switches the microphone sink by volume (notes/bluetooth-calls.md "Microphone routes")
dbus-send --session --print-reply --dest=com.contiautomotive.IAudioSink.aap /audio/sink/aap \
    org.genivi.audiomanager.IAudioSink.AsyncSetSinkVolume uint32:7 string:usb_phone int32:0 int32:0 uint32:0 >"$TMP/vol.txt" 2>&1
aa exit; sleep 1
aa unplug; sleep 11       # the phone's Bluetooth music comes back 10 s after the session
kill $HP; wait $HP 2>/dev/null || true

ok=1
check() { grep -qF -- "$2" "$1" || { echo "missing in $(basename "$1"): $2"; ok=0; }; }
for want in "AAP setMultipleVideoConfigurations 1 [(2, 0, 156, 1, 188, 0, 200, 0)]" "AAP setSvcActivationState 1" "AAP connect usb:///dev/bus/usb/001/001 1" "AAP AudioManager.Connect 39 1" "AAP source ack 38 0" \
            "AAP AudioManager.SetSystemProperty 38 0" "AAP AudioManager.SetSystemProperty 42 1" \
            "AAP setAudioFocus AAP_DEVICE_usb:///dev/bus/usb/001/001 3 2" \
            "AAP setVideoFocus AAP_DEVICE_usb:///dev/bus/usb/001/001 1 2" \
            "AAP setAudioFocus AAP_DEVICE_usb:///dev/bus/usb/001/001 1 2" \
            "AAP setAudioActivationState AAP_DEVICE_usb:///dev/bus/usb/001/001 1 2 3" \
            "AAP setVideoFocus AAP_DEVICE_usb:///dev/bus/usb/001/001 2 2" \
            "AAP AudioManager.Disconnect 3" "AAP setAudioActivationState  0 2 3"; do
    check "$TMP/emu.log" "$want"
done
# the daemon has no display after the vendor app's shutdown (as on the car): the boot capture's goes in
check "$TMP/hmi1.log" "carplay: no display in the daemon's client properties"
# now playing: nachmi-aa's file
check "$TMP/hmi1.log" "nachmi-aa: media self-check ok"
check "$TMP/hmi1.log" "aa: audio route 39->1: result 7 failed"
check "$TMP/hmi1.log" "aa: audio route 39->1: connection"
check "$TMP/emu.log" "BT Disconnect 3c286d1a2b01 4362"
check "$TMP/hmi1.log" "projection: not shown over the reverse camera"
check "$TMP/hmi1.log" "projection: shown after the reverse camera"
[ "$(grep -n "projection: shown after the reverse camera" "$TMP/hmi1.log" | cut -d: -f1)" -gt "$(grep -n "camera: off" "$TMP/hmi1.log" | head -1 | cut -d: -f1)" ] 2>/dev/null \
    || { echo "Android Auto shown before the camera ended"; ok=0; }
check "$TMP/hmi1.log" "qml: call: ringing over the projection"
check "$TMP/hmi1.log" "qml: call: back to the projection"
check "$TMP/emu.log" "BT Connect 3c286d1a2b01 4362"
check "$TMP/hmi1.log" "projection: now playing: AA artist - Song A"
[ "$(grep -c "projection: now playing: nothing" "$TMP/hmi1.log")" -ge 1 ] || { echo "nachmi-aa song not cleared"; ok=0; }
check "$TMP/hmi1.log" "aa: connection state 2"
check "$TMP/vol.txt" "int32 0"
check "$TMP/hmi1.log" "sink usb_phone volume 0: microphone on"
check "$TMP/emu.log" "AAP AudioManager.SetSystemProperty 36 1"
check "$TMP/hmi1.log" "aa: connection state 4"
# connect exactly once per plug-in: not again for the accessory re-enumeration (18d1:2d00)
[ "$(grep -c '^AAP connect' "$TMP/emu.log")" = 1 ] || { echo "connect calls: $(grep -c '^AAP connect' "$TMP/emu.log"), want 1"; ok=0; }
grep -q "adapter gave up" "$TMP/emu.log" && { echo "an adapter expired"; ok=0; }
if [ $ok = 1 ]; then echo "aa-check: OK"; else echo "aa-check: FAIL"; grep "^AAP\|^CP" "$TMP/emu.log"; grep " aa: \| carplay: " "$TMP/hmi1.log"; exit 1; fi
