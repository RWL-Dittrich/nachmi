#!/bin/sh
# radiorec.cmd - read-only recording of how the vendor HMI drives the radio (FM, DAB, AM), and optionally USB music
# and Bluetooth audio, for our media player (notes/radio-stack.md, notes/media-stack.md, notes/car-data-wanted.md
# items 6-10). The vendor HMI keeps running; nothing is stopped or sent to the car.
#
# Needs on the stick:  nachmi/dbuslog   (tools-src/dbuslog/build/dbuslog)
#                      optional: a folder of MP3s (e.g. Music/) for the USB part
# Writes on the stick: RADIOREC.log (summary) and radiorec/:
#                      part 1 (right away): station logos, vendor radio QML, /etc/brs, mms databases, D-Bus
#                      introspection, AudioManager lists, file listings
#                      part 2 (after the stick comes back): dbus.log (the whole system bus while you use the radio),
#                      keys.bin (raw /dev/vuc_key during the steering-wheel test), journal.txt
# On the unit:         reads files, listens on the bus, reads /dev/vuc_key for 25 s. Files in /tmp until saved.
#
# What to do (car on, vendor HMI up, phone paired if you do the Bluetooth part):
#   Insert. 3 blinks (picked up). Wait for 1 LONG blink (part 1 saved, 30 s to 2 min): recording runs now.
#   Use the vendor HMI as in the step list (notes/radio-recording.md). The stick stays in until you are done.
#   Pull the stick = end of recording. Put it back in. Wait for 1 LONG blink, then press the steering-wheel keys
#   for 20 s. 5 quick blinks = saved, pull the stick. 2 slow blinks = something went wrong (RADIOREC.log says what).
# Never pulled (e.g. dry run): records 60 s, then saves.

M="$1"
MAX=2400                # recording ends at the latest after 40 min
FIXED=60                # never pulled: record this long (s)
KEYS=25                 # steering-wheel key capture (s)
L=/tmp/nachmi-radiorec
rm -rf "$L"; mkdir -p "$L/radiorec"
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
R="$M/radiorec"         # part 1 goes straight to the stick (logos can be large); part 2 to $L first
mount -o remount,rw "$M" 2>/dev/null
rm -rf "$R"; mkdir -p "$R"
exec >"$L/RADIOREC.log" 2>&1   # in RAM: the stick goes read-only and gets pulled
echo "=== radiorec $(date) ==="
uptime

# $1 blinks of $2 s dark / $3 s light. Backlight levels are put back as they were.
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

# The stick is "there" while its block device exists (as in aarecon.cmd). Dry run: a bind mount, never pulled.
DEV=$(awk -v m="$M" '$2 == m {print $1}' /proc/mounts | head -1)
[ -b "$DEV" ] || DEV=""
stick_gone() { [ -n "$DEV" ] && [ ! -b "$DEV" ]; }
stick_back() {
    awk '$3 == "vfat" {print $2}' /proc/mounts | while read -r mp; do
        [ -f "$mp/radiorec.done" ] && [ -b "$(awk -v m="$mp" '$2 == m {print $1}' /proc/mounts | head -1)" ] && { echo "$mp"; break; }
    done
}

if [ ! -f "$M/nachmi/dbuslog" ]; then
    echo "ABORT: $M/nachmi/dbuslog missing"; cp "$L/RADIOREC.log" "$M/RADIOREC.log"; sync
    blinks 2 1.5 1; exit 1
fi
cp "$M/nachmi/dbuslog" /tmp/nachmi-dbuslog && chmod 755 /tmp/nachmi-dbuslog
echo "stick: $M on ${DEV:-no block device (dry run)}"

