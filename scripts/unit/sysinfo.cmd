#!/bin/sh
# sysinfo.cmd - read-only system inventory for designing the replacement HMI: input devices, service states,
# per-process memory, and the D-Bus interfaces of the display/vehicle services (introspection only).
#
# Needs on the stick:  nothing else. Car on, vendor HMI up.
# Writes on the stick: SYSINFO.log and sysinfo/:
#                        input-devices.txt          /proc/bus/input/devices + /dev/input listing
#                        units.txt, unit-files.txt  systemctl list-units / list-unit-files
#                        processes.txt              pid, VmRSS kB, command line, sorted by RSS
#                        introspect-<name>.txt      D-Bus object tree + interfaces of selected services
# On the unit:         only reads /proc and /sys, runs systemctl list-*, and calls
#                      org.freedesktop.DBus.Introspectable.Introspect (no other D-Bus methods).
# Success:             every section filled, "=== done ===". Takes ~10-20 s.
# On the panel:        3 blinks (loader) ... 5 quick blinks = done, pull it.

M="$1"
mount -o remount,rw "$M" 2>/dev/null
exec >"$M/SYSINFO.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== sysinfo $(date) ==="
id; uname -a; uptime
O="$M/sysinfo"
rm -rf "$O"; mkdir -p "$O"
DS="dbus-send --system --print-reply"
SERVICES="com.contiautomotive.DisplayManager com.contiautomotive.WindowManager org.ovip.diag.service.dispmgr com.ovip.vehicle.dataservice org.vehicle.climate org.vehicle.drive.app com.contiautomotive.sensor"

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

echo "--- input devices"
{ cat /proc/bus/input/devices; echo; ls -l /dev/input /dev/input/by-* 2>&1; } >"$O/input-devices.txt" 2>&1
grep -E '^N: Name=' /proc/bus/input/devices

echo "--- services"
systemctl list-units --all --no-pager --no-legend >"$O/units.txt" 2>&1
systemctl list-unit-files --no-pager --no-legend >"$O/unit-files.txt" 2>&1
echo "units: $(wc -l <"$O/units.txt"), unit files: $(wc -l <"$O/unit-files.txt")"
echo "failed:"; systemctl --failed --no-pager --no-legend

echo "--- processes by memory (VmRSS kB)"
for p in /proc/[0-9]*; do
    r=$(awk '/^VmRSS:/{print $2}' $p/status 2>/dev/null)
    [ -n "$r" ] || continue
    echo "$(basename $p) $r $(tr '\0' ' ' <$p/cmdline 2>/dev/null | cut -c1-160)"
done | sort -k2 -n -r >"$O/processes.txt"
head -25 "$O/processes.txt"
echo "total RSS of ovip HMI apps (kB): $(grep -E '/usr/bin/ovip/' "$O/processes.txt" | awk '{s+=$2} END{print s+0}')"
free

echo "--- D-Bus introspection"
$DS --dest=org.freedesktop.DBus /org/freedesktop/DBus org.freedesktop.DBus.ListNames >"$O/dbus-names.txt" 2>&1
walk() {   # $1 bus name, $2 path, $3 depth
    local x n c
    x=$($DS --dest="$1" "$2" org.freedesktop.DBus.Introspectable.Introspect 2>&1)
    echo "## $2"; echo "$x"
    [ "$3" -ge 5 ] && return
    for n in $(echo "$x" | sed -n "s/.*<node name=.\([^\"']*\).*/\1/p"); do
        if [ "$2" = / ]; then c="/$n"; else c="$2/$n"; fi
        walk "$1" "$c" $(($3 + 1))
    done
}
for s in $SERVICES; do
    if grep -q "\"$s\"" "$O/dbus-names.txt"; then
        walk "$s" / 0 >"$O/introspect-$s.txt" 2>&1
        echo "$s: $(grep -c 'interface name' "$O/introspect-$s.txt") interfaces, $(grep -c 'method name' "$O/introspect-$s.txt") methods"
    else
        echo "$s: not on the bus"
    fi
done

echo "--- files"; ls -l "$O"
echo "=== done $(date) ==="
sync
blinks 5 0.2 0.3        # 5 quick blinks = finished, pull the stick
