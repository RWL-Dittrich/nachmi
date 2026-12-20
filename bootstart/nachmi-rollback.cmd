#!/bin/sh
# nachmi-rollback.cmd - the HMI installed before the last nachmi-install.cmd (early start, ADR-0017): swaps
# /Data/mnt-wt/nachmi/current and previous (run it again to swap back) and sets the bad-boot count to 0. Takes
# effect at the next boot. Units, drop-ins, settings and autostart stay as they are.
# Writes on the stick: NACHMI-ROLLBACK.log. 5 quick blinks = done, 2 slow = nothing to roll back to.
M="$1"
mount -o remount,rw "$M" 2>/dev/null
exec >"$M/NACHMI-ROLLBACK.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== nachmi-rollback $(date) ==="
N=/Data/mnt-wt/nachmi
blinks() { i=0; while [ $i -lt "$1" ]; do echo 1 >/sys/class/graphics/fb0/blank 2>/dev/null; sleep "$2"; echo 0 >/sys/class/graphics/fb0/blank 2>/dev/null; sleep "$3"; i=$((i + 1)); done; }
[ -d "$N/previous" ] && [ -d "$N/current" ] || { echo "ABORT: no previous/ (or no current/), nothing changed"; sync; blinks 2 1 1; exit 1; }
mv "$N/current" "$N/rollback.tmp" && mv "$N/previous" "$N/current" && mv "$N/rollback.tmp" "$N/previous" \
    || { echo "ABORT: swap failed: $(ls "$N")"; sync; blinks 2 1 1; exit 1; }
echo 0 >"$N/boot/bad-boots"
echo "$(date '+%F %T') nachmi-rollback.cmd: current and previous swapped" >>"$N/logs/gate.log"
for d in current previous; do
    echo "$d: $(ls -la --full-time "$N/$d/nachmi-hmi" 2>/dev/null || ls -la "$N/$d/nachmi-hmi"), MD5 $( (cd "$N/$d" && md5sum -c -s MD5SUMS) && echo ok || echo BAD)"
done
echo "=== done $(date) ==="
sync
blinks 5 0.2 0.3
