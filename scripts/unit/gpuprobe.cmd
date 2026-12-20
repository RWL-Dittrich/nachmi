#!/bin/sh
# gpuprobe.cmd - where the frame time goes while our HMI animates (owner, 2026-11-06: the launch effect makes only
# 25-36 fps at 50 Hz whatever part is left out, and the fpsbench `rects` scene only 39 fps; "there should be a
# reason"). Run it next to our HMI (boot start or nachmi.cmd), parked, and do the Performance frame-rate test
# (tap the FPS readout 4 times) while it samples.
# Reads only. The one change: debugfs is mounted at /sys/kernel/debug if it is not (gone at the next reboot).
# Writes GPUPROBE.log on the stick:
#   1. clocks as they run: CPU (cpufreq), the clock tree (GPU 3D core/shader, AXI, MMDC = DDR, IPU, LDB), galcore's
#      own clk/info, the bus-frequency mode, temperatures
#   2. 75 samples, one a second: per thread of nachmi-hmi the CPU % (HZ 100; the GUI thread is "nachmi-hmi", the
#      scene graph's own render thread "QSGRenderThread" if Qt uses one), the compositor's CPU %, all cores' busy %,
#      the GPU's On/Idle time from galcore (gc/idle), the SoC temperature
# The loader blinks 3 times when it starts this; 5 quick blinks = done (about 80 s).
M="$1"
mount -o remount,rw "$M" 2>/dev/null
exec >"$M/GPUPROBE.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== gpuprobe $(date), uptime $(cut -d' ' -f1 /proc/uptime) s"
D=/sys/kernel/debug
grep -q " $D debugfs" /proc/mounts || { mount -t debugfs none $D && echo "debugfs mounted (until the next reboot)"; }
W=/tmp/nachmi-gpuprobe
rm -rf $W; mkdir -p $W

echo "--- CPU"
for c in /sys/devices/system/cpu/cpu[0-9]; do
    echo "$(basename $c): $(cat $c/cpufreq/scaling_governor 2>&1) $(cat $c/cpufreq/scaling_cur_freq 2>&1) kHz"
done
echo "--- clock tree (name, enable count, prepare count, rate Hz)"
grep -i -E "gpu|axi|mmdc|ipu|ldb|ahb|pre|prg|arm|pll2|pll3|pll5|vpu" $D/clk/clk_summary 2>&1 | head -60
echo "--- galcore"
ls $D/gc 2>&1 | tr '\n' ' '; echo
for f in clk info meminfo; do [ -r $D/gc/$f ] && { echo "[gc/$f]"; cat $D/gc/$f 2>&1 | head -30; }; done
for f in /sys/bus/platform/drivers/galcore/*/gpu* /sys/module/galcore/parameters/gpu3DMinClock \
         /sys/module/galcore/parameters/powerManagement /sys/module/galcore/parameters/gpuProfiler; do
    [ -r "$f" ] && echo "$f: $(cat "$f" 2>&1)"
done
echo "--- bus frequency"
for f in $(find /sys/devices -maxdepth 4 -name "*busfreq*" 2>/dev/null); do
    echo "$f:"; ls "$f" 2>&1 | tr '\n' ' '; echo
    for g in "$f"/*; do [ -f "$g" ] && [ -r "$g" ] && echo "  $(basename "$g"): $(head -c 200 "$g" 2>&1 | tr '\n' ' ')"; done
done
dmesg | grep -i -E "busfreq|bus freq|ddr|mmdc|galcore|gpu" | tail -15
echo "--- temperatures"
for z in /sys/class/thermal/thermal_zone*; do echo "$(basename $z) $(cat $z/type 2>&1): $(cat $z/temp 2>&1)"; done

P=$(pidof nachmi-hmi | cut -d' ' -f1)
C=$(pidof wayland-viv-compositor | cut -d' ' -f1)
echo "--- processes: nachmi-hmi ${P:-NOT RUNNING}, compositor ${C:-not found}"
[ -n "$P" ] && { echo "threads:"; for t in /proc/$P/task/*; do echo "  $(basename $t) $(cat $t/comm)"; done; }
[ -n "$P" ] && tr '\0' '\n' </proc/$P/environ 2>/dev/null | grep -E "^(QSG|QT_|QML|GPU_|FB_|EGL|WAYLAND)"

# one line per thread: "tid comm ticks" (comm with spaces as _)
snap() {
    for s in /proc/$1/task/*/stat; do cat "$s" 2>/dev/null; echo; done | awk 'NF {
        a = index($0, "("); b = 0
        for (i = length($0); i > 0; i--) if (substr($0, i, 1) == ")") { b = i; break }
        comm = substr($0, a + 1, b - a - 1); gsub(/ /, "_", comm)
        split(substr($0, b + 2), f, " ")
        print $1, comm, f[12] + f[13] }'
}
cpu() { awk '/^cpu / { print $2 + $3 + $4 + $6 + $7 + $8, $5 }' /proc/stat; }  # busy, idle ticks (all cores)

echo "--- samples, one a second for 75 s: tap the FPS readout on Performance now (4 taps, 6 s each)"
[ -n "$P" ] && snap $P >$W/prev
[ -n "$C" ] && snap $C >$W/cprev
cpu >$W/sprev
cat $D/gc/idle >/dev/null 2>&1  # reading it starts a new period
i=0
while [ $i -lt 75 ]; do
    sleep 1; i=$((i + 1))
    line="t=$i"
    if [ -n "$P" ]; then
        snap $P >$W/now
        line="$line hmi:$(awk 'FNR == NR { p[$1] = $3; next } ($1 in p) { d = $3 - p[$1]; if (d >= 3) printf " %s=%d", $2, d }' $W/prev $W/now)"
        mv $W/now $W/prev
    fi
    if [ -n "$C" ]; then
        snap $C >$W/cnow
        line="$line | comp=$(awk 'FNR == NR { p[$1] = $3; next } ($1 in p) { s += $3 - p[$1] } END { print s + 0 }' $W/cprev $W/cnow)"
        mv $W/cnow $W/cprev
    fi
    cpu >$W/snow
    line="$line | all=$(awk 'FNR == NR { b = $1; i = $2; next } { db = $1 - b; di = $2 - i; printf "%d%%", (db + di) ? 100 * db / (db + di) : 0 }' $W/sprev $W/snow)"
    mv $W/snow $W/sprev
    # galcore's idle file: times in each power state since the last read (On = running)
    g=$(cat $D/gc/idle 2>/dev/null | awk -F: '{ gsub(/[^0-9]/, "", $2); v[$1] = $2 } END {
        t = v["End"] - v["Start"]; if (t > 0) printf "%d%% on, %d%% idle", 100 * v["On"] / t, 100 * v["Idle"] / t; else print "?" }')
    line="$line | gpu=${g:-?} | temp=$(cat /sys/class/thermal/thermal_zone0/temp 2>/dev/null)"
    echo "$line"
done
echo "--- galcore idle file as read (format check)"
cat $D/gc/idle 2>&1 | head -8
echo "=== done $(date)"
rm -rf $W
sync
i=0; while [ $i -lt 5 ]; do echo 1 >/sys/class/graphics/fb0/blank 2>/dev/null; sleep 0.2; echo 0 >/sys/class/graphics/fb0/blank 2>/dev/null; sleep 0.3; i=$((i + 1)); done
