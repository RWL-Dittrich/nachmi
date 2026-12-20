#!/bin/sh
# sweep.persistent.cmd - the signal sweep (tools-src/sigsweep) from the glovebox stick D: (owner, 2026-11-10: "gather
# as much data as we can next drive"): which Sensor Framework signals the car serves beyond those our HMI reads, and
# how they change while driving. Read-only towards the car (getSockAddress, getSignals). Runs on every insertion of
# D: (.persistent, scripts/unit/nacap-w.sh):
#   1. copies the sweep logs kept on the unit (/mnt/mmc_ovip_rw/nachmi/sweep/sweep-*.log, the eMMC) to SWEEP/ on the
#      stick;
#   2. starts sigsweep if none runs and the eMMC has 200 MB free: it finds every served id (one call per id, about a
#      minute), then logs every change once a second to /mnt/mmc_ovip_rw/nachmi/sweep/sweep-<date>.log, for up to 3 h,
#      20 MB, or until power-off. The last 3 logs are kept. The program itself runs from /tmp/nachmi-sweep.
# (Until 2026-11-10 the logs were to go to /Data: 113 MB in all, so "200 MB free" never passed and no sweep ran.)
# So: D: in at the start of a drive (starts it; it may come out again), D: in at the end (copies the log so far).
# Needs on the stick:  nachmi/sweep/sigsweep (tools-src/sigsweep/build/sigsweep; nachmi/ is kept by stick-collect.sh)
# Writes on the stick: SWEEP.log (this script, appended, with df -k of every partition), SWEEP/sweep-*.log
# On the panel:        3 blinks (loader); 2 slow blinks = not started, no eMMC or less than 200 MB free on it (owner,
#                      2026-11-10; the reason is in SWEEP.log); 5 quick blinks = a sweep runs and its log is on the
#                      stick (the end-of-drive insertion): pull it then.
M="$1"
mount -o remount,rw "$M" 2>/dev/null
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
exec >>"$M/SWEEP.log" 2>&1
echo "=== sweep $(date), uptime $(cut -d' ' -f1 /proc/uptime) s"
EMMC=/mnt/mmc_ovip_rw
S=$EMMC/nachmi/sweep
X=/tmp/nachmi-sweep  # the program: /tmp runs programs (our HMI runs from there); the eMMC may be mounted noexec
# $1 blinks of $2 s dark / $3 s light, the backlight put back as it was (as sensorlog.cmd)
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
MOUNTED=$(grep -c " $EMMC " /proc/mounts)
[ "$MOUNTED" != 0 ] && mkdir -p "$S"
mkdir -p "$X" "$M/SWEEP"
for f in "$S"/sweep-*.log; do
    [ -f "$f" ] && cp "$f" "$M/SWEEP/" && echo "copied $(basename "$f"): $(wc -c <"$f") bytes"
done
FREE=$(df -k "$EMMC" | awk 'END {print $(NF-2)}')  # last line: a long device name may take a line of its own
echo "eMMC ($EMMC) free: ${FREE:-?} KB"
echo "--- df -k, every partition (owner, 2026-11-10: free space for the future)"; df -k; echo "---"
if [ -n "$(pidof sigsweep)" ]; then  # the end-of-drive insertion: the log is copied above
    echo "sigsweep runs (pid $(pidof sigsweep)): log copied"
    sync
    blinks 5 0.2 0.3
elif [ ! -f "$M/nachmi/sweep/sigsweep" ]; then
    echo "not started: no nachmi/sweep/sigsweep on the stick"
elif [ "$MOUNTED" = 0 ] || ! touch "$S/.w" 2>/dev/null; then
    echo "not started: the eMMC ($EMMC) is not mounted or not writable"
    sync
    blinks 2 1 1
elif [ -n "$FREE" ] && [ "$FREE" -lt 204800 ]; then  # unknown: start anyway (20 MB cap)
    echo "not started: less than 200 MB free on the eMMC"
    sync
    blinks 2 1 1
else
    rm -f "$S/.w"
    cp "$M/nachmi/sweep/sigsweep" "$X/sigsweep" && chmod 755 "$X/sigsweep"
    n=0
    for f in $(ls -t "$S"/sweep-*.log 2>/dev/null); do  # newest first: keep 2, the new one makes 3
        n=$((n + 1)); [ $n -gt 2 ] && rm -f "$f" && echo "removed old $(basename "$f")"
    done
    L="$S/sweep-$(date +%Y%m%d-%H%M%S).log"
    setsid "$X/sigsweep" 10800 >"$L" 2>&1 </dev/null &
    echo "started sigsweep (pid $!): $L"
fi
sync
