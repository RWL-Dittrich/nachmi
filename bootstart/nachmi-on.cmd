#!/bin/sh
# nachmi-on.cmd - our HMI at boot again (early start, ADR-0017, bootstart/README.md): sets autostart and the bad-boot
# count back to 0. Needs an installed HMI (nachmi-install.cmd); takes effect at the next boot.
# Writes on the stick: NACHMI-ON.log. 5 quick blinks = done, 2 slow = not installed.
M="$1"
mount -o remount,rw "$M" 2>/dev/null
exec >"$M/NACHMI-ON.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== nachmi-on $(date) ==="
N=/Data/mnt-wt/nachmi
blinks() { i=0; while [ $i -lt "$1" ]; do echo 1 >/sys/class/graphics/fb0/blank 2>/dev/null; sleep "$2"; echo 0 >/sys/class/graphics/fb0/blank 2>/dev/null; sleep "$3"; i=$((i + 1)); done; }
if [ ! -s "$N/current/MD5SUMS" ] || [ ! -f /etc/systemd/system/nachmi-gate.service ]; then
    echo "ABORT: not installed (nachmi-install.cmd first)"; sync; blinks 2 1 1; exit 1
fi
(cd "$N/current" && md5sum -c -s MD5SUMS) || echo "WARNING: current/ does not match its MD5SUMS: the gate will keep the vendor HMI"
touch "$N/autostart"
echo 0 >"$N/boot/bad-boots"
echo "$(date '+%F %T') nachmi-on.cmd: autostart on" >>"$N/logs/gate.log"
echo "autostart: on, bad-boot count 0: our HMI from the next boot"
echo "=== done $(date) ==="
sync
blinks 5 0.2 0.3
