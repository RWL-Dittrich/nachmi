#!/bin/sh
# Performance screen data (car/Performance; design PerformanceScreen) against the emulator's scripted launch: 0-100 in
# 8.00 s, 80-120 3.20 s, quarter mile 15.22 s at 190 km/h, turning left, then braking; the bests are stored. A second
# run without the gyro must fall back to the slider ("lateral none"); a third, on the real screen, must start the launch
# effect (flames, shake). Laptop build, off-screen. About 30 s.
set -e
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
PORT=8806
TMP=$(mktemp -d)
eval "$(DISPLAY= dbus-launch --sh-syntax)"
cleanup() { kill $EP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; rm -rf "$TMP"; }
trap cleanup EXIT
NACHMI_MMS_DIR=$TMP/mms /usr/bin/python3 "$R/tools-src/car-emulator/emulator.py" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "perf-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done
drive() { curl -s -X POST -d "{\"profile\":\"launch\",\"gyro\":$1}" http://127.0.0.1:$PORT/api/drive >/dev/null; }
hmi() {
    DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen NACHMI_STATE=$TMP/s.json \
        timeout $2 "$R/newhmi/build-host/nachmi-hmi" "$D/perf-probe.qml" >"$TMP/$1.log" 2>&1
}
hmi run 40 & HP=$!
sleep 1.5; drive true
wait $HP || true
drive false; sleep 0.3
hmi nogyro 4 || true
cp "$TMP/performance.json" "$TMP/after-reset.json"  # the third run drives on and stores again
# the launch effect (main.qml launchOn: flames and shake) on the real screen during a second launch
(sleep 1.5; drive true) &
# with the effect in windows of its own, as on the car (main.qml fxWindows; here plain windows)
printf '{"fpsCounter": true}' >"$TMP/system.json"  # the per-second log needs the counter (Developer settings)
DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen NACHMI_STATE=$TMP/s.json NACHMI_FX_WINDOWS=1 \
    timeout 35 "$R/newhmi/build-host/nachmi-hmi" module:Performance delay:22000 out:$TMP/shot.png "$D/shot.qml" >"$TMP/launch.log" 2>&1 || true
# the benchmark (main.qml benchTap, perf.bench): the scripted drive through the effect windows, and nothing of it kept
mkdir -p "$TMP/bench"
printf '{"0-50": 3.33, "flames": true, "flameColour": 1, "meter": 0, "pulls": [{"at": "2026-11-06T12:00:00", "g": [0,0,0,0,0.44,0.40,0.35,0,0,0,0,0,0,0,0,0,0,0,0,0]}]}' >"$TMP/bench/performance.json"
cp "$TMP/bench/performance.json" "$TMP/bench/before.json"
DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen NACHMI_STATE=$TMP/bench/s.json NACHMI_FX_WINDOWS=1 \
    timeout 100 "$R/newhmi/build-host/nachmi-hmi" module:Performance bench delay:80000 out:$TMP/bench.png "$D/shot.qml" >"$TMP/bench.log" 2>&1 || true
ok=1
check() { grep -qF -- "$2" "$TMP/$1.log" || { echo "missing in $1: $2"; ok=0; }; }
check run "perf: self-check ok"
check run "perf: shown, polling every 50 ms"
check run "perf: lateral from gyro"
check run "perf: done: 0-50 4.00 s, 0-100 8.00 s, 80-120 3.20 s, quarter 15.22 s @ 190.3"
check run "probe: mid running live true"
check run "probe: end done lateral true left true right true accel true brake true"
check run "probe: best 4.00,8.00,3.20,15.22,-1.00"
check run "perf: pull kept (km/h:g) "  # the scripted launch is a hard pull (PerformanceCalibration)
check run "perf: calibration from 1 pulls"
check nogyro "perf: lateral none (no gyro)"
check nogyro "probe: best 4.00,8.00,3.20,15.22,-1.00"  # stored by the first run
check launch "performance: launch on"
check launch ", UI "  # the effect windows' frames are counted apart from ours
check launch "performance: brake/turn shake on"  # the scripted left turn / braking at the end of the run
check bench "perf: bench started"
check bench "perf: bench done"
check bench "bench summary: pull1 (all): effect "
check bench "bench summary: pull4 (no shake): effect "
check bench "bench summary: turn: effect "
check bench "performance: brake/turn shake on"
cmp -s "$TMP/bench/before.json" "$TMP/bench/performance.json" || { echo "the bench changed performance.json"; ok=0; }
# PerformanceSettings: the resets and choices of the second run (performance.json as it left it)
check nogyro "probe: after reset -1.00,-1.00,-1.00,-1.00,-1.00 peak 0 colour 2 meter 2 flames true"
check nogyro "perf: calibration reset"
/usr/bin/python3 -c "import json,sys; m=json.load(open(sys.argv[1])); sys.exit(not (m['flameColour']==2 and m['meter']==2 and m['flames'] and m['pulls'] == [] and '0-50' not in m))" \
    "$TMP/after-reset.json" || { echo "performance.json after the resets: $(cat "$TMP/after-reset.json")"; ok=0; }
if [ $ok = 1 ]; then echo "perf-check: OK"; else echo "perf-check: FAIL"; grep "perf:\|probe:\|qml\|QML" "$TMP/run.log" "$TMP/nogyro.log" | head -40; exit 1; fi
