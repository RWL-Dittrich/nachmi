#!/bin/sh
# nachmi-uninstall.cmd - removes the early start (ADR-0017, bootstart/README.md): from the rootfs nachmi-gate.service,
# nachmi.service, their links, every drop-in nachmi.conf and the camera library (remounted rw only for that, then ro again); from
# /Data/mnt-wt/nachmi autostart, boot/, current/, previous/, conf/. Keeps logs/ and ssh/ (the SSH host keys). If our
# HMI runs from the boot start right now, the vendor HMI comes back at once. The stick workflow (nachmi.cmd) is not
# affected either way.
# Writes on the stick: NACHMI-UNINSTALL.log. 5 quick blinks = done, 2 slow = rootfs not cleaned (see the log).
M="$1"
mount -o remount,rw "$M" 2>/dev/null
exec >"$M/NACHMI-UNINSTALL.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== nachmi-uninstall $(date) ==="
N=/Data/mnt-wt/nachmi
E=/etc/systemd/system
blinks() { i=0; while [ $i -lt "$1" ]; do echo 1 >/sys/class/graphics/fb0/blank 2>/dev/null; sleep "$2"; echo 0 >/sys/class/graphics/fb0/blank 2>/dev/null; sleep "$3"; i=$((i + 1)); done; }
rm -f "$N/autostart"
if [ -e /run/nachmi/takeover ]; then
    echo "nachmi-uninstall.cmd" >/run/nachmi/restore-request
    killall nachmi-hmi 2>/dev/null; sleep 5; killall -9 nachmi-hmi 2>/dev/null
    n=0; while [ -e /run/nachmi/takeover ] && [ $n -lt 60 ]; do sleep 1; n=$((n + 1)); done
    echo "vendor HMI: $([ -e /run/nachmi/takeover ] && echo "NOT restored after 60 s" || echo "restored")"
fi
# every nachmi.conf drop-in, listed or not (an install may have been cut short)
drops=$(ls "$E"/*.d/nachmi.conf 2>/dev/null)
ok=1
CAM=$E/ovip-parking-aid.service.d/nachmi-cam.so  # the camera library next to its drop-in (ADR-0021)
if [ -n "$drops" ] || [ -e "$E/nachmi-gate.service" ] || [ -e "$E/nachmi.service" ] || [ -e "$CAM" ]; then
    echo "--- rootfs: remount rw"
    if mount -o remount,rw /; then
        rm -f "$E/oip-cpi-mandatory.target.wants/nachmi-gate.service" "$E/focussed.target.wants/nachmi.service" \
              "$E/nachmi-gate.service" "$E/nachmi.service" "$CAM"
        for f in $drops; do rm -f "$f"; rmdir "$(dirname "$f")" 2>/dev/null; done
        sync
        echo "--- rootfs: remount ro"
        mount -o remount,ro /
        echo "removed: 2 units, $(echo "$drops" | grep -c .) drop-ins"
    else
        echo "remount rw failed: units and drop-ins left in place (harmless without autostart)"; ok=""
    fi
    awk '$2 == "/" && $1 != "rootfs"' /proc/mounts | tail -1
else
    echo "rootfs: nothing installed"
fi
rm -rf "$N/boot" "$N/current" "$N/previous" "$N/new" "$N/conf"
echo "$(date '+%F %T') nachmi-uninstall.cmd" >>"$N/logs/gate.log"
ls -la "$N" "$E"/*.d/nachmi.conf "$E/nachmi-gate.service" "$E/nachmi.service" 2>&1 | head -20
echo "=== done $(date) ==="
sync
if [ -n "$ok" ]; then blinks 5 0.2 0.3; else blinks 2 1 1; fi
