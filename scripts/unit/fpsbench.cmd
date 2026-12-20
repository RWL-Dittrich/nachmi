#!/bin/sh
# fpsbench.cmd - stop the whole vendor HMI, then sweep the compositor frame rate and measure CPU load.
#
# Needs on the stick:  nachmi/qmlrun  nachmi/bench.qml   (built by tools-src/qmlrun/build.sh)
# Writes on the stick: FPSBENCH.log, nachmi/fb-fps.raw (one /dev/fb0 dump, confirms our window is visible)
# On the unit:         /run/prohibit_service_start while the HMI is down (vendor app-shutdown flag; tmpfs),
#                      compositor refresh interval set per pass with xs-output-control and restored to 2.
#                      Only systemctl stop/start, no enable/disable/mask, no remount, no /var or /Data writes.
#                      A reboot undoes everything.
# While it runs:       no vendor HMI for ~2.5 min (no reversing camera, no climate screen). Park the car.
# The fix vs before:   it does NOT stop anything until the system is fully booted AND quiet -
#                      oip-cpi-fullUserMode.target active, no queued jobs, uptime >= 90 s, CPU < BUSY_MAX for
#                      2 s - and then confirms every HMI unit is actually down before it measures. Last time
#                      the stop raced staged boot (navapp was still starting) and navapp ended up failed.
# Measures per pass:   bench fps (confirms the rate), system busy %, compositor %core, our client %core, temp.
#                      With the HMI down the compositor composes only our fullscreen window, so these numbers
#                      are the cost of OUR HMI at each rate, not the vendor's.
# On the panel:        3 blinks (loader) ... HMI gone ~2.5 min ... HMI back ... 5 quick blinks = done, pull it.
#                      2 slow blinks instead = aborted before stopping anything (see log).

M="$1"
mount -o remount,rw "$M" 2>/dev/null
exec >"$M/FPSBENCH.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH XDG_RUNTIME_DIR=/tmp
echo "=== fpsbench $(date) ==="
id; uname -a; uptime

W=/tmp/nachmi-fps
FLAG=/run/prohibit_service_start
SM=ovip-sys-hmi-uifwksurfacemanager.service
CORE="ovip-sys-hmi-uifwkmasterprocess.service ovip-sys-hmi-uifwkappprocess.service ovip-sys-hmi-systemapp.service"
INTERVALS="1 2 4"       # refresh interval N -> ~49.65/N fps (1=50, 2=25/default, 4=12.5)
DEFAULT_INTERVAL=2      # vendor default, restored before the HMI comes back
LIMIT=40               # seconds before one pass is killed (bench needs ~17 s)
BOOT_WAIT=240          # max seconds to wait for boot + quiescence before giving up
STOP_WAIT=40           # max seconds to wait for every HMI unit to actually be down
SAMPLE=2               # seconds of the steady-state CPU sample, taken ~8 s into each pass
BUSY_MAX=55            # % system-busy ceiling that counts as "settled enough to measure"

# End signal on the panel: $1 blinks of $2 s dark / $3 s light. Backlight levels are put back as they were.
blinks() {
    i=0
    while [ $i -lt "$1" ]; do
        for b in /sys/class/backlight/*/brightness; do
            s=/tmp/nachmi-bl-$(basename "${b%/brightness}")
            [ -w "$b" ] && cat "$b" >"$s" && echo 0 >"$b"
        done 2>/dev/null
        echo 1 >/sys/class/graphics/fb0/blank 2>/dev/null; sleep "$2"
        echo 0 >/sys/class/graphics/fb0/blank 2>/dev/null
        for b in /sys/class/backlight/*/brightness; do
            s=/tmp/nachmi-bl-$(basename "${b%/brightness}")
            [ -s "$s" ] && cat "$s" >"$b" && rm -f "$s"
        done 2>/dev/null
        sleep "$3"; i=$((i + 1))
    done
}
# 2 slow blinks = aborted before stopping anything.
abort() { echo "ABORT: $*, HMI untouched"; sync; blinks 2 1 1; exit 1; }

for f in qmlrun bench.qml; do
    [ -f "$M/nachmi/$f" ] || abort "$M/nachmi/$f missing"