# ------------------------------------------------------------------------------------------- part 1: files
introspect() {  # service object -> radiorec/introspect-<file>.xml
    dbus-send --system --print-reply --reply-timeout=3000 --dest="$1" "$2" org.freedesktop.DBus.Introspectable.Introspect \
        >"$R/introspect-$3.txt" 2>&1
}
am() {  # AudioManager CommandInterface call -> radiorec/am-<method>.txt
    dbus-send --system --print-reply --reply-timeout=3000 --dest=com.contiautomotive.Multimedia.AudioManager \
        /com/contiautomotive/Multimedia/AudioManager org.genivi.audiomanager.CommandInterface."$1" >"$R/am-$1.txt" 2>&1
}

echo; echo "--- radio core"
systemctl --no-pager status brs-amfmcore.service 2>&1 | head -12
ps w 2>/dev/null | grep -iE 'brsCore|RadioApp|mms|btsvc|MediaApp' | grep -v grep
mount >"$R/mount.txt"; df -h >"$R/df.txt" 2>&1
ls -la /etc/brs >"$R/etc-brs.txt" 2>&1
mkdir -p "$R/etc-brs"; cp -p /etc/brs/* "$R/etc-brs/" 2>/dev/null
echo "/etc/brs: $(ls /etc/brs 2>/dev/null | wc -l) files, copied $(ls "$R/etc-brs" | wc -l)"

echo; echo "--- station logos and vendor radio QML"
ls -lR /media/datastore/radio >"$R/datastore-radio-ls.txt" 2>&1
echo "datastore/radio: $(du -sk /media/datastore/radio 2>/dev/null | cut -f1) KiB, $(find /media/datastore/radio -type f 2>/dev/null | wc -l) files"
if [ -d /media/datastore/radio ]; then
    tar czf "$R/datastore-radio.tgz" -C /media/datastore radio 2>&1 | tail -3
    echo "datastore-radio.tgz: $(du -k "$R/datastore-radio.tgz" | cut -f1) KiB"
fi
QML=/media/datastore/ui/HMIApplications/Radio
if [ -d "$QML" ]; then
    tar czf "$R/vendor-radio-ui.tgz" -C /media/datastore/ui/HMIApplications Radio 2>&1 | tail -3
    echo "vendor-radio-ui.tgz: $(du -k "$R/vendor-radio-ui.tgz" | cut -f1) KiB"
else
    echo "no $QML"
fi
find /media/datastore -maxdepth 4 \( -iname '*radio*' -o -iname '*logo*' -o -iname '*media*' \) >"$R/datastore-find.txt" 2>&1
# where RadioApp keeps the logo country code (persistence files with radio in their name)
find /Data /var/lib /var/local /mnt/mmc_ovip_rw -xdev -maxdepth 6 \( -iname '*radio*' -o -iname '*country*' \) >"$R/persistence-find.txt" 2>&1
echo "persistence files found: $(wc -l <"$R/persistence-find.txt")"

echo; echo "--- media service databases"
ls -la /var/lib/mms >"$R/var-lib-mms.txt" 2>&1
mkdir -p "$R/mms"
for f in /var/lib/mms/*.db; do
    [ -f "$f" ] && [ "$(du -k "$f" | cut -f1)" -lt 51200 ] && cp -p "$f" "$R/mms/"
done
echo "mms databases copied: $(ls "$R/mms" | wc -l)"

echo; echo "--- D-Bus"
introspect com.continental_corporation.DBus.radioservices.RadioMessageService /RadioServicesDBusServer radiomessage
introspect com.continental_corporation.DBus.radioservices.AudioSource /AudioSource radio-audiosource
introspect com.contiautomotive.Multimedia /com/contiautomotive/Multimedia mms
introspect com.contiautomotive.Bluetooth.MgrService /com/contiautomotive/Bluetooth/BtObject bluetooth
introspect com.contiautomotive.IAudioSource.media /audio/source/media media-audiosource
introspect com.contiautomotive.Multimedia.AudioManager /com/contiautomotive/Multimedia/AudioManager audiomanager
am GetListMainSources; am GetListMainConnections; am GetListMainSinks
for f in "$R"/introspect-*.txt "$R"/am-*.txt; do echo "$(basename "$f"): $(wc -l <"$f") lines"; done
ls -la /dev/vuc_key* /dev/input/ >"$R/dev-keys.txt" 2>&1
cp "$L/RADIOREC.log" "$M/RADIOREC.log"   # part 1 log, in case the stick never comes back
sync

# ----------------------------------------------------------------------------------------- part 2: the bus
mount -o remount,ro "$M" 2>/dev/null   # read-only, so pulling it leaves the FAT clean
START=$(date '+%Y-%m-%d %H:%M:%S')
/tmp/nachmi-dbuslog >"$L/radiorec/dbus.log" 2>"$L/radiorec/dbuslog.err" &
LP=$!
sleep 1
kill -0 $LP 2>/dev/null && REC="dbuslog running" || REC="dbuslog FAILED: $(cat "$L/radiorec/dbuslog.err")"
echo; echo "--- recording from $START: $REC"
if [ -n "$DEV" ] && ! kill -0 $LP 2>/dev/null; then   # no bus recording: part 2 would be useless
    mount -o remount,rw "$M" 2>/dev/null; cp "$L/RADIOREC.log" "$M/RADIOREC.log"; sync
    blinks 2 1.5 1; exit 1
fi
blinks 1 2 0.5          # 1 long blink = part 1 saved, use the radio now
t=0; pulled=""; NEW=""
while [ $t -lt $MAX ]; do
    if [ -z "$pulled" ]; then
        stick_gone && { pulled=$t; echo "$(date +%H:%M:%S) stick pulled"; }
        [ -z "$pulled" ] && [ -z "$DEV" ] && [ $t -ge $FIXED ] && break   # never pulled: fixed length
    else
        NEW=$(stick_back)
        [ -n "$NEW" ] && { echo "$(date +%H:%M:%S) stick back at $NEW"; break; }
    fi
    sleep 2; t=$((t + 2))
done
[ -z "$DEV" ] && NEW=$M
n=0
while [ -z "$NEW" ] && [ $n -lt 1800 ]; do sleep 3; n=$((n + 3)); NEW=$(stick_back); done   # wait up to 30 min more

# Steering-wheel keys: raw records from the device the vendor HMI master reads (notes/media-stack.md §5), while
# the bus keeps recording what the vendor does with them.
if [ -n "$NEW" ]; then
    blinks 1 2 0.5      # 1 long blink = press the wheel keys now
    cat /dev/vuc_key >"$L/radiorec/keys.bin" 2>"$L/radiorec/keys.err" &   # raw: hexdump buffered and lost them (radiorec 2026-10-31)
    KP=$!
    sleep $KEYS
    kill $KP 2>/dev/null
    echo "keys.bin: $(wc -c <"$L/radiorec/keys.bin") bytes"
fi
kill $LP 2>/dev/null
echo "recorded until $(date)"
journalctl --no-pager --since "$START" -u brs-amfmcore -u mms -u bluetooth -u media-audiomanager \
    >"$L/radiorec/journal.txt" 2>&1
echo "dbus.log: $(wc -l <"$L/radiorec/dbus.log") messages; radioCommand: $(grep -c radioCommand "$L/radiorec/dbus.log"), radioMessage: $(grep -c radioMessage "$L/radiorec/dbus.log"), mms Playback: $(grep -c 'Multimedia.Playback' "$L/radiorec/dbus.log")"

if [ -z "$NEW" ]; then
    echo "stick did not come back; the recording stays in $L until the unit sleeps"
    blinks 2 1.5 1; exit 1
fi
mount -o remount,rw "$NEW" 2>/dev/null
cp "$L/radiorec/"* "$NEW/radiorec/" 2>/dev/null || { mkdir -p "$NEW/radiorec"; cp "$L/radiorec/"* "$NEW/radiorec/"; }
echo "=== done $(date), saved to $NEW ==="
cp "$L/RADIOREC.log" "$NEW/RADIOREC.log"
sync
rm -rf "$L" /tmp/nachmi-dbuslog
blinks 5 0.2 0.3        # 5 quick blinks = saved, pull the stick
