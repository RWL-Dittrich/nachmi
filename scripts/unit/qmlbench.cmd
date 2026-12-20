#!/bin/sh
# qmlbench.cmd - Qt Quick GPU benchmark run next to the vendor HMI. No vendor service is stopped.
#
# Needs on the stick:  nachmi/qmlrun  nachmi/bench.qml   (built by tools-src/qmlrun/build.sh)
# Writes:              QMLBENCH.log on the stick; scratch files in /tmp/nachmi-bench (tmpfs).
# Nothing persistent:  starts one extra Wayland client and only reads system state. It does not
#                      stop, start or restart any unit: runs 1-2 showed staged boot restarts the
#                      HMI, and a *failed* HMI unit counts toward the vendor recovery's persistent
#                      crash history (4th crash -> DEL_PERS_APP_DATA). See notes/qmlrun-build.md.
# Success:             RESULT lines for list/rects/layers in both passes, "HMI untouched: yes",
#                      then "=== done ===". The window is likely hidden behind the HMI; the
#                      novsync pass still measures render cost.

M="$1"
mount -o remount,rw "$M" 2>/dev/null
L="$M/QMLBENCH.log"
exec >"$L" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== qmlbench $(date) ==="
id; uname -a; uptime

W=/tmp/nachmi-bench
HMI_UNITS="ovip-sys-hmi-uifwkmasterprocess.service ovip-sys-hmi-uifwkappprocess.service ovip-sys-hmi-systemapp.service"
LIMIT=60        # seconds before one benchmark pass is killed (it needs ~26 s)
IDLE_WAIT=180   # seconds to wait for staged boot to finish (results are skewed while it runs)

for f in qmlrun bench.qml; do
    [ -f "$M/nachmi/$f" ] || { echo "ABORT: $M/nachmi/$f missing"; sync; exit 1; }
done
[ -S /tmp/wayland-0 ] || { echo "ABORT: no Wayland socket /tmp/wayland-0"; sync; exit 1; }

n=0
while systemctl is-active ovip-sys-start-unfocussed-staged.service >/dev/null \
      || ! systemctl list-jobs --no-pager | grep -q "No jobs running"; do
    [ $n -ge $IDLE_WAIT ] && { echo "WARNING: still booting after ${IDLE_WAIT}s, results will be skewed"; break; }
    sleep 5; n=$((n + 5))
done
echo "waited ${n}s for boot; $(uptime)"

# Read-only health snapshot: HMI PIDs, failed units, vendor recovery log, NHM crash counters.
hmi_pids() { for u in $HMI_UNITS; do echo "$u $(systemctl show -p MainPID "$u")"; done; }
health() {
    echo "--- failed units"
    systemctl --failed --no-pager --no-legend
    echo "--- /var/lib/systemd/system_status.txt (last 15 lines)"
    tail -15 /var/lib/systemd/system_status.txt 2>&1
    echo "--- NHM fail counts per lifecycle (newest first)"
    for u in $HMI_UNITS; do
        echo "$u: $(dbus-send --system --print-reply --dest=org.genivi.NodeHealthMonitor /org/genivi/NodeHealthMonitor \
            org.genivi.NodeHealthMonitor.Info.ReadAppStatistics string:"$u" int32:5 2>&1 | awk '/uint32/{printf "%s ", $2} /Error/{print}')"
    done
}

rm -rf "$W"; mkdir -p "$W"
cp "$M/nachmi/qmlrun" "$M/nachmi/bench.qml" "$W/"
chmod 755 "$W/qmlrun"

echo "=== health before"
hmi_pids | tee "$W/pids-before"
health

# $1 = label, $2 = swap interval (1 = vsync as the user sees it, 0 = raw render throughput)
run_bench() {
    echo "=== benchmark $1"
    cd "$W"
    XDG_RUNTIME_DIR=/tmp HOME=/home/root QSG_INFO=1 QMLRUN_SWAP_INTERVAL=$2 \
        ./qmlrun -platform wayland "$W/bench.qml" >"$W/bench-$1.out" 2>&1 &
    BP=$!
    n=0
    while kill -0 "$BP" 2>/dev/null && [ $n -lt $LIMIT ]; do
        sleep 1; n=$((n + 1))
        # one CPU snapshot per scene: shows whether a scene is CPU- or GPU-bound
        case $n in 5|13|21) echo "--- top at ${n}s"; top -b -n 1 | head -12 ;; esac
    done
    if kill -0 "$BP" 2>/dev/null; then
        echo "TIMEOUT after ${LIMIT}s, killing benchmark"; kill "$BP"; sleep 1; kill -9 "$BP" 2>/dev/null
    else
        wait "$BP"; echo "benchmark exit rc=$?"
    fi
    cat "$W/bench-$1.out"
}
run_bench vsync 1
run_bench novsync 0

echo "=== health after"
hmi_pids >"$W/pids-after"
cat "$W/pids-after"
health
if cmp -s "$W/pids-before" "$W/pids-after"; then echo "HMI untouched: yes"; else echo "HMI untouched: NO (PIDs changed)"; fi

echo "=== RESULTS"
for f in "$W"/bench-*.out; do
    echo "[$(basename "$f" .out)]"
    grep -E 'RESULT|BENCH_DONE|SCREEN|GL_RENDERER|vsync:' "$f"
done
echo "=== done $(date) ==="
sync
