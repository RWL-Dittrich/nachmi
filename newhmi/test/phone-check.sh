#!/bin/sh
# The phone app's data (src/phone/Contacts, PhoneCalls.dial; design PhoneContacts) against the emulator's fake cbManager
# (SQLite files as on the car) and TelephonyService: contacts, favourites, the call list, a caller's name by the last
# 7 digits, a sync request answered by new files, dialling. Laptop build, off-screen.
set -e
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
PORT=8803
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"
cleanup() { kill $EP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; [ -n "$KEEP" ] && echo "logs: $TMP" || rm -rf "$TMP"; }
trap cleanup EXIT
NACHMI_MMS_DIR=$TMP/mms /usr/bin/python3 "$R/tools-src/car-emulator/emulator.py" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "phone-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done
DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen NACHMI_STATE=$TMP/s.json \
    timeout 30 "$R/newhmi/build-host/nachmi-hmi" "$D/phone-probe.qml" >"$TMP/hmi.log" 2>&1 || true
ok=1
check() { grep -qF -- "$2" "$1" || { echo "missing in $(basename "$1"): $2"; ok=0; }; }
for want in "probe: start 9 contacts, first Anna Bakker mobile, favourites 3 Mam" "probe: calls 5 first missed Mam missed 2" \
            "probe: name Mam | unknown ''" "contacts: event 1,2 112233445566 10" "contacts: 10 contacts, 3 favourites, 5 calls" \
            "probe: synced 10 syncing false" "probe: missed now 0"; do
    check "$TMP/hmi.log" "$want"
done
check "$TMP/emu.log" "CB cbmSetStatus 4294967295 2 1 PIM_PHONE_BOOK -1"
check "$TMP/emu.log" "TEL Dial 0611111111"
if [ $ok = 1 ]; then echo "phone-check: OK"; else echo "phone-check: FAIL"; grep "CB\|TEL" "$TMP/emu.log"; grep "probe:\|contacts:\|calls:\|qml" "$TMP/hmi.log"; exit 1; fi
