#!/bin/sh
# takeover.cmd - take the whole centre display from the vendor HMI for ~2 minutes, show our QML, give it back.
#
# Needs on the stick:  nachmi/qmlrun  nachmi/bench.qml   (built by tools-src/qmlrun/build.sh)
# Writes on the stick: TAKEOVER.log, nachmi/fb-{before,sm,nosm}.raw (raw /dev/fb0 dumps)
# On the unit:         /run/prohibit_service_start while the HMI is down (the vendor's own app-shutdown flag,
#                      checked by every ovip unit incl. staged boot, LUC and recovery@; tmpfs, gone after reboot),
#                      scratch files in /tmp/nachmi-takeover. Only systemctl stop/start, no enable/disable/mask,
#                      no remount, no writes to /var or /Data. Switching the car off and on undoes everything.
# While it runs:       no vendor HMI, no reversing-camera picture, no climate screen. Park the car.
#                      Tap the screen a few times while the orange banner is visible.
# Passes:              sm   = SurfaceManager still running, vsync on
#                      nosm = SurfaceManager stopped too, vsync on
#                      nosm-novsync = SurfaceManager stopped, vsync off (render throughput)
# Success:             "IVI: registered surface as 'nachmi'", TOUCH lines, RESULT lines per pass,
#                      "HMI restored: yes", "new NHM failures: none".
# On the panel:        3 blinks (loader picked it up) ... HMI gone ~2 min ... HMI back ... 5 quick blinks = done,
#                      pull the stick. 2 slow blinks instead = aborted before touching the HMI (see log).

M="$1"
mount -o remount,rw "$M" 2>/dev/null
exec >"$M/TAKEOVER.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== takeover $(date) ==="
id; uname -a; uptime

W=/tmp/nachmi-takeover
FLAG=/run/prohibit_service_start
SM=ovip-sys-hmi-uifwksurfacemanager.service
CORE="ovip-sys-hmi-uifwkmasterprocess.service ovip-sys-hmi-uifwkappprocess.service ovip-sys-hmi-systemapp.service"
LIMIT=40        # seconds before one benchmark pass is killed (it needs ~17 s)
IDLE_WAIT=180   # seconds to wait for staged boot to finish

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
# 2 slow blinks = aborted before touching the HMI.
abort() { echo "ABORT: $*, HMI untouched"; sync; blinks 2 1 1; exit 1; }

for f in qmlrun bench.qml; do
    [ -f "$M/nachmi/$f" ] || abort "$M/nachmi/$f missing"
done
[ -S /tmp/wayland-0 ] || abort "no Wayland socket /tmp/wayland-0"
[ -e "$FLAG" ] && abort "$FLAG already exists (vendor shutdown in progress?)"

# Staged boot starts apps that Require= the HMI master; stopping before it is done gets undone (run 2).
n=0
while systemctl is-active ovip-sys-start-unfocussed-staged.service >/dev/null \
      || ! systemctl list-jobs --no-pager | grep -q "No jobs running"; do
    [ $n -ge $IDLE_WAIT ] && { systemctl list-jobs --no-pager; abort "still booting after ${IDLE_WAIT}s"; }
    sleep 5; n=$((n + 5))
done
echo "waited ${n}s for boot; $(uptime)"

rm -rf "$W"; mkdir -p "$W"
cp "$M/nachmi/qmlrun" "$M/nachmi/bench.qml" "$W/"
chmod 755 "$W/qmlrun"
mkdir -p "$M/nachmi"