done
[ -S /tmp/wayland-0 ] || abort "no Wayland socket /tmp/wayland-0"
[ -x /usr/bin/xs-output-control ] || abort "xs-output-control not found"   # this ash has no `command` builtin
[ -e "$FLAG" ] && abort "$FLAG already exists (vendor shutdown in progress?)"

# /proc CPU helpers. read_cpu prints "total idle" (jiffies; used only as a ratio, so HZ-independent).
read_cpu() { awk '/^cpu /{t=0; for (i=2;i<=NF;i++) t+=$i; print t, ($5+$6); exit}' /proc/stat; }
uptime_s() { awk '{print $1; exit}' /proc/uptime; }
# utime+stime for a pid. comm (field 2) may hold spaces/parens and is truncated to 15 chars, so drop
# everything up to the last ")": utime/stime are then the 12th/13th remaining fields. %core assumes HZ=100.
pid_jiffies() {
    [ -r "/proc/$1/stat" ] || { echo 0; return; }
    sed 's/.*) //' "/proc/$1/stat" 2>/dev/null | awk '{print ($12+$13); exit}'
}
soc_temp() {
    for t in /sys/class/thermal/thermal_zone*/temp; do
        [ -r "$t" ] && awk '{printf "%.1f", $1/1000; exit}' "$t" && return
    done
    echo na
}
NCPU=$(grep -c '^processor' /proc/cpuinfo 2>/dev/null); [ -n "$NCPU" ] || NCPU=1
COMP=$(pidof wayland-viv-compositor | awk '{print $1}')
echo "cpus=$NCPU compositor_pid=${COMP:-none} HZ assumed 100"
[ -n "$COMP" ] || abort "compositor not running"

# Wait for boot to really finish AND the system to go quiet before stopping anything.
# "staged boot inactive" was not enough last time: staged-boot.sh backgrounds its service starts and exits,
# so apps were still coming up. oip-cpi-fullUserMode.target active is its last step; add jobs-idle, an uptime
# floor, and a measured CPU-idle check.
echo "--- waiting for full boot + quiescence"
n=0
while :; do
    tgt=$(systemctl is-active oip-cpi-fullUserMode.target 2>/dev/null)
    jobs_done=no; systemctl list-jobs --no-pager | grep -q "No jobs running" && jobs_done=yes
    up=$(awk '{printf "%d", $1; exit}' /proc/uptime)
    busy=na
    if [ "$tgt" = active ] && [ "$jobs_done" = yes ] && [ "$up" -ge 90 ]; then
        set -- $(read_cpu); t0=$1; i0=$2; sleep "$SAMPLE"; set -- $(read_cpu); t1=$1; i1=$2
        busy=$(awk -v t0=$t0 -v i0=$i0 -v t1=$t1 -v i1=$i1 'BEGIN{dt=t1-t0; if(dt<=0){print 100}else{printf "%.0f",(1-(i1-i0)/dt)*100}}')
        n=$((n + SAMPLE))
        echo "  t=${n}s target=$tgt jobs_done=$jobs_done uptime=${up}s busy=${busy}%"
        [ "$busy" -le "$BUSY_MAX" ] && break
    else
        echo "  t=${n}s target=$tgt jobs_done=$jobs_done uptime=${up}s (not ready)"
        sleep 5; n=$((n + 5))
    fi
    [ $n -ge $BOOT_WAIT ] && abort "not settled after ${BOOT_WAIT}s (target=$tgt jobs_done=$jobs_done busy=${busy}%)"
done
echo "settled after ${n}s: uptime=$(uptime_s)s busy=${busy}%"

rm -rf "$W"; mkdir -p "$W"
cp "$M/nachmi/qmlrun" "$M/nachmi/bench.qml" "$W/"
chmod 755 "$W/qmlrun"
cd "$W"

