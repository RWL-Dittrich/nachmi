#!/bin/sh
# Bluetooth calls (src/phone/PhoneCalls; notes/bluetooth-calls.md) against the emulator's fake TelephonyService and
# AudioManager: ringing routes the phone's ring tone (92 -> 3), answering routes the call (10 -> 3) and the car
# microphone (11 -> 21; the first 10 -> 3 is refused once and tried again), hanging up removes them; mute, a keypad key, decline. Laptop build, off-screen.
set -e
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
PORT=8802
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"
cleanup() { kill $EP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; [ -n "$KEEP" ] && echo "logs: $TMP" || rm -rf "$TMP"; }
trap cleanup EXIT
NACHMI_MMS_DIR=$TMP/mms /usr/bin/python3 "$R/tools-src/car-emulator/emulator.py" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "calls-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done
DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen NACHMI_STATE=$TMP/s.json \
    timeout 30 "$R/newhmi/build-host/nachmi-hmi" port:$PORT "$D/calls-probe.qml" >"$TMP/hmi.log" 2>&1 || true
ok=1
check() { grep -qF -- "$2" "$1" || { echo "missing in $(basename "$1"): $2"; ok=0; }; }
for want in "probe: idle '' phone Galaxy S26 Ultra" "calls: ring state 1" "calls: audio route 92->3: connection 101" "calls: audio route 10->3: result 7 failed" \
            "probe: ringing incoming 0611111111" "calls: audio route 10->3: connection" "calls: audio route 11->21: connection" \
            "calls: audio route 101 disconnected" "probe: answered active since true" "calls: microphone muted" "probe: muted true" \
            "probe: ended '' muted false" "calls: microphone on" "probe: declined ''"; do
    check "$TMP/hmi.log" "$want"
done
[ "$(grep -c 'calls: audio route 10[23] disconnected' "$TMP/hmi.log")" = 2 ] || { echo "call routes not both removed"; ok=0; }
for want in "TEL incoming" "TEL AnswerIncomingCall True" "TEL SendDtmf 5" "TEL ReleaseActiveCall" "TEL AnswerIncomingCall False"; do
    check "$TMP/emu.log" "$want"
done
check "$TMP/emu.log" "AudioManager.SetSystemProperty 7 1"
if [ $ok = 1 ]; then echo "calls-check: OK"; else echo "calls-check: FAIL"; grep "TEL\|AudioManager" "$TMP/emu.log"; grep "probe:\|calls:\|qml" "$TMP/hmi.log"; exit 1; fi