# The HMI = every unit that runs a Wayland client (same definition as the vendor's /usr/bin/recovery).
grep -l 'platform wayland' /etc/systemd/system/*.service /lib/systemd/system/*.service 2>/dev/null \
    | xargs -n1 basename | sort -u >"$W/wayland-units"
: >"$W/hmi-units"
for u in $(cat "$W/wayland-units"); do
    [ "$(systemctl is-active "$u")" = active ] && echo "$u" >>"$W/hmi-units"
done
echo "--- HMI units to stop ($(wc -l <"$W/hmi-units")):"
cat "$W/hmi-units"

active_units() { systemctl list-units --type=service --full --no-legend --no-pager | awk '$3 == "active" {print $1}' | sort; }
# Fail count of the current lifecycle per unit, from the NodeHealthMonitor (what vendor recovery counts).
nhm_counts() {
    for u in $(cat "$W/hmi-units") $SM; do
        echo "$u $(dbus-send --system --print-reply --dest=org.genivi.NodeHealthMonitor /org/genivi/NodeHealthMonitor \
            org.genivi.NodeHealthMonitor.Info.ReadAppStatistics string:"$u" int32:5 2>&1 | awk '/uint32/{printf "%s ", $2} /Error/{print}')"
    done
}
fbdump() { cat /dev/fb0 >"$W/fb-$1.raw" 2>/dev/null; echo "fb dump $1: $(wc -c <"$W/fb-$1.raw") bytes"; }

active_units >"$W/active-before"
nhm_counts >"$W/nhm-before"
echo "--- failed units before"; systemctl --failed --no-pager --no-legend
echo "--- fb0"
for k in name virtual_size bits_per_pixel stride pan; do echo "$k: $(cat /sys/class/graphics/fb0/$k 2>&1)"; done
fbdump before

restore() {
    trap - EXIT INT TERM HUP
    [ -n "$BP" ] && kill "$BP" 2>/dev/null
    echo "=== restoring HMI $(date)"
    rm -f "$FLAG"; echo "flag removed: $([ -e "$FLAG" ] && echo NO || echo yes)"
    grep -qxF "$SM" "$W/active-before" && { systemctl start "$SM"; echo "start $SM rc=$?"; }
    systemctl start $CORE; echo "start core HMI rc=$?"
    active_units >"$W/active-now"
    rest=$(grep -vxF -f "$W/active-now" "$W/active-before")
    [ -n "$rest" ] && { systemctl start $rest; echo "start $(echo $rest | wc -w) other units rc=$?"; }
    n=0
    while [ $n -lt 60 ]; do
        active_units >"$W/active-after"
        missing=$(grep -vxF -f "$W/active-after" "$W/active-before")
        [ -z "$missing" ] && break
        sleep 5; n=$((n + 5))
    done
    if [ -z "$missing" ]; then echo "HMI restored: yes"; else echo "HMI restored: NO, still inactive:"; echo "$missing"; fi
    [ -z "$missing" ] || echo "If the screen stays wrong: switch the car off and on again (nothing was changed permanently)."
    echo "--- failed units after"; systemctl --failed --no-pager --no-legend
    echo "--- /var/lib/systemd/system_status.txt (last 10 lines)"; tail -10 /var/lib/systemd/system_status.txt 2>&1
    nhm_counts >"$W/nhm-after"
    # first number = fail count of the current lifecycle
    new=$(awk 'NR==FNR {b[$1]=$2; next} ($2+0) > (b[$1]+0) {print $1 " " b[$1] "->" $2}' "$W/nhm-before" "$W/nhm-after")
    echo "new NHM failures: ${new:-none}"
    cp "$W"/fb-*.raw "$M/nachmi/" 2>/dev/null
    echo "=== RESULTS"
    for f in "$W"/pass-*.out; do
        [ -f "$f" ] || continue
        echo "[$(basename "$f" .out)]"
        grep -E 'IVI: (registered|compositor|no )|TOUCH|RESULT|BENCH_DONE|SCREEN|GL_RENDERER' "$f"
    done
    echo "=== done $(date) ==="
    sync
    # 5 quick blinks = finished, stick can be pulled.
    blinks 5 0.2 0.3
}
trap restore EXIT
trap 'exit 1' INT TERM HUP

touch "$FLAG" || { echo "ABORT: cannot create $FLAG"; exit 1; }
echo "=== stopping HMI $(date)"
t=$(date +%s)
systemctl stop $(cat "$W/hmi-units"); echo "stop rc=$? in $(($(date +%s) - t))s"
still=""
for u in $(cat "$W/hmi-units"); do
    s=$(systemctl is-active "$u"); [ "$s" = inactive ] || still="$still $u($s)"
done
echo "not inactive after stop:${still:- none}"
echo "--- remaining Wayland clients"; ps | grep 'platform wayland' | grep -v grep

# $1 = label, $2 = swap interval, $3 = framebuffer dump label (empty = none)
run_pass() {
    echo "=== pass $1 $(date)"
    cd "$W"
    XDG_RUNTIME_DIR=/tmp HOME=/home/root QSG_INFO=1 QMLRUN_IVI_ID=nachmi QMLRUN_SWAP_INTERVAL=$2 \
        ./qmlrun -platform wayland "$W/bench.qml" >"$W/pass-$1.out" 2>&1 &
    BP=$!
    n=0
    while kill -0 "$BP" 2>/dev/null && [ $n -lt $LIMIT ]; do
        sleep 1; n=$((n + 1))
        [ $n -eq 3 ] && [ -n "$3" ] && fbdump "$3"
        case $n in 3|8|13) echo "--- top at ${n}s"; top -b -n 1 | head -10 ;; esac
    done
    if kill -0 "$BP" 2>/dev/null; then
        echo "TIMEOUT after ${LIMIT}s, killing pass"; kill "$BP"; sleep 1; kill -9 "$BP" 2>/dev/null
    else
        wait "$BP"; echo "pass exit rc=$?"
    fi
    BP=
    grep -vE 'GL_EXTENSIONS' "$W/pass-$1.out"
}

run_pass sm 1 sm
echo "=== stopping $SM"
systemctl stop "$SM"; echo "stop rc=$? state=$(systemctl is-active "$SM")"
run_pass nosm 1 nosm
run_pass nosm-novsync 0 ""
# restore() runs on exit