# HMI = every unit that runs a Wayland client (same definition as the vendor's /usr/bin/recovery).
grep -l 'platform wayland' /etc/systemd/system/*.service /lib/systemd/system/*.service 2>/dev/null \
    | xargs -n1 basename | sort -u >"$W/wayland-units"
: >"$W/hmi-units"
for u in $(cat "$W/wayland-units"); do
    [ "$(systemctl is-active "$u")" = active ] && echo "$u" >>"$W/hmi-units"
done
echo "--- HMI units to stop ($(wc -l <"$W/hmi-units")):"; cat "$W/hmi-units"

active_units() { systemctl list-units --type=service --full --no-legend --no-pager | awk '$3 == "active" {print $1}' | sort; }
nhm_counts() {   # fail count of the current lifecycle per unit (what vendor recovery counts)
    for u in $(cat "$W/hmi-units") $SM; do
        echo "$u $(dbus-send --system --print-reply --dest=org.genivi.NodeHealthMonitor /org/genivi/NodeHealthMonitor \
            org.genivi.NodeHealthMonitor.Info.ReadAppStatistics string:"$u" int32:5 2>&1 | awk '/uint32/{printf "%s ", $2} /Error/{print}')"
    done
}
active_units >"$W/active-before"
nhm_counts >"$W/nhm-before"
echo "--- failed units before"; systemctl --failed --no-pager --no-legend

restore() {
    trap - EXIT INT TERM HUP
    [ -n "$BP" ] && kill "$BP" 2>/dev/null
    echo "=== restoring HMI $(date)"
    xs-output-control -o 0 -i "$DEFAULT_INTERVAL" >/dev/null 2>&1; echo "refresh interval -> $DEFAULT_INTERVAL (rc=$?)"
    rm -f "$FLAG"; echo "flag removed: $([ -e "$FLAG" ] && echo NO || echo yes)"
    # -x only works with -F on BusyBox 1.21.1 grep
    grep -qxF "$SM" "$W/active-before" && { systemctl start "$SM"; echo "start $SM rc=$?"; }
    systemctl start $CORE; echo "start core HMI rc=$?"
    active_units >"$W/active-now"
    rest=$(grep -vxF -f "$W/active-now" "$W/active-before")
    [ -n "$rest" ] && { systemctl start $rest; echo "start $(echo $rest | wc -w) other units rc=$?"; }
    n=0
    while [ $n -lt 60 ]; do
        active_units >"$W/active-after"
        missing=$(grep -vxF -f "$W/active-after" "$W/active-before")
        [ -z "$missing" ] && break
        sleep 5; n=$((n + 5))
    done
    if [ -z "$missing" ]; then echo "HMI restored: yes"; else echo "HMI restored: NO, still inactive:"; echo "$missing"; fi
    [ -z "$missing" ] || echo "If the screen stays wrong: switch the car off and on again (nothing was changed permanently)."
    echo "--- failed units after"; systemctl --failed --no-pager --no-legend
    echo "--- /var/lib/systemd/system_status.txt (last 10 lines)"; tail -10 /var/lib/systemd/system_status.txt 2>&1
    nhm_counts >"$W/nhm-after"
    new=$(awk 'NR==FNR {b[$1]=$2; next} ($2+0) > (b[$1]+0) {print $1 " " b[$1] "->" $2}' "$W/nhm-before" "$W/nhm-after")
    echo "new NHM failures: ${new:-none}"
    cp "$W"/fb-*.raw "$M/nachmi/" 2>/dev/null
    echo "=== SUMMARY (HMI stopped; compositor composes only our fullscreen window)"
    for iv in $INTERVALS; do
        meas=$(grep -h "fps=" "$W/pass-$iv.out" 2>/dev/null | awk -F'fps=' '{split($2,a," "); s+=a[1]; c++} END{if(c)printf "%.1f", s/c; else print "na"}')
        exp=$(awk -v n=$iv 'BEGIN{printf "%.1f", 49.65/n}')
        echo "interval=$iv exp=${exp}fps meas=${meas}fps | $(cat "$W/cpu-$iv.txt" 2>/dev/null) | $(cat "$W/temp-$iv.txt" 2>/dev/null)"
    done
    echo "=== done $(date) ==="
    sync
    blinks 5 0.2 0.3        # 5 quick blinks = finished, pull the stick
}
trap restore EXIT
trap 'exit 1' INT TERM HUP

echo "=== stopping HMI $(date)"
touch "$FLAG" || { echo "cannot create $FLAG"; exit 1; }
t=$(date +%s)
systemctl stop $(cat "$W/hmi-units"); echo "stop wayland units rc=$? in $(($(date +%s) - t))s"
systemctl stop "$SM"; echo "stop $SM rc=$?"

# Wait until every HMI unit is actually down before measuring (the point of this run).
echo "--- waiting for the HMI to be fully down"
n=0
while [ $n -lt $STOP_WAIT ]; do
    still=""
    for u in $(cat "$W/hmi-units") "$SM"; do
        s=$(systemctl is-active "$u"); [ "$s" = inactive ] || [ "$s" = failed ] || still="$still $u($s)"
    done
    [ -z "$still" ] && break
    sleep 2; n=$((n + 2))
done
if [ -n "$still" ]; then
    echo "NOT down after ${STOP_WAIT}s:$still -- skipping benchmark, restoring"
    exit 1
fi
echo "HMI down after ${n}s. Remaining Wayland clients:"; ps | grep 'platform wayland' | grep -v grep
failed_now=$(systemctl --failed --no-pager --no-legend | awk '{for(i=1;i<=NF;i++) if($i ~ /\.(service|target|socket)$/){print $i; break}}' | tr '\n' ' ')
echo "failed units after stop: ${failed_now:-none}"

set_interval() { xs-output-control -o 0 -i "$1" >"$W/xsctl.out" 2>&1; echo "set refresh interval -> $1 (rc=$?): $(cat "$W/xsctl.out")"; }
fbdump() { cat /dev/fb0 >"$W/fb-$1.raw" 2>/dev/null; echo "fb dump $1: $(wc -c <"$W/fb-$1.raw") bytes"; }

run_pass() {   # $1 = refresh interval
    iv=$1
    echo "=== pass interval=$iv  (~$(awk -v n=$iv 'BEGIN{printf "%.1f", 49.65/n}') fps expected)  $(date)"
    set_interval "$iv"
    sleep 1
    QSG_INFO=1 QMLRUN_IVI_ID=nachmi ./qmlrun -platform wayland "$W/bench.qml" >"$W/pass-$iv.out" 2>&1 &
    BP=$!
    sleep 8                                       # let the rate and the scene settle
    [ "$iv" = "$(echo $INTERVALS | awk '{print $1}')" ] && fbdump fps    # one dump, first pass
    if kill -0 "$BP" 2>/dev/null; then
        set -- $(read_cpu); ct0=$1; ci0=$2
        cj0=$(pid_jiffies "$COMP"); qj0=$(pid_jiffies "$BP"); u0=$(uptime_s); tp0=$(soc_temp)
        sleep "$SAMPLE"
        set -- $(read_cpu); ct1=$1; ci1=$2
        cj1=$(pid_jiffies "$COMP"); qj1=$(pid_jiffies "$BP"); u1=$(uptime_s); tp1=$(soc_temp)
        printf "temp before=%sC after=%sC\n" "$tp0" "$tp1" | tee "$W/temp-$iv.txt"
        awk -v ct0=$ct0 -v ci0=$ci0 -v ct1=$ct1 -v ci1=$ci1 -v cj0=$cj0 -v cj1=$cj1 \
            -v qj0=$qj0 -v qj1=$qj1 -v u0=$u0 -v u1=$u1 -v n=$NCPU -v iv=$iv \
            'function pos(x){return x<0?0:x}
             BEGIN{dt=ct1-ct0; el=u1-u0;
                   busy=(dt>0)?(1-(ci1-ci0)/dt)*100:-1;
                   comp=(el>0)?pos(cj1-cj0)/el:-1;
                   qml=(el>0)?pos(qj1-qj0)/el:-1;
                   printf "CPU interval=%s sample=%.1fs system_busy=%.1f%% (of %d cores) compositor=%.1f%%core client_qmlrun=%.1f%%core\n", iv, el, busy, n, comp, qml}' \
            | tee "$W/cpu-$iv.txt"
    else
        echo "WARN qmlrun exited before the CPU sample (see pass-$iv.out)"
    fi
    n=0
    while kill -0 "$BP" 2>/dev/null && [ $n -lt $LIMIT ]; do sleep 1; n=$((n + 1)); done
    kill -0 "$BP" 2>/dev/null && { echo "TIMEOUT, killing"; kill "$BP" 2>/dev/null; sleep 1; kill -9 "$BP" 2>/dev/null; }
    BP=
    grep -E 'IVI: (registered|compositor|no )|RESULT|BENCH_DONE|SCREEN|GL_RENDERER' "$W/pass-$iv.out"
}

for iv in $INTERVALS; do run_pass "$iv"; done
# restore() runs on exit: sets interval back to 2, restarts the HMI, prints the summary
