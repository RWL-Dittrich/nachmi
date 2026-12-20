#!/bin/sh
# sensorlog.cmd - read-only: log every change of the raw climate signals (Sensor Framework) next to the vendor
# climate status line while the owner changes climate settings on the vendor screen. Pull the stick = recording
# runs; plug it back in = recording ends and is saved (ADR-0015).
#
# Runs our own binary without a window (NACHMI_HEADLESS=1 nachmi-hmi -platform minimal): it keeps ONE peer
# connection to the Sensor Framework (each getSockAddress address takes one connection, so dbus-send per call
# does not work; sensorpeer run 2026-10-29) and polls getSignals + getStructuredata once a second, logging changes
# only.
#
# Needs on the stick:  nachmi/hmi/nachmi-hmi  nachmi/hmi/qml/   (copy of newhmi/build/)
# Writes on the stick: SENSORLOG.log (this script + the binary's log); written to /tmp first, copied when the stick
#                      comes back (a first copy before the long blink, in case it never does).
# On the unit:         only reads: getSockAddress, getSignals, getStructuredata. No setSignals, no registerFor.
#                      The vendor HMI keeps running. Our files in /tmp/nachmi-sensorlog.
# Owner:               vendor HMI up, climate screen open. After the long blink, pull the stick and change climate
#                      settings on the vendor screen one at a time, a few seconds apart. Plug the stick back in.
# On the panel:        3 blinks (loader) ... waits for boot to finish ... 1 long blink = pull the stick, recording
#                      runs ... plug it back in ... 5 quick blinks = saved, pull the stick. 2 slow blinks = aborted
#                      or the stick did not come back within 30 min (see log).
#                      Never pulled: records up to 30 min, then saves. Dry run (no block device): 60 s.
# Success:             "sensor: connect 1 ... ok", many "sig" and "status" lines, "=== done".

M="$1"
mount -o remount,rw "$M" 2>/dev/null
LOG=/tmp/nachmi-sensorlog.log
exec >"$LOG" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== sensorlog $(date) ==="
id; uname -a; uptime

W=/tmp/nachmi-sensorlog
MAX=1800                # recording ends at the latest after 30 min
FIXED=60                # dry run (no block device): record this long (s)
IDLE_WAIT=180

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
save_log() {
    echo "--- stick mount: $(grep " $M " /proc/mounts || echo "none at $M")"
    mount -o remount,rw "$M" 2>/dev/null
    cp "$LOG" "$M/SENSORLOG.log"; sync
}
# The stick is "there" while its block device exists (as radiorec.cmd). Dry run: a bind mount, never pulled.
DEV=$(awk -v m="$M" '$2 == m {print $1}' /proc/mounts | head -1)
[ -b "$DEV" ] || DEV=""
stick_gone() { [ -n "$DEV" ] && [ ! -b "$DEV" ]; }
stick_back() {
    awk '$3 == "vfat" {print $2}' /proc/mounts | while read -r mp; do
        [ -f "$mp/sensorlog.done" ] && [ -b "$(awk -v m="$mp" '$2 == m {print $1}' /proc/mounts | head -1)" ] && { echo "$mp"; break; }
    done
}
abort() { echo "ABORT: $*"; save_log; blinks 2 1 1; exit 1; }

[ -f "$M/nachmi/hmi/nachmi-hmi" ] || abort "$M/nachmi/hmi/nachmi-hmi missing"

# Right after nachmi.cmd the vendor HMI is still coming back; wait until systemd is idle.
n=0
while ! systemctl list-jobs --no-pager | grep -q "No jobs running"; do
    [ $n -ge $IDLE_WAIT ] && abort "still busy after ${IDLE_WAIT}s"
    sleep 5; n=$((n + 5))
done
echo "waited ${n}s for idle; $(uptime)"

rm -rf "$W"; mkdir -p "$W"
cp -r "$M/nachmi/hmi/." "$W/" || abort "copy to $W failed"
chmod 755 "$W/nachmi-hmi"

echo "stick: $M on ${DEV:-no block device (dry run)}"
cd "$W"
NACHMI_HEADLESS=1 HOME=/home/root ./nachmi-hmi -platform minimal &
HP=$!
echo "=== logging from $(date)"
save_log                                # first copy, in case the stick never comes back
mount -o remount,ro "$M" 2>/dev/null    # read-only, so pulling it leaves the FAT clean
blinks 1 2 1    # 1 long blink = pull the stick, change settings, plug it back in
t=0; pulled=""; NEW=""
while [ $t -lt $MAX ]; do
    if [ -z "$pulled" ]; then
        stick_gone && { pulled=$t; echo "$(date +%H:%M:%S) stick pulled"; }
        [ -z "$DEV" ] && [ $t -ge $FIXED ] && break    # dry run: fixed length
    else
        NEW=$(stick_back)
        [ -n "$NEW" ] && { echo "$(date +%H:%M:%S) stick back at $NEW"; break; }
    fi
    sleep 2; t=$((t + 2))
done
kill "$HP" 2>/dev/null; sleep 1; kill -9 "$HP" 2>/dev/null
wait "$HP"; echo "logger exited rc=$? $(date)"
echo "sig lines: $(grep -c ' sig ' "$LOG"), status lines: $(grep -c ' status ' "$LOG")"
[ -z "$pulled" ] && NEW=$M      # never pulled (or dry run): the stick is still where it was
n=0
while [ -z "$NEW" ] && [ $n -lt 1800 ]; do sleep 3; n=$((n + 3)); NEW=$(stick_back); done   # stick still out at MAX
if [ -z "$NEW" ]; then
    echo "stick did not come back; the log stays in $LOG until the unit sleeps"
    blinks 2 1.5 1; exit 1
fi
M=$NEW
echo "=== done $(date) ==="
save_log
blinks 5 0.2 0.3        # 5 quick blinks = saved, pull the stick
