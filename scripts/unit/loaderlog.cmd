#!/bin/sh
# loaderlog.cmd - read-only: find out why nachmi.cmd runs 1 and 2 wrote nothing to the stick after our HMI started
# and gave no 5 blinks at the end. Changes nothing on the unit; takes about 10 s.
#
# Writes on the stick: LOADERLOG.log, loaderlog/ (copies of the loader's files and of what nachmi.cmd left in /tmp)
# Best run before the car is switched off after a nachmi.cmd run: /tmp, dmesg and logread are lost at power-off;
# /var/nacap (the loader's log) survives.
# On the panel:        3 blinks (loader picked it up) ... 5 quick blinks = done, pull the stick.
# Success:             LOADERLOG.log ends with "=== done".

M="$1"
mount -o remount,rw "$M" 2>/dev/null
exec >"$M/LOADERLOG.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== loaderlog $(date) ==="
id; uname -a; uptime
O="$M/loaderlog"
mkdir -p "$O"

echo "--- nacap-loader unit"
systemctl cat nacap-loader.service 2>&1
systemctl status --no-pager nacap-loader.service 2>&1
echo "--- /var/nacap"
ls -la /var/nacap
# small files only (the loader's script and logs)
for f in /var/nacap/*; do
    [ -f "$f" ] && [ "$(stat -c %s "$f")" -lt 2000000 ] && cp "$f" "$O/"
done
echo "--- loader.log (last 150 lines)"; tail -150 /var/nacap/loader.log 2>&1

echo "--- left over from nachmi.cmd (gone if the car was switched off since)"
ls -la /tmp/nachmi.log /tmp/nachmi /run/prohibit_service_start 2>&1
for f in /tmp/nachmi.log /tmp/nachmi/hmi.out; do [ -f "$f" ] && cp "$f" "$O/"; done

echo "--- stick mounts"; grep -E 'vfat|/media/' /proc/mounts
echo "--- block devices"; ls -la /dev/sd* 2>&1
echo "--- dmesg: USB / disks / FAT (last 80)"; dmesg | grep -iE 'usb|sd[a-z]|scsi|fat|i/o error' | tail -80
echo "--- logread (last 80)"; logread 2>&1 | tail -80
echo "--- journal of the loader (if any)"; journalctl --no-pager -u nacap-loader.service 2>&1 | tail -60
echo "--- /var/lib/systemd/system_status.txt (last 30)"; tail -30 /var/lib/systemd/system_status.txt 2>&1
echo "--- copied"; ls -la "$O"
echo "=== done $(date) ==="
sync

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
# 5 quick blinks = finished, stick can be pulled.
blinks 5 0.2 0.3
