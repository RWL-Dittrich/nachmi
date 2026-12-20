#!/bin/sh
# touchtrace.cmd - read-only trace of the touch path: records the raw events of the three touch input devices
# (Local Gestures, Global Gestures, Handwriting) with their kernel timestamps while you touch the screen.
# Why: lvds_ts.ko seems to report Local Gestures (what the compositor uses for touch) 9 touch frames later than
# Handwriting (notes/touch-latency.md). This measures the frame period and that delay.
#
# Needs on the stick:  nothing else.
# Writes on the stick: TOUCHTRACE.log (summary) and touchtrace/ (event0..2.bin raw dumps, input devices, dmesg).
#                      Analyse on the laptop: python3 -I scripts/touchtrace.py work/stick-archive/<run>/touchtrace
# On the unit:         only reads /dev/input and /proc. The vendor HMI keeps running; nothing is stopped or written.
# What to do:          wait for 3 blinks (picked up), then 1 long blink (2 s dark) = recording starts. For 40 s:
#                      1. tap one finger 10 times, slowly (about one tap per second), somewhere harmless
#                      2. drag one finger around for 5 s
#                      3. touch with three fingers at once, twice
#                      5 quick blinks = done, pull the stick.

M="$1"
mount -o remount,rw "$M" 2>/dev/null
exec >"$M/TOUCHTRACE.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== touchtrace $(date) ==="
uptime
O="$M/touchtrace"
rm -rf "$O"; mkdir -p "$O"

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

echo; echo "--- input devices"
cat /proc/bus/input/devices | tee "$O/input-devices.txt"
ls -l /dev/input/ /dev/input/by-* 2>&1
# who has the event devices open (the compositor; a grab would leave our dumps empty)
for p in /proc/[0-9]*; do
    for fd in $p/fd/*; do
        case "$(readlink $fd 2>/dev/null)" in /dev/input/*) echo "$(cat $p/comm 2>/dev/null) ($(basename $p)): $(readlink $fd)" ;; esac
    done
done 2>/dev/null
lsmod | grep -i lvds

echo; echo "--- recording 40 s $(date)"
blinks 1 2 0.5          # 1 long blink = start touching
for n in 0 1 2; do
    cat /dev/input/event$n >"$O/event$n.bin" &
    eval "P$n=\$!"
done
date +"start %s" >"$O/times.txt"
sleep 40
kill $P0 $P1 $P2 2>/dev/null
date +"end %s" >>"$O/times.txt"
echo "recorded $(date)"
for n in 0 1 2; do echo "event$n: $(wc -c <"$O/event$n.bin") bytes ($(( $(wc -c <"$O/event$n.bin") / 16 )) events)"; done

echo; echo "--- kernel messages"
dmesg | tail -40 >"$O/dmesg-tail.txt"; grep -iE 'lvds|touch|input' "$O/dmesg-tail.txt"

echo; echo "--- files"; ls -l "$O"
echo "=== done $(date) ==="
sync
blinks 5 0.2 0.3        # 5 quick blinks = finished, pull the stick
