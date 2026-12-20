#!/bin/sh
# grab.persistent.cmd - log grab stick: runs bootstart/nachmi-logs.cmd (below, unchanged) on every insertion: the
# drive logs and this boot's state to NACHMI-BOOT/ on the stick, then the drive logs cleared from the unit. An earlier
# grab still on the stick is kept as NACHMI-BOOT-<n> (nachmi-logs.cmd does that itself since 2026-11-13).
# Made by: { this head; cat bootstart/nachmi-logs.cmd; }
# ---- bootstart/nachmi-logs.cmd ----
#!/bin/sh
# nachmi-logs.cmd - the early start's logs to the stick (ADR-0017, bootstart/README.md):
# this boot's run (/tmp/nachmi-boot: run.log, each HMI run's output, nachmi-aa), the gate's decision, the kept runs
# (the drive logs: /mnt/mmc_ovip_rw/nachmi/logs/run-<n>/, and /Data/mnt-wt/nachmi/logs: gate.log, older run-<n>/),
# the install state, and the boot timing.
# The kept runs, boot captures, sweep logs and the loader's log are then cleared from the unit (owner, 2026-11-13:
# "every time logs are saved to a usb stick clear the folder"), each only when it is on the stick with the same number
# of files and bytes; the running boot's folder stays (still written). Nothing else on the unit changes. It needs
# neither our HMI nor the install: with the vendor HMI it takes the state, journal, dmesg and what is left of ours.
# Writes on the stick: NACHMI-BOOT/ (scripts/stick-collect.sh archives it); one already there becomes NACHMI-BOOT-<n>,
# never overwritten: after the clearing it may hold the only copy. The loader blinks 3 times as it starts this;
# 5 quick blinks = done (pull the stick only then); no blinks at the end = a copy failed, nothing of it cleared.
# Also "Save to USB" in our HMI (System settings, About, Drive logs): build.sh ships this file as savelogs.sh, the HMI
# runs it as `sh savelogs.sh <stick> quiet` (no blinks; "step n/7" lines on its stdout for the progress bar; exit 1
# when a copy failed). A stick run's logs (nachmi.cmd, /tmp/nachmi) are taken too.
M="$1"
mount -o remount,rw "$M" 2>/dev/null
O=$M/NACHMI-BOOT
n=1; while [ -e "$O-$n" ]; do n=$((n + 1)); done
[ -e "$O" ] && mv "$O" "$O-$n"
mkdir -p "$O/now" "$O/kept"
Q=$2
exec 3>&1 >"$O/state.txt" 2>&1
step() { [ "$Q" = quiet ] && echo "step $1/7" >&3; }  # LogDump's progress bar
step 1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
N=/Data/mnt-wt/nachmi
echo "=== nachmi-logs $(date), uptime $(cut -d' ' -f1 /proc/uptime) s"
echo "takeover: $([ -e /run/nachmi/takeover ] && echo yes || echo no), own-aa: $([ -e /run/nachmi/own-aa ] && echo yes || echo no)"
echo "autostart: $([ -e "$N/autostart" ] && echo on || echo off), bad-boot count: $(cat "$N/boot/bad-boots" 2>&1)"
echo "current: $( (cd "$N/current" && md5sum -c -s MD5SUMS) 2>/dev/null && echo "MD5 ok" || echo "missing or BAD")"
echo "previous: $([ -d "$N/previous" ] && echo yes || echo no)"
E=/mnt/mmc_ovip_rw/nachmi/logs  # the run folders since 2026-11-10 (bootstart/run.sh); gate.log and older runs: $N/logs
echo "logs: $(du -sk "$N/logs" 2>/dev/null | cut -f1) KB on /Data, $(du -sk "$E" 2>/dev/null | cut -f1) KB on the eMMC"
echo "--- free space, every partition"; df -k 2>&1
echo "units: $(ls /etc/systemd/system/nachmi-gate.service /etc/systemd/system/nachmi.service 2>&1 | tr '\n' ' ')"
echo "drop-ins: $(ls /etc/systemd/system/*.d/nachmi.conf 2>/dev/null | wc -l)"
for u in nachmi-gate nachmi ovip-sys-hmi-uifwkmasterprocess ovip-sys-hmi-uifwksurfacemanager oip-pi-androidauto oip-pi-dipo \
         ovip-sys-start-unfocussed-staged ovip-sys-start-fullUserMode nacap-loader; do
    echo "$u: $(systemctl is-active $u.service 2>&1)"
