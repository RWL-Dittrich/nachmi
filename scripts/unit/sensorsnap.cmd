#!/bin/sh
# sensorsnap.cmd - read-only snapshots of the climate signals, for decoding their payload bytes.
#
# Needs on the stick:  nothing else. Car on, vendor HMI up. No user input needed.
# Writes on the stick: SENSORSNAP.log and sensorsnap/:
#                        sensor-introspect.txt      object tree of com.contiautomotive.sensor
#                        snap-N.txt (N=1..5)        getSignals of the climate ids + getStructuredata, same moment
#                        sensorinfo.txt             getSensorInfo per climate id
#                        fb2.raw, fb2.txt           one frame of /dev/fb2 (suspected driver-display stream)
# On the unit:         only reads. D-Bus calls are getters for signal ids the climate app itself registers
#                      (car-controls/climate-endpoints.md section 2.1); no probing of other ids, no setSignals.
# Success:             "ISensorServer at <path>", five snapshots with byte arrays, "=== done ===".
# On the panel:        3 blinks (loader) ... ~30 s ... 5 quick blinks = done, pull it.

M="$1"
mount -o remount,rw "$M" 2>/dev/null
exec >"$M/SENSORSNAP.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== sensorsnap $(date) ==="
id; uname -a; uptime

O="$M/sensorsnap"
rm -rf "$O"; mkdir -p "$O"
DS="dbus-send --system --print-reply"
SVC=com.contiautomotive.sensor
IFACE=com.contiautomotive.sensor.ISensorServer
CLIM_SVC=com.ovip.hmi.ClimateService
CLIM_PATH=/OClimateHMIService
IDS="407 482 634 637 639 641 642 643 644 645 646 647 648 649 650 651 653 654 655 656 659 685 718 719 720"
SNAPS=5
GAP=5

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

# depth-limited introspection walk; prints the tree, records paths that carry $IFACE
walk() {   # $1 path, $2 depth
    local x n c
    x=$($DS --dest=$SVC "$1" org.freedesktop.DBus.Introspectable.Introspect 2>&1)
    echo "## $1"; echo "$x" | grep -E 'interface name|node name|method name'
    echo "$x" | grep -q "interface name=.$IFACE" && echo "$1" >>"$O/server-paths.txt"
    [ "$2" -ge 5 ] && return
    for n in $(echo "$x" | sed -n "s/.*<node name=.\([^\"']*\).*/\1/p"); do
        if [ "$1" = / ]; then c="/$n"; else c="$1/$n"; fi
        walk "$c" $(($2 + 1))
    done
}

echo "--- locate $IFACE"
: >"$O/server-paths.txt"
walk / 0 >"$O/sensor-introspect.txt" 2>&1
P=$(head -1 "$O/server-paths.txt")
if [ -z "$P" ]; then
    P=/com/contiautomotive/sensorserver
    echo "not found by introspection; falling back to $P"
fi
echo "ISensorServer at $P (all: $(cat "$O/server-paths.txt" | tr '\n' ' '))"

echo "--- snapshots"
n=1
while [ $n -le $SNAPS ]; do
    {
        echo "## $(date) uptime=$(cut -d' ' -f1 /proc/uptime)"
        echo "### getSignals"
        $DS --dest=$SVC "$P" $IFACE.getSignals "array:int32:$(echo $IDS | tr ' ' ',')" 2>&1
        echo "### getStructuredata"
        $DS --dest=$CLIM_SVC $CLIM_PATH com.ovip.hmi.ClimateHMIService.getStructuredata 2>&1
    } >"$O/snap-$n.txt"
    echo "snap $n: $(grep -c 'int32' "$O/snap-$n.txt") int32, $(grep -c 'string' "$O/snap-$n.txt") strings, errors: $(grep -c '^Error' "$O/snap-$n.txt")"
    [ $n -lt $SNAPS ] && sleep $GAP
    n=$((n + 1))
done
grep -m3 '^Error' "$O"/snap-1.txt

echo "--- sensor info"
for i in $IDS; do
    echo "## $i"
    $DS --dest=$SVC "$P" $IFACE.getSensorInfo int32:$i 2>&1
done >"$O/sensorinfo.txt"
echo "getSensorInfo: $(grep -c '^## ' "$O/sensorinfo.txt") ids, errors: $(grep -c '^Error' "$O/sensorinfo.txt")"

echo "--- fb2 (driver display?)"
for a in name mode modes virtual_size bits_per_pixel stride pan blank; do
    echo "$a: $(cat /sys/class/graphics/fb2/$a 2>&1 | tr '\n' ' ')"
done | tee "$O/fb2.txt"
cat /dev/fb2 >"$O/fb2.raw" 2>/dev/null; echo "fb2 dump: $(wc -c <"$O/fb2.raw") bytes"
ps | grep -E 'Export(Protocol|Controller)' | grep -v grep

echo "--- files"; ls -l "$O"
echo "=== done $(date) ==="
sync
blinks 5 0.2 0.3        # 5 quick blinks = finished, pull the stick
