#!/bin/sh
# The phone's turns to the instrument cluster (ClusterNav, NavExport; ADR-0022) against the emulator: laptop build,
# off-screen, private D-Bus session bus. nachmi-aa's guidance file is written here in its place (made-up values).
# 1. Guidance on (a turn left, 450 m then 150 m): every family goes out with the turn's values, repeated each second.
# 2. Guidance over: once more with the "no guidance" values, then nothing.
# 3. The cluster's view (774) goes to nachmi-aa as "cluster-view <n>" (its key FIFO, read here).
# 4. NACHMI_WRITES=none: nothing for the cluster.
set -e
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
EMU=$R/tools-src/car-emulator/emulator.py
HMI=$R/newhmi/build-host/nachmi-hmi
PORT=8828
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"
cleanup() { kill $EP $HP $KP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; rm -rf "$TMP"; }
trap cleanup EXIT
/usr/bin/python3 "$EMU" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "clusternav-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done
raw() { curl -s -X POST -d "{\"id\":$1,\"hex\":\"$2\"}" http://127.0.0.1:$PORT/api/raw >/dev/null; }
mkfifo "$TMP/keys"
(exec <>"$TMP/keys"; exec cat >"$TMP/keys.txt") & KP=$!  # read-write: no end of file when a writer closes
hmi() {
    env DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen NACHMI_AA_NAV=$TMP/nav \
        NACHMI_AA_KEYS=$TMP/keys "$@" "$HMI" "$R/newhmi/qml/main.qml" >"$TMP/hmi.log" 2>&1 & HP=$!
}
nav() { printf "status=%s\nmaneuver=7\nexit=0\nangle=0\nroad=Example Road\ncue=\ndistance=%s\ndistance_text=\nunit=1\nstep_s=20\nlanes=\ndest_m=4200\neta=\neta_s=600\nseq=%s\n" "$1" "$2" "$3" >"$TMP/nav.tmp"; mv "$TMP/nav.tmp" "$TMP/nav"; }

raw 774 03                     # the cluster shows its window view
hmi; sleep 3
nav active 450 1; sleep 1
nav active 150 2; sleep 3      # the repeats
nav inactive -1 3; sleep 1.5
kill $HP; wait $HP 2>/dev/null || true
cp "$TMP/emu.log" "$TMP/emu1.log"

hmi NACHMI_WRITES=none; sleep 2
nav active 300 4; sleep 2
kill $HP; wait $HP 2>/dev/null || true

ok=1
check() { grep -qF -- "$2" "$1" || { echo "missing in $(basename "$1"): $2"; ok=0; }; }
E=$TMP/emu1.log
# 0x169: guidance on, turn left (6), dest 4 km, 150 m = code 11, arrival 10 min from now
check "$E" "NAVEXPORT 91=01 92=00 93=06 94=3fff 95=01 96=01 97=0004 98=000b"
check "$E" "NAVEXPORT 302=01 303=0b"                       # rosace: shown, 150 m
check "$E" "NAVEXPORT 961=01 962=01 963=0b"                # zoom: type 1, shown, 150 m
check "$E" "989=4578616d706c6520526f616400"                # zoom: the road, UTF-8 + NUL
check "$E" "NAVEXPORT 958=02 959=01 960=4578616d706c6520526f616400"
check "$E" "NAVEXPORT 1017=01 1018=01 1019=0b"             # nav2 zoom
check "$E" "NAVEXPORT 1014=02 1015=01"
# 450 m first (code 16), then 150 m with 3 of 8 bargraph segments lit (began at 450: 450 / 9 = 50 m a segment)
check "$E" "NAVEXPORT 91=01 92=00 93=06 94=3fff 95=01 96=01 97=0004 98=0010"
check "$E" "964=00 965=00 966=00 967=00 968=00 969=01 970=01 971=01"
[ "$(grep -c "^NAVEXPORT 91=01 .* 98=000b" "$E")" -ge 3 ] || { echo "0x169 not repeated each second: $(grep -c "^NAVEXPORT 91=01 .* 98=000b" "$E")"; ok=0; }
# guidance over: off, no arrow, no distances, no arrival time; the arrow gone from the detailed frames
check "$E" "NAVEXPORT 91=00 92=00 93=3f 94=3fff 95=00 96=00 97=3fff 98=1fff 99=1f 100=3f"
check "$E" "NAVEXPORT 961=01 962=00 963=1a"
[ "$(grep "^NAVEXPORT" "$E" | tail -1 | cut -c1-14)" = "NAVEXPORT 1014" ] || { echo "something sent after the end values"; ok=0; }
check "$TMP/hmi.log" "cluster: turns to the cluster: off (car writes)"
grep -q "^NAVEXPORT 91=01 .* 98=000e" "$TMP/emu.log" && { echo "sent with NACHMI_WRITES=none"; ok=0; }
check "$TMP/keys.txt" "cluster-view 3"
if [ $ok = 1 ]; then echo "clusternav-check: OK"; else echo "clusternav-check: FAIL"; grep "^NAVEXPORT" "$E" | head -8; grep "cluster" "$TMP/hmi.log" | head; exit 1; fi
