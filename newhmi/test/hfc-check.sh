#!/bin/sh
# hfc and CarPlay calls (VendorCarPlay::hfc, hfcWait; car 2026-11-23: ack 0 on 4 of 6 calls): a fake hfc on FIFOs in
# NACHMI_HFC_DIR refuses the 1st, 3rd and 4th "on" (ack 0) and accepts the rest. As the vendor app was written:
# call 1: the HMI waits for hfc before it starts the call's audio, asks a second time after the refusal and starts the
#         audio once, after the ack 1, on the synchroloop ports;
# call 2: refused twice: the audio on the "default" devices, then on the synchroloop ports.
# Laptop build, off-screen, private bus, the emulator's fake CarPlay daemon.
set -e
export NACHMI_BTADDR=02:00:00:00:00:01  # made-up (ADR-0018)
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
PORT=8827
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"
cleanup() { kill $EP $HP $FP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; rm -rf "$TMP"; }
trap cleanup EXIT
mkfifo "$TMP/HFCWritePipe" "$TMP/HFCReadPipe"
/usr/bin/python3 -c '
import os, sys
d = sys.argv[1]; ons = 0
w = os.open(d + "/HFCWritePipe", os.O_RDWR)  # read and write: no end of file between requests
while True:
    b = bytearray(os.read(w, 20))
    on = int.from_bytes(b[4:8], "little") == 1
    ons += on
    b[16] = 0 if on and ons in (1, 3, 4) else 1
    o = os.open(d + "/HFCReadPipe", os.O_WRONLY); os.write(o, b); os.close(o)
' "$TMP" & FP=$!
NACHMI_MMS_DIR=${NACHMI_MMS_DIR:-$TMP/mms} /usr/bin/python3 "$R/tools-src/car-emulator/emulator.py" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
aa() { curl -s -X POST -d "{\"action\":\"$1\"}" http://127.0.0.1:$PORT/api/aa >/dev/null; }
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "hfc-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done
NACHMI_HFC_DIR=$TMP DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen \
    timeout 30 "$R/newhmi/build-host/nachmi-hmi" "$D/cp-probe.qml" >"$TMP/hmi.log" 2>&1 & HP=$!
sleep 2; aa cpplug; sleep 2
aa cpcall; sleep 5     # ring 0.5 s, on, ack 0, 1 s of waiting, on again, ack 1, audio
aa cpcallend; sleep 1.5
aa cpcall; sleep 4.5   # refused twice: 2 s, then the fallback
aa cpcallend; sleep 1.5
kill $HP; wait $HP 2>/dev/null || true
ok=1
count() { [ "$(grep -cF -- "$1" "$TMP/hmi.log")" = "$2" ] || { echo "'$1': $(grep -cF -- "$1" "$TMP/hmi.log") times, want $2"; ok=0; }; }
count "carplay: hfc on (type 4, 16000 Hz): sent" 4
count "carplay: hfc off (type 4, 16000 Hz): sent" 2
count "carplay: hfc ack 0" 3
count "carplay: hfc ack 1" 3
count "carplay: hfc refused the call twice" 1
count "carplay: hfc snapshot end" 3
CP=ipod_00008110-000A1C
PH="setAudioActivationState $CP 1 [('synchroloop-1-rx', 0, 4, 1, 1), ('synchroloop-0-tx', 0, 4, 1, 2)]"
DF="setAudioActivationState $CP 1 [('default', 0, 1, 1, 1), ('default', 0, 1, 1, 2)]"
[ "$(grep -cF "$PH" "$TMP/emu.log")" = 2 ] || { echo "call audio on the synchroloop ports: $(grep -cF "$PH" "$TMP/emu.log") times, want 2"; ok=0; }
[ "$(grep -cF "$DF" "$TMP/emu.log")" = 1 ] || { echo "fallback to the default devices: $(grep -cF "$DF" "$TMP/emu.log") times, want 1"; ok=0; }
# call 2: the default devices first, then the synchroloop ports
d=$(grep -nF "$DF" "$TMP/emu.log" | cut -d: -f1); l=$(grep -nF "$PH" "$TMP/emu.log" | tail -1 | cut -d: -f1)
[ -n "$d" ] && [ -n "$l" ] && [ "$l" -gt "$d" ] || { echo "fallback order: default at line $d, synchroloop at $l"; ok=0; }
# call 1: its audio only after hfc's ack 1
a=$(grep -n "carplay: hfc ack 1" "$TMP/hmi.log" | head -1 | cut -d: -f1)
s=$(grep -n "carplay: call audio start on synchroloop" "$TMP/hmi.log" | head -1 | cut -d: -f1)
[ -n "$a" ] && [ -n "$s" ] && [ "$s" -gt "$a" ] || { echo "call audio started before hfc's ack 1 (ack line $a, start line $s)"; ok=0; }
if [ $ok = 1 ]; then echo "hfc-check: OK"; else echo "hfc-check: FAIL"; grep " carplay: \| dipo: " "$TMP/hmi.log"; exit 1; fi
