#!/bin/sh
# nachmi-off.cmd - the vendor HMI again (early start, ADR-0017, bootstart/README.md): removes autostart, so every
# boot from now on is the vendor's. If our HMI runs from the boot start right now, the vendor HMI comes back at once.
# The glovebox stick: needs nothing else on it. Everything stays installed; nachmi-on.cmd turns it back on.
# Writes on the stick: NACHMI-OFF.log. 5 quick blinks = done.
M="$1"
mount -o remount,rw "$M" 2>/dev/null
exec >"$M/NACHMI-OFF.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== nachmi-off $(date) ==="
N=/Data/mnt-wt/nachmi
rm -f "$N/autostart"
echo "autostart: off$([ -e "$N/autostart" ] && echo " FAILED")"
echo "$(date '+%F %T') nachmi-off.cmd: autostart off" >>"$N/logs/gate.log"
# our HMI running from the boot start: run.sh restores the vendor HMI when it sees the request and our HMI ends
if [ -e /run/nachmi/takeover ]; then
    echo "nachmi-off.cmd" >/run/nachmi/restore-request
    killall nachmi-hmi 2>/dev/null; sleep 5; killall -9 nachmi-hmi 2>/dev/null
    n=0; while [ -e /run/nachmi/takeover ] && [ $n -lt 60 ]; do sleep 1; n=$((n + 1)); done
    echo "vendor HMI: $([ -e /run/nachmi/takeover ] && echo "NOT restored after 60 s (switch the car off and on)" || echo "restored")"
    tail -12 /tmp/nachmi-boot/run.log
else
    echo "our HMI is not running from the boot start: the vendor HMI shows from the next boot (or already does)"
fi
echo "=== done $(date) ==="
sync
i=0; while [ $i -lt 5 ]; do echo 1 >/sys/class/graphics/fb0/blank 2>/dev/null; sleep 0.2; echo 0 >/sys/class/graphics/fb0/blank 2>/dev/null; sleep 0.3; i=$((i + 1)); done
