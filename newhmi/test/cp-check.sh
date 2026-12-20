#!/bin/sh
# Split off aa-check.sh so both run at the same time (checks.sh): laptop build, off-screen, private D-Bus session bus,
# against the emulator's fake Android Auto adapter and CarPlay daemon (tools-src/car-emulator/androidauto.py, carplay.py).
# 1. Adapter plugged in while no HMI runs: a new HMI picks it up at start, once.
# 2. CarPlay (fake iPhone): connect on availability, video on when the phone takes the screen; Home takes it back
#    (changeModesRequest), the tile gives it to the phone again, the iPhone's "back to car", unplug (cp-probe.qml).
#    Audio: the phone starts music, the HMI routes 35 -> 1 and activates the daemon's audio; unplug ends both.
#    A call: ring tone 8 -> 1, then the call 36 -> 3 with its microphone 17 -> 44 on hfc's synchroloop devices (hfc's
#    FIFOs are missing here: logged, the call goes on); hung up, and a second call cut by the unplug.
#    Night mode: the lights' day/night signal (473) reaches CarPlay's daemon and nachmi-aa's night file.
#    Now playing: the iPhone's song from mms (TrackChange, cover by GetArtwork 0/4), gone at the unplug.
set -e
export NACHMI_BTADDR=02:00:00:00:00:01  # made-up car Bluetooth address: the laptop has no conti_pan (ADR-0018)
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
EMU=$R/tools-src/car-emulator/emulator.py
HMI=$R/newhmi/build-host/nachmi-hmi
PORT=8819
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"  # no X: with all checks at once it sometimes failed (BadWindow)
cleanup() { kill $EP $HP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; rm -rf "$TMP"; }
trap cleanup EXIT
NACHMI_MMS_DIR=${NACHMI_MMS_DIR:-$TMP/mms} /usr/bin/python3 "$EMU" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
aa() { curl -s -X POST -d "{\"action\":\"$1\"}" http://127.0.0.1:$PORT/api/aa >/dev/null; }
hmi() { DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen NACHMI_AA_MEDIA=$TMP/aa-media "$HMI" "$R/newhmi/qml/main.qml" >"$1" 2>&1 & HP=$!; }
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "cp-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done

aa plug; sleep 1          # waiting for a connect; nobody there yet
hmi "$TMP/hmi2.log"; sleep 4
aa unplug; sleep 1
kill $HP; wait $HP 2>/dev/null || true
DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen NACHMI_NIGHT_FILE=$TMP/night "$HMI" "$D/cp-probe.qml" >"$TMP/hmi3.log" 2>&1 & HP=$!
sleep 2
aa cpplug; sleep 2          # probe (started 2 s earlier): Home at 5 s, tile at 7 s
light() { curl -s -X POST -d "{\"key\":\"dayNight\",\"value\":$1}" http://127.0.0.1:$PORT/api/control >/dev/null; sleep 1; }
light 1; [ -f "$TMP/night" ] && night=1; light 0; [ -f "$TMP/night" ] || day=1
aa cpcall; sleep 1.5; aa cpcallend; sleep 1
aa cpcall; sleep 1.5        # still running at the unplug
aa cpback; sleep 1
aa cpunplug; sleep 2
kill $HP; wait $HP 2>/dev/null || true  # the probe would quit at 20 s by itself

ok=1
check() { grep -qF -- "$2" "$1" || { echo "missing in $(basename "$1"): $2"; ok=0; }; }
# adapter plugged in before the HMI starts: connected once at start
check "$TMP/emu.log" "AAP connect usb:///dev/bus/usb/001/001 1"
[ "$(grep -c '^AAP connect' "$TMP/emu.log")" = 1 ] || { echo "connect calls: $(grep -c '^AAP connect' "$TMP/emu.log"), want 1"; ok=0; }
CP=ipod_00008110-000A1C
for want in "CP setSvcActivationState 1" "CP setClientProperties 1632x720 px 208x91 mm" "CP connect $CP 1" "CP setVideoActivationState $CP 1 ?ivi-name=CARPLAY_MAIN_ZONE&opaque=1" \
            "CP changeModesRequest $CP [(1, 1, 1, 2, 1, 1)] nachmi home" \
            "CP setVideoActivationState $CP 2 ?ivi-name=CARPLAY_MAIN_ZONE&opaque=1" \
            "CP changeModesRequest $CP [(1, 2, 0, 0, 0, 0)] nachmi tile" \
            "CP requestUI ''" \
            "AAP AudioManager.SetSystemProperty 4 0" "AAP AudioManager.Connect 35 1" "AAP carplay source ack" \
            "CP setAudioActivationState $CP 1 [('hw:imxesai,1', 0, 3, 1, 2)]" \
            "CP setAudioActivationState $CP 2 [('hw:imxesai,1', 0, 3, 1, 2)]" "AAP AudioManager.Disconnect 6"; do
    check "$TMP/emu.log" "$want"
done
# video on: at connect and after the tile; off: at Home and at "back to car"
[ "$(grep -c "^CP setVideoActivationState $CP 1 " "$TMP/emu.log")" = 2 ] || { echo "CarPlay video on: $(grep -c "^CP setVideoActivationState $CP 1 " "$TMP/emu.log"), want 2"; ok=0; }
[ "$(grep -c "^CP setVideoActivationState $CP 2 " "$TMP/emu.log")" = 2 ] || { echo "CarPlay video off: $(grep -c "^CP setVideoActivationState $CP 2 " "$TMP/emu.log"), want 2"; ok=0; }
check "$TMP/hmi3.log" "carplay: connection state 4"
# Bluetooth is off for the session and set up again after it (car 2026-11-13: the iPhone on both had every call twice)
check "$TMP/hmi3.log" "carplay: session: Bluetooth off for it"
check "$TMP/emu.log" "BT Disable"
check "$TMP/hmi3.log" "carplay: no session: Bluetooth allowed again"
[ -n "$(sed -n '/^BT Disable/,$p' "$TMP/emu.log" | grep -F 'BT boot AutoReconnect True')" ] || { echo "Bluetooth not set up again after the CarPlay session"; ok=0; }
# calls: side connection ids from 101 (ring tone 101, call 102, microphone 103; second call 104, 105, 106)
PH="[('synchroloop-1-rx', 0, 4, 1, 1), ('synchroloop-0-tx', 0, 4, 1, 2)]"
for want in "AAP AudioManager.Connect 8 1" "AAP AudioManager.Connect 36 3" "AAP AudioManager.Connect 17 44" \
            "AAP AudioManager.Disconnect 101" "AAP AudioManager.Disconnect 102" "AAP AudioManager.Disconnect 103" \
            "AAP AudioManager.Disconnect 105" "AAP AudioManager.Disconnect 106"; do
    check "$TMP/emu.log" "$want"
done
for st in 1 2; do
    [ "$(grep -cF "CP setAudioActivationState $CP $st $PH" "$TMP/emu.log")" = 2 ] || { echo "CarPlay call activation $st: $(grep -cF "CP setAudioActivationState $CP $st $PH" "$TMP/emu.log"), want 2"; ok=0; }
done
[ "$(grep -cF "CP setAudioActivationState $CP 1 [('hw:imxesai,1', 0, 3, 1, 2)]" "$TMP/emu.log")" = 3 ] || { echo "media + 2 ring tones activated: $(grep -cF "CP setAudioActivationState $CP 1 [('hw:imxesai,1', 0, 3, 1, 2)]" "$TMP/emu.log"), want 3"; ok=0; }
check "$TMP/hmi3.log" "carplay: hfc on (type 4, 16000 Hz): not sent"
check "$TMP/hmi3.log" "carplay: hfc off (type 4, 16000 Hz): not sent"
# video accepted with the boot capture's display (the daemon had none, as on the car)
check "$TMP/hmi3.log" "carplay: setVideoActivationState($CP,1,?ivi-name=CARPLAY_MAIN_ZONE&opaque=1) -> 0"
check "$TMP/hmi3.log" "carplay: video status 1"
# night mode: CarPlay's daemon told, the file for nachmi-aa made and removed
check "$TMP/emu.log" "CP setDayNightState 2"
check "$TMP/emu.log" "CP setDayNightState 1"
[ -n "$night" ] && [ -n "$day" ] || { echo "night file: made $night, removed $day"; ok=0; }
# now playing: the iPhone through mms
check "$TMP/hmi3.log" "projection: now playing: CarPlay artist - Lumière"
check "$TMP/emu.log" "MMS GetArtwork $CP 0 4"
[ "$(grep -c "projection: now playing: nothing" "$TMP/hmi3.log")" -ge 1 ] || { echo "CarPlay song not cleared at the unplug"; ok=0; }
grep -q "adapter gave up" "$TMP/emu.log" && { echo "an adapter expired"; ok=0; }
if [ $ok = 1 ]; then echo "cp-check: OK"; else echo "cp-check: FAIL"; grep "^AAP\|^CP" "$TMP/emu.log"; grep " aa: \| carplay: " "$TMP/hmi2.log" "$TMP/hmi3.log"; exit 1; fi
