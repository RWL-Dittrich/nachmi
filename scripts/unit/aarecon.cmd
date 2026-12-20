#!/bin/sh
# aarecon.cmd - read-only recording of how the vendor HMI drives Android Auto (and CarPlay) through the wireless
# adapter: every system D-Bus message (dbuslog, eavesdropping; the vendor policy allows it) plus USB device changes.
# The log is the spec for our HMI's projection module (notes/projection.md).
# The car has one USB data port, so the stick makes room for the adapter: everything is recorded in RAM (/tmp) and
# written to the stick when it comes back. The stick is never written to while you may pull it.
#
# Needs on the stick:  nachmi/dbuslog   (copy of tools-src/dbuslog/build/dbuslog, made by tools-src/dbuslog/build.sh)
# Writes on the stick: AARECON.log (summary) and aarecon/ (dbus.log, usb.log, journal.txt, processes), at the end
# On the unit:         only listens on the bus and reads /proc and lsusb; files in /tmp. The vendor HMI keeps
#                      running; nothing is stopped, sent or written.
# What to do:          stick in, 3 blinks (picked up), then 1 long blink (2 s dark):
#                      1. Pull the stick, plug in the adapter. Recording runs until the stick comes back (max 20 min).
#                      2. Let the phone connect to the adapter and do NOT press Android Auto. Wait until the phone
#                         says "select Android Auto in the car" (the failure you see today).
#                      3. Make it reconnect (unplug and replug the adapter, or Bluetooth off/on on the phone) and this
#                         time press the Android Auto button right after the phone connects.
#                      4. Use it for a minute: play music, a navigation voice prompt if easy, go to the vendor home
#                         screen and back into Android Auto. If there is time: the same with the iPhone/CarPlay.
#                      5. Unplug the adapter and put the stick back in. 5 quick blinks = saved, pull the stick.
#                      2 slow blinks = something went wrong (AARECON.log says what, if the stick was there).
# Without pulling the stick (e.g. through a hub) it records for 10 minutes and then saves.

M="$1"
FIXED=600               # never pulled (hub): record this long (s)
MAX=1200                # recording ends at the latest after this long
L=/tmp/nachmi-aarecon
rm -rf "$L"; mkdir -p "$L/aarecon"
exec >"$L/AARECON.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== aarecon $(date) ==="
uptime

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

# The stick is "there" while its block device exists (same check as nachmi.cmd). In the dry run it is a bind
# mount, not a block device: then it counts as never pulled.
DEV=$(awk -v m="$M" '$2 == m {print $1}' /proc/mounts | head -1)
[ -b "$DEV" ] || DEV=""
stick_gone() { [ -n "$DEV" ] && [ ! -b "$DEV" ]; }
# A stick that came back: any mounted vfat whose root has our renamed script (the mount point may differ).
stick_back() {
    awk '$3 == "vfat" {print $2}' /proc/mounts | while read -r mp; do
        [ -f "$mp/aarecon.done" ] && [ -b "$(awk -v m="$mp" '$2 == m {print $1}' /proc/mounts | head -1)" ] && { echo "$mp"; break; }
    done
}

if [ ! -f "$M/nachmi/dbuslog" ]; then
    echo "ABORT: $M/nachmi/dbuslog missing"
    mount -o remount,rw "$M" 2>/dev/null; cp "$L/AARECON.log" "$M/AARECON.log"; sync
    blinks 2 1.5 1; exit 1
fi
cp "$M/nachmi/dbuslog" /tmp/nachmi-dbuslog && chmod 755 /tmp/nachmi-dbuslog
echo "stick: $M on ${DEV:-no block device (dry run)}"
sync                    # nothing more is written to the stick until it comes back;
mount -o remount,ro "$M" 2>/dev/null   # read-only, so pulling it leaves the FAT clean

echo; echo "--- projection services before"
systemctl --no-pager --no-legend list-units 'oip-pi-*' 'ovip-sys-conn*' usbmgr.service mms.service media-audiomanager.service 2>&1
ps w 2>/dev/null | grep -iE 'android|carplay|dipo|usbmgr|mms|audiomanager' | grep -v grep >"$L/aarecon/processes-before.txt"
cat "$L/aarecon/processes-before.txt"

START=$(date '+%Y-%m-%d %H:%M:%S')
echo; echo "--- recording from $START"
blinks 1 2 0.5          # 1 long blink = pull the stick now, plug in the adapter
/tmp/nachmi-dbuslog >"$L/aarecon/dbus.log" 2>"$L/aarecon/dbuslog.err" &
LP=$!
sleep 1
kill -0 $LP 2>/dev/null && echo "dbuslog running (pid $LP)" || { echo "dbuslog failed:"; cat "$L/aarecon/dbuslog.err"; }
# USB devices, logged when they change (the adapter switches between phone and Android accessory ids)
usb_poll() {
    now=$(lsusb 2>/dev/null | sort)
    [ "$now" != "$last" ] && { echo "$(date +%H:%M:%S) ---"; echo "$now"; } >>"$L/aarecon/usb.log"
    last=$now
}
last=""
t=0; pulled=""
while [ $t -lt $MAX ]; do
    usb_poll
    if [ -z "$pulled" ]; then
        stick_gone && { pulled=$t; echo "$(date +%H:%M:%S) stick pulled"; }
        [ -z "$pulled" ] && [ $t -ge $FIXED ] && break   # never pulled: fixed length
    else
        NEW=$(stick_back)
        [ -n "$NEW" ] && { echo "$(date +%H:%M:%S) stick back at $NEW"; break; }
    fi
    sleep 2; t=$((t + 2))
done
kill $LP 2>/dev/null
echo "recorded until $(date) ($t s)"

journalctl --no-pager --since "$START" -u oip-pi-androidauto -u ovip-sys-connsrv-androidauto -u oip-pi-dipo \
    -u ovip-sys-conn-carplayapplication -u usbmgr -u mms >"$L/aarecon/journal.txt" 2>&1
ps w 2>/dev/null | grep -iE 'android|carplay|dipo|usbmgr|mms|audiomanager' | grep -v grep >"$L/aarecon/processes-after.txt"
echo "dbus.log: $(wc -l <"$L/aarecon/dbus.log") messages, $(wc -c <"$L/aarecon/dbus.log") bytes"
echo "journal: $(wc -l <"$L/aarecon/journal.txt") lines; usb changes: $(grep -c -- '---' "$L/aarecon/usb.log" 2>/dev/null)"

# Save to whichever mounted stick holds aarecon.done (back from a pull, or never pulled); wait up to 30 min.
[ -z "$DEV" ] && NEW=$M   # dry run: the bind-mounted stick
n=0
while [ -z "$NEW" ] && [ $n -lt 1800 ]; do sleep 3; n=$((n + 3)); NEW=$(stick_back); done
if [ -z "$NEW" ]; then
    echo "stick did not come back; the recording stays in $L until the unit sleeps"
    blinks 2 1.5 1; exit 1
fi
mount -o remount,rw "$NEW" 2>/dev/null
rm -rf "$NEW/aarecon"
cp -r "$L/aarecon" "$NEW/aarecon"
echo "=== done $(date), saved to $NEW ==="
cp "$L/AARECON.log" "$NEW/AARECON.log"
sync
rm -rf "$L" /tmp/nachmi-dbuslog
blinks 5 0.2 0.3        # 5 quick blinks = saved, pull the stick
