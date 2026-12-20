#!/bin/sh
# orderprobe.cmd - does a climate order reach the car while the vendor HMI runs untouched? Taps temperature
# + / - (orders 253 / 254) 4 times through the Sensor Framework, as our HMI does, and logs the car's answer (set
# temperature, signal 645). A/B test for run climbtn, where none of our orders had an effect with 26 vendor units
# stopped. Temperature because the vendor screen has it; recirculation, OFF and seat heating are physical keys
# only on this car (owner, 2026-10-31), so the vendor HMI may never send those orders.
#
# Runs our own binary without a window (NACHMI_HEADLESS=1 NACHMI_PROBE=253,254 nachmi-hmi -platform minimal).
# Taps: +, - at 8 s, 14 s (300 ms each), +, - at 20 s, 26 s (1 s each) after the long blink; the set temperature
# should go up, down, up, down. Nothing is stopped; the only writes are 253 / 254, pressed and released.
#
# Needs on the stick:  nachmi/hmi/nachmi-hmi  nachmi/hmi/qml/   (copy of newhmi/build/)
# Writes on the stick: ORDERPROBE.log (this script + the binary's log).
# Owner:               car on, vendor HMI up for a minute, climate on (fan not 0). Insert, watch the set
#                      temperature on the vendor screen. Touch nothing.
# On the panel:        3 blinks (loader) ... 1 long blink = taps start ... about 35 s ... 5 quick blinks = done,
#                      pull the stick. 2 slow blinks = aborted (see log).
# Success:             4x "order 25x=1 sent" / "=0 sent"; the orders worked if "sig 645" changes after them.

M="$1"
mount -o remount,rw "$M" 2>/dev/null
LOG=/tmp/nachmi-orderprobe.log
exec >"$LOG" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== orderprobe $(date) ==="
id; uname -a; uptime

W=/tmp/nachmi-orderprobe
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
save_log() { mount -o remount,rw "$M" 2>/dev/null; cp "$LOG" "$M/ORDERPROBE.log"; sync; }
abort() { echo "ABORT: $*"; save_log; blinks 2 1 1; exit 1; }

[ -f "$M/nachmi/hmi/nachmi-hmi" ] || abort "$M/nachmi/hmi/nachmi-hmi missing"
n=0
while ! systemctl list-jobs --no-pager | grep -q "No jobs running"; do
    [ $n -ge $IDLE_WAIT ] && abort "still busy after ${IDLE_WAIT}s"
    sleep 5; n=$((n + 5))
done
echo "waited ${n}s for idle; $(uptime)"
echo "climate app: $(systemctl is-active ovip-sys-veh-climate.service)"

rm -rf "$W"; mkdir -p "$W"
cp -r "$M/nachmi/hmi/." "$W/" || abort "copy to $W failed"
chmod 755 "$W/nachmi-hmi"
cd "$W"
blinks 1 2 1    # 1 long blink = taps start in about 8 s
NACHMI_HEADLESS=1 NACHMI_WRITES=253,254 NACHMI_PROBE=253,254 HOME=/home/root ./nachmi-hmi -platform minimal &
HP=$!
sleep 35
kill "$HP" 2>/dev/null; sleep 1; kill -9 "$HP" 2>/dev/null
wait "$HP"; echo "probe exited rc=$? $(date)"
echo "orders sent: $(grep -c ' order 25[34]=.* sent' "$LOG"), sig 645 changes: $(grep -c ' sig 645 ' "$LOG")"
echo "=== done $(date) ==="
save_log
blinks 5 0.2 0.3        # 5 quick blinks = done, pull the stick
