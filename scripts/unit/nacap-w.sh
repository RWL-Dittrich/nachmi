#!/bin/sh
# nacap script loader - persistent version, started by nacap-loader.service.
# Runs <name>.cmd on any vfat mount as root and blinks the screen 3x per script.
# No blink at startup.
# Installed on the unit as /var/nacap/w.sh (how-to-interact-with-unit.md); the original is in /var/nacap/backup.
# <name>.persistent.cmd (2026-10-31): not renamed to .done; runs once per insertion of its stick (a marker in
# /tmp/nacap-ran, dropped when the stick's mount is gone), so it runs again every time the stick is plugged in.
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
LOG=/var/nacap/loader.log
RAN=/tmp/nacap-ran
mkdir -p /var/nacap "$RAN" 2>/dev/null

blink() {
    n=${1:-3}
    i=0
    while [ $i -lt $n ]; do
        if [ -w /sys/class/graphics/fb0/blank ]; then
            echo 1 >/sys/class/graphics/fb0/blank 2>/dev/null
            sleep 0.15
            echo 0 >/sys/class/graphics/fb0/blank 2>/dev/null
            sleep 0.15
        fi
        for b in /sys/class/backlight/*/brightness; do
            [ -w "$b" ] || continue
            max=$(cat "${b%/brightness}/max_brightness" 2>/dev/null)
            [ -z "$max" ] && max=255
            echo 0 >"$b" 2>/dev/null; sleep 0.15
            echo "$max" >"$b" 2>/dev/null; sleep 0.15
        done
        i=$((i+1))
    done
}

echo "$(date) loader: started pid=$$" >> "$LOG"
while :; do
    mounts=$(awk '$3=="vfat"{print $1"|"$2}' /proc/mounts)
    # a stick that is gone runs its persistent scripts again when it comes back
    for k in "$RAN"/*; do
        [ -f "$k" ] || continue
        echo "$mounts" | grep -qxF "$(cat "$k")" || rm -f "$k"
    done
    for dm in $mounts; do
        d=${dm%%|*}
        m=${dm#*|}
        if [ -f "$m/nacap-stop" ]; then
            rm -f "$m/nacap-stop" 2>/dev/null
            echo "$(date) loader: stop requested" >> "$LOG"
            exit 0
        fi
        for f in "$m"/*.cmd; do
            [ -f "$f" ] || continue
            mount -o remount,rw "$m" 2>/dev/null
            case "$f" in
            *.persistent.cmd)
                k="$RAN/$(echo "$d$f" | tr -c 'A-Za-z0-9.\n' '_')"
                [ -f "$k" ] && continue
                echo "$dm" > "$k"
                t="$f" ;;
            *)
                t="${f%.cmd}.done"
                mv -f "$f" "$t" 2>/dev/null || continue ;;
            esac
            echo "$(date) loader: running $t" >> "$LOG"
            blink 3
            sh "$t" "$m" >> "$LOG" 2>&1
            echo "$(date) loader: done $t rc=$?" >> "$LOG"
            sync
        done
    done
    sleep 3
done
