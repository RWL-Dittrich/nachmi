#!/bin/sh
# climdump.cmd - read-only snapshot of the vendor climate app, for mapping climate orders/signals offline.
#
# Needs on the stick:  nothing else. Car on, vendor HMI up (ClimateApplication running). No user input.
# Writes on the stick: CLIMDUMP.log and climdump/:
#                        maps.txt, status.txt          /proc/<pid>/maps and status of ClimateApplication
#                        mem-<start>-<end>.bin          its own writable memory: exe data/bss, [heap], anonymous
#                                                       rw mappings (holds the order -> signal-id QMaps)
#                        signals.txt, sensorinfo.txt    Sensor Framework getSignals/getSensorInfo for the ids the
#                                                       climate app itself registers (raw payload bytes)
#                        dbus-names.txt, climate-introspect.txt, structuredata.txt
#                                                       the climate app's decoded status line at the same moment
# On the unit:         only reads. /proc/<pid>/mem is read without ptrace-stopping the process; device and
#                      library mappings are never touched. D-Bus calls are getters the vendor apps use
#                      themselves, only for signal ids the climate app registers (no probing of unknown ids).
#                      Nothing is stopped, started or written outside the stick.
# Success:             "memory copied: N bytes", a getSignals reply with byte arrays, a getStructuredata
#                      reply, then "=== done ===".
# On the panel:        3 blinks (loader) ... ~1 min ... 5 quick blinks = done, pull it.

M="$1"
mount -o remount,rw "$M" 2>/dev/null
exec >"$M/CLIMDUMP.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== climdump $(date) ==="
id; uname -a; uptime

O="$M/climdump"
MAX_MB=512    # cap on memory copied to the stick
# signal ids the climate app registers/reads (car-controls/climate-endpoints.md, section 2.1)
IDS="407 482 634 637 639 641 642 643 644 645 646 647 648 649 650 651 653 654 655 656 659 685 718 719 720"
DS="dbus-send --system --print-reply"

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

PID=$(pidof ClimateApplication | awk '{print $1}')
[ -n "$PID" ] || { echo "ABORT: ClimateApplication not running"; sync; blinks 2 1 1; exit 1; }
EXE=$(readlink /proc/$PID/exe)
echo "pid=$PID exe=$EXE"
rm -rf "$O"; mkdir -p "$O"
cp /proc/$PID/maps "$O/maps.txt"
cp /proc/$PID/status "$O/status.txt"

echo "--- memory"
total=0
while read range perms off dev inode path; do
    [ "$perms" = rw-p ] || continue
    # the process's own data only: never GPU/device mappings (/dev/...), never shared libraries
    case "$path" in ""|"[heap]"|"$EXE") ;; *) continue ;; esac
    s=${range%-*}; e=${range#*-}
    start=$((0x$s)); len=$((0x$e - 0x$s))
    if [ $((total + len)) -gt $((MAX_MB * 1048576)) ]; then
        echo "skip $range ${path:-anon} $len bytes (over the ${MAX_MB} MB cap)"; continue
    fi
    if dd if=/proc/$PID/mem of="$O/mem-$s-$e.bin" bs=4096 skip=$((start / 4096)) count=$((len / 4096)) 2>"$O/dd.err"; then
        echo "dumped $range ${path:-anon} $len bytes, got $(wc -c <"$O/mem-$s-$e.bin")"
        total=$((total + len))
    else
        echo "FAILED $range ${path:-anon}: $(tail -1 "$O/dd.err")"
    fi
done <"$O/maps.txt"
echo "memory copied: $total bytes"
sync

echo "--- sensor framework"
$DS --dest=com.contiautomotive.sensor /com/contiautomotive/sensor \
    com.contiautomotive.sensor.ISensorServer.getSignals "array:int32:$(echo $IDS | tr ' ' ',')" >"$O/signals.txt" 2>&1
echo "getSignals rc=$? ($(wc -l <"$O/signals.txt") lines)"
for i in $IDS; do
    echo "## $i"
    $DS --dest=com.contiautomotive.sensor /com/contiautomotive/sensor \
        com.contiautomotive.sensor.ISensorServer.getSensorInfo int32:$i 2>&1
done >"$O/sensorinfo.txt"
echo "getSensorInfo done ($(grep -c '^## ' "$O/sensorinfo.txt") ids)"

echo "--- climate status line"
$DS --dest=org.freedesktop.DBus /org/freedesktop/DBus org.freedesktop.DBus.ListNames >"$O/dbus-names.txt" 2>&1
grep -iE 'clim|vehicle' "$O/dbus-names.txt"
# find the object path that carries com.ovip.hmi.ClimateHMIService (depth-limited introspection walk)
walk() {   # $1 bus name, $2 path, $3 depth
    local x n c
    x=$($DS --dest="$1" "$2" org.freedesktop.DBus.Introspectable.Introspect 2>&1)
    echo "## $1 $2"; echo "$x" | grep -E 'interface name|node name'
    echo "$x" | grep -q 'com.ovip.hmi.ClimateHMIService' && echo "$1 $2" >>"$O/climate-paths.txt"
    [ "$3" -ge 5 ] && return
    for n in $(echo "$x" | sed -n 's/.*<node name="\([^"]*\)".*/\1/p'); do
        if [ "$2" = / ]; then c="/$n"; else c="$2/$n"; fi
        walk "$1" "$c" $(($3 + 1))
    done
}
: >"$O/climate-paths.txt"
for svc in com.ovip.hmi.ClimateHMIService com.ovip.hmi.ClimateService; do
    grep -q "\"$svc\"" "$O/dbus-names.txt" && walk "$svc" / 0
done >"$O/climate-introspect.txt" 2>&1
echo "climate service paths: $(cat "$O/climate-paths.txt" | tr '\n' ' ')"
while read svc path; do
    echo "## $svc $path"
    $DS --dest="$svc" "$path" com.ovip.hmi.ClimateHMIService.getStructuredata 2>&1
done <"$O/climate-paths.txt" >"$O/structuredata.txt"
echo "getStructuredata: $(grep -c 'string' "$O/structuredata.txt") string fields"

echo "--- files"; ls -l "$O"
echo "=== done $(date) ==="
sync
blinks 5 0.2 0.3        # 5 quick blinks = finished, pull the stick