done
echo "runup complete: $([ -e /tmp/uifwk.internalapp.runup_complete ] && echo yes || echo no)"
echo "--- systemd-analyze"; systemd-analyze 2>&1
echo "--- failed units"; systemctl --failed --no-pager --no-legend 2>&1
echo "--- /run/nachmi"; ls -la /run/nachmi 2>&1
echo "--- processes"; ps | grep -E 'nachmi|run\.sh|uifwk' | grep -v grep
step 2
for u in nachmi-gate nachmi; do
    echo "--- systemctl status $u"; systemctl status --no-pager $u.service 2>&1
    systemctl show $u.service 2>&1 | grep -E '^(Result|ExecMainStatus|ExecMainCode|ActiveState|SubState|ConditionResult|TimeoutStartUSec|ExecMainStartTimestamp|ExecMainExitTimestamp|InactiveExitTimestamp|ActiveEnterTimestamp)='
done
step 3
# the journal is in RAM (Storage=volatile): this boot only
timeout -t 20 journalctl -b --no-pager >"$O/now/journal.txt" 2>&1  # never blocks the loader (and the glovebox stick)
step 4
dmesg >"$O/now/dmesg.txt" 2>&1
cp /run/nachmi/gate.log "$O/now/" 2>/dev/null
cp /tmp/nachmi-boot/run.log /tmp/nachmi-boot/hmi-*.out /tmp/nachmi-boot/aa.log /tmp/nachmi-boot/cp-bus.log "$O/now/" 2>/dev/null
cp /tmp/dltoffline/*.dlt "$O/now/" 2>/dev/null  # the vendor daemons' trace of this boot, about its last 15 min (bootstart/run.sh)
step 5
# Everything log-like comes off the unit once it is on the stick (owner, 2026-11-13: only the drive logs stay, and
# those until they are saved): the run folders, boot captures (boot-<n>), sweep logs and the loader's own log. Each
# only when its copy has the same number of files and bytes. Not taken off: the folder the running boot writes (only
# while our HMI runs: /run/nachmi/takeover), the sweep log of a sweep that runs, gate.log (20 lines, the gate keeps it).
# Works the same with the vendor HMI running or nachmi not installed: then nothing is live and all of it goes.
count() { ls -lR "$1" 2>/dev/null | awk '/^-/ { n++; b += $5 } END { print n + 0, b + 0 }'; }  # files and bytes
BAD=0
LIVE=""
if [ -e /run/nachmi/takeover ]; then
    d=$N/logs; [ -f "$E/run-seq" ] && d=$E
    LIVE=$d/run-$(tr -dc 0-9 2>/dev/null <"$d/run-seq")
fi
grab() {  # $1: a folder on the unit, $2: where on the stick, $3...: what in it goes off the unit once copied
    src=$1; dst=$2; shift 2
    [ -d "$src" ] || return 0
    mkdir -p "$dst" && cp -r "$src/." "$dst/" || { echo "copy of $src failed: nothing of it cleared"; BAD=1; return 0; }
    sync
    for pat in "$@"; do
        for d in "$src"/$pat; do
            [ -e "$d" ] && [ "$d" != "$LIVE" ] || continue
            if [ "$(count "$d")" = "$(count "$dst/${d##*/}")" ]; then rm -rf "$d"; echo "cleared $d"
            else echo "$d differs on the stick: not cleared"; BAD=1; fi
        done
    done
}
grab "$N/logs" "$O/kept" "run-[0-9]*" "boot-[0-9]*"
grab "$E" "$O/kept" "run-[0-9]*"
if ps | grep -q "[s]igsweep"; then echo "a sweep runs: its logs stay"
else grab /mnt/mmc_ovip_rw/nachmi/sweep "$O/sweep" "sweep-*.log"; grab "$N/sweep" "$O/sweep" "sweep-*.log"; fi
# the loader's log (/var/nacap/loader.log, every stick script's output): emptied, not removed (the loader has it open)
LL=${NACHMI_LOADER_LOG:-/var/nacap/loader.log}
if cp "$LL" "$O/now/loader.log" 2>/dev/null && [ "$(count "$LL")" = "$(count "$O/now/loader.log")" ]; then
    : >"$LL"; echo "loader.log emptied"
fi
[ -d /tmp/nachmi ] && mkdir -p "$O/stick-run" && cp /tmp/nachmi/*.log /tmp/nachmi/*.out "$O/stick-run/" 2>/dev/null
step 6
systemd-analyze plot >"$O/plot.svg" 2>/dev/null
echo "=== done"
sync
step 7
[ "$2" = quiet ] && exit $BAD
[ $BAD = 0 ] || exit 1
i=0; while [ $i -lt 5 ]; do echo 1 >/sys/class/graphics/fb0/blank 2>/dev/null; sleep 0.2; echo 0 >/sys/class/graphics/fb0/blank 2>/dev/null; sleep 0.3; i=$((i + 1)); done
