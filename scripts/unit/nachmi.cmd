#!/bin/sh
# nachmi.cmd - run our HMI (newhmi/) on the centre display instead of the vendor HMI, until it exits;
# then give the screen back to the vendor HMI.
#
# Needs on the stick:  nachmi/hmi/nachmi-hmi  nachmi/hmi/qml/   (copy of newhmi/build/, made by newhmi/build.sh)
# Optional:            nachmi/writes - order ids our buttons may send to the car, e.g. "262", "all" or "none"; without
#                      it the HMI's default ids (ADR-0020).
#                      Without the file nothing is sent: every button only logs "not sent".
#                      nachmi/touch - "wayland": use the compositor's (9 frames late) touch instead of reading the
#                      panel directly (notes/touch-latency.md, ADR-0010). Only if direct touch misbehaves.
#                      nachmi/keep-running - the stick may be pulled while our HMI runs (the car has one USB port and
#                      the Android Auto adapter needs it, ADR-0011): our HMI keeps running, the log is saved when the
#                      stick comes back. Without it, pulling the stick restores the vendor HMI. The stick back while
#                      our HMI still runs gets a snapshot of the logs at once (3 quick blinks).
#                      nachmi/aa/nachmi-aa - (tools-src/nachmi-aa, notes/openauto.md) our own Android Auto instead of
#                      the vendor daemon, which is then stopped with the HMI and restarted by the restore. Its log
#                      comes back as NACHMI-aa.log.
#                      nachmi/aa/ev-model.bin - (scripts/fetch-ev-model.sh) EV energy model: nachmi-aa offers Google
#                      Maps EV routing (sensor 23, notes/projection-vehicle-data.md §10); without it, no EV routing.
#                      nachmi/cp-1280 - (empty file) CarPlay keeps the vendor's screen size instead of 1632x720.
#                      nachmi/media - (empty file) turns on the media player (radio, USB, Bluetooth; ADR-0014),
#                      off until it has run on the car.
#                      nachmi/dbuslog - (tools-src/dbuslog) logs the whole system bus from before the takeover until
#                      after the restore (NACHMI-dbus.log): our HMI's calls, and the vendor apps' set-up when Restore
#                      restarts them (the Android Auto configuration, notes/projection.md).
# Writes on the stick: NACHMI.log (this script) with the end of our HMI's output, and NACHMI-hmi.out (all of it);
#                      written to /tmp first and copied to the stick. Every copy goes to a new folder
#                      NACHMI-logs/<run start YYYYMMDD-HHMMSS>-<copy 01, 02...>/, so nothing on the stick is written over.
# On the unit:         /run/prohibit_service_start while our HMI runs (the vendor's own app-shutdown flag, tmpfs),
#                      our files in /tmp/nachmi. Only systemctl stop/start, no enable/disable/mask, no remount,
#                      no writes to /var or /Data, except one folder the owner chose to keep: the SSH host keys in
#                      /Data/mnt-wt/nachmi/ssh (devnet.sh, ADR-0013). Switching the car off and on undoes the rest.
# While it runs:       no vendor HMI. parkaid is not stopped, but a reversing-camera picture over our HMI is
#                      untested: park the car. navapp counts one failure per run (ADR-0003).
# Way back:            "Restore factory HMI" on our home screen (tap twice) - our HMI exits and this script
#                      restores the vendor HMI. Also when our HMI crashes, or when the stick is pulled.
#                      Last resort: ignition off and on.
# On the panel:        3 blinks (loader picked it up) ... vendor HMI goes, ours appears ... restore ... vendor HMI
#                      back ... 5 quick blinks = done, pull the stick. If ours shows no window within 60 s, or
#                      stopping the vendor HMI takes over 120 s, the vendor HMI comes back by itself (logged).
#                      NACHMI.log is also saved before and after the stop, so a run cut short leaves a trace. 2 slow blinks = aborted before touching the
#                      HMI (see log). Keep the stick in while our HMI runs if you want the full log.

M="$1"
mount -o remount,rw "$M" 2>/dev/null
# Run 1 (nachmi1): nothing written to the stick after our HMI started reached it, cause unknown. So the log lives
# in tmpfs and save_log copies it to the stick at the very end, with the stick's mount state and kernel messages.
LOG=/tmp/nachmi.log
exec >"$LOG" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== nachmi $(date) ==="
id; uname -a; uptime

W=/tmp/nachmi
FLAG=/run/prohibit_service_start
SM=ovip-sys-hmi-uifwksurfacemanager.service
CORE="ovip-sys-hmi-uifwkmasterprocess.service ovip-sys-hmi-uifwkappprocess.service ovip-sys-hmi-systemapp.service"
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
# A stick that came back after a pull: any mounted vfat whose root has this script, renamed or persistent (the
# loader runs nachmi.persistent.cmd on every insertion without renaming it; scripts/unit/nacap-w.sh). The mount
# point may differ.
stick_back() {
    awk '$3 == "vfat" {print $2}' /proc/mounts | while read -r mp; do
        { [ -f "$mp/nachmi.done" ] || [ -f "$mp/nachmi.persistent.cmd" ]; } && [ -b "$(awk -v m="$mp" '$2 == m {print $1}' /proc/mounts | head -1)" ] && { echo "$mp"; break; }
    done
}
# Our HMI's full output next to this log (NACHMI.log only shows its last lines).
# Every copy in its own new folder, never over an earlier one (car run 2026-11-03: the second run's NACHMI.log
# replaced the first's). A folder that exists already (the clock went back) only moves the number on.
RUN=$(date +%Y%m%d-%H%M%S)
PUSH=0
copy_logs() {
    mount -o remount,rw "$1" 2>/dev/null
    for f in hmi.out aa.log dbus.log; do cap_log "$W/$f"; done
    PUSH=$((PUSH + 1))
    while [ -e "$1/NACHMI-logs/$RUN-$(printf %02d $PUSH)" ]; do PUSH=$((PUSH + 1)); done
    LD="$1/NACHMI-logs/$RUN-$(printf %02d $PUSH)"
    mkdir -p "$LD" || return
    cp "$LOG" "$LD/NACHMI.log"; cp "$W/hmi.out" "$LD/NACHMI-hmi.out" 2>/dev/null
    [ -f "$W/dbus.log" ] && cp "$W/dbus.log" "$LD/NACHMI-dbus.log"
    [ -f "$W/aa.log" ] && cp "$W/aa.log" "$LD/NACHMI-aa.log"
    [ -f "$W/dmesg.log" ] && cp "$W/dmesg.log" "$LD/NACHMI-dmesg.log"
    [ -f "$W/dev/iptables.txt" ] && cp "$W/dev/iptables.txt" "$LD/NACHMI-iptables.txt"  # developer settings (devnet.sh)
    [ -f "$W/dev/dropbear.log" ] && cp "$W/dev/dropbear.log" "$LD/NACHMI-dropbear.log"
    sync
}
# The logs live in RAM (/tmp, ~400 MB for the whole unit) and a long drive keeps adding to them: past 4 MB a log keeps
# its first 256 KB (the start-up) and its last 3 MB. Its writer opened it for appending (>>), so it goes on at the new
# end. shortcut: lines written between the tail and the rewrite (a few ms) are lost.
cap_log() {
    [ -f "$1" ] && [ "$(ls -l "$1" | awk '{print $5}')" -gt 4194304 ] || return 0
    { head -c 256k "$1"; echo; echo "=== $(date) log cut: kept the first 256 KB and the last 3 MB ==="; tail -c 3m "$1"; } >"$1.cut" \
        && cat "$1.cut" >"$1"
    rm -f "$1.cut"
}
save_log() {
    if [ -n "$DEV" ] && [ ! -b "$DEV" ]; then   # pulled (keep-running): wait up to 30 min for it to come back
        echo "waiting for the stick to come back to save this log $(date)"
        n=0; B=""
        while [ -z "$B" ] && [ $n -lt 1800 ]; do sleep 3; n=$((n + 3)); B=$(stick_back); done
        [ -n "$B" ] || return
        M=$B
    fi
    echo "--- stick mount: $(grep " $M " /proc/mounts || echo "none at $M")"
    echo "--- dmesg (last 15 lines)"; dmesg | tail -15
    dmesg >"$W/dmesg.log" 2>&1  # all of it (USB connects and disconnects during an Android Auto session)
    copy_logs "$M"
}
# 2 slow blinks = aborted before touching the HMI.
abort() { echo "ABORT: $*, HMI untouched"; save_log; blinks 2 1 1; exit 1; }

for f in nachmi-hmi qml/main.qml; do
    [ -f "$M/nachmi/hmi/$f" ] || abort "$M/nachmi/hmi/$f missing"
done
# Our HMI already runs from the boot start (bootstart/, ADR-0017): a second one would fight it for the screen.
[ -e /run/nachmi/takeover ] && abort "our HMI runs from the boot start (nachmi-off.cmd turns that off)"
[ -S /tmp/wayland-0 ] || abort "no Wayland socket /tmp/wayland-0"
[ -e "$FLAG" ] && abort "$FLAG already exists (vendor shutdown in progress?)"

# Staged boot starts apps that Require= the HMI master; stopping before it is done gets undone (qmlbench run 2).
n=0
while systemctl is-active ovip-sys-start-unfocussed-staged.service >/dev/null \
      || ! systemctl list-jobs --no-pager | grep -q "No jobs running"; do
    [ $n -ge $IDLE_WAIT ] && { systemctl list-jobs --no-pager; abort "still booting after ${IDLE_WAIT}s"; }
    sleep 5; n=$((n + 5))
done
echo "waited ${n}s for boot; $(uptime)"

# Run from tmpfs, so pulling the stick cannot take our binary away.
rm -rf "$W"; mkdir -p "$W"
cp -r "$M/nachmi/hmi/." "$W/" || abort "copy to $W failed"
# the stick (FAT) has no executable bit: everything we run from the HMI folder (dev1: dropbear stayed "missing")
chmod 755 "$W/nachmi-hmi"; [ -f "$W/dropbear" ] && chmod 755 "$W/dropbear"; [ -f "$W/sftp-server" ] && chmod 755 "$W/sftp-server"
# Car writes (ADR-0020): digits and commas, "all" or "none"; no file or an empty one: the HMI's default ids;
# anything else counts as none.
WRITES=$(tr -d ' \r\n' 2>/dev/null <"$M/nachmi/writes")
case "$WRITES" in all|none) ;; *[!0-9,]*) echo "nachmi/writes ignored: '$WRITES'"; WRITES=none ;; esac
echo "car writes allowed for: ${WRITES:-the HMI's default}"
# Touch (ADR-0010): direct from the panel unless nachmi/touch says "wayland".
TOUCH=$(tr -d ' \r\n' 2>/dev/null <"$M/nachmi/touch")
echo "touch: ${TOUCH:-direct}"
# Media player (ADR-0014): only with nachmi/media on the stick.
MEDIA=""; [ -f "$M/nachmi/media" ] && MEDIA=1
echo "media player: $([ -n "$MEDIA" ] && echo on || echo off)"
[ -n "$MEDIA" ] && export NACHMI_MEDIA=1
# nachmi/opaque: our window without alpha (no reverse camera picture under it), if blending ever costs frames
[ -f "$M/nachmi/opaque" ] && { export NACHMI_OPAQUE=1; echo "window: opaque (no camera picture)"; }
# reverse camera: nachmi/camera-place = "x,y,w,h" of parkaid's picture or "off" (as parkaid puts it); nachmi/nofill:
# no ground memory over the hatch (src/car/ReverseCamera, CameraFill)
[ -s "$M/nachmi/camera-place" ] && { export NACHMI_CAMERA_PLACE="$(head -1 "$M/nachmi/camera-place" | tr -d '\r ')"; echo "camera place: $NACHMI_CAMERA_PLACE"; }
[ -f "$M/nachmi/nofill" ] && { export NACHMI_CAMERA_FILL=off; echo "camera fill: off"; }
# nachmi/camera-z: z-order we show parkaid's surface at (default 1); nachmi/camera-noshow: leave showing it to parkaid
[ -s "$M/nachmi/camera-z" ] && { export NACHMI_CAMERA_Z="$(head -1 "$M/nachmi/camera-z" | tr -d '\r ')"; echo "camera z: $NACHMI_CAMERA_Z"; }
[ -f "$M/nachmi/camera-noshow" ] && { export NACHMI_CAMERA_SHOW=off; echo "camera show: off"; }
# nachmi/cp-1280: CarPlay keeps the vendor's screen size (ours is 1632x720, the whole area right of the column)
[ -f "$M/nachmi/cp-1280" ] && { export NACHMI_CP_1280=1; echo "carplay: vendor screen size"; }
# nachmi/aa-cluster (on, map, turns, off) and nachmi/aa-cluster-ui: what nachmi-aa gives the instrument cluster (run.sh)
[ -s "$M/nachmi/aa-cluster" ] && { export NACHMI_AA_CLUSTER="$(tr -d ' \r\n' <"$M/nachmi/aa-cluster")"; echo "cluster: $NACHMI_AA_CLUSTER"; }
[ -s "$M/nachmi/aa-cluster-ui" ] && export NACHMI_AA_CLUSTER_UI="$(tr -d '\r\n' <"$M/nachmi/aa-cluster-ui")"
[ -s "$M/nachmi/cluster-nav" ] && export NACHMI_CLUSTER_NAV="$(tr -d ' \r\n' <"$M/nachmi/cluster-nav")"
# Our own Android Auto (nachmi-aa) instead of the vendor daemon.
OWNAA=""
if [ -f "$M/nachmi/aa/nachmi-aa" ]; then
    cp "$M/nachmi/aa/nachmi-aa" "$W/nachmi-aa" && chmod 755 "$W/nachmi-aa" && OWNAA=1
    [ -f "$M/nachmi/aa/ev-model.bin" ] && cp "$M/nachmi/aa/ev-model.bin" "$W/ev-model.bin" && echo "EV energy model: on"
fi
echo "Android Auto: $([ -n "$OWNAA" ] && echo "ours (nachmi-aa)" || echo "vendor daemon")"

# Stick-pull detection: the stick's block device node disappears when it is unplugged.
# shortcut: only works when the stick is a real block device; off in the dry run (bind mount).
DEV=$(awk -v m="$M" '$2 == m {print $1}' /proc/mounts | head -1)
[ -b "$DEV" ] || DEV=""
echo "stick device: ${DEV:-none, pull detection off}"
KEEP=""; [ -f "$M/nachmi/keep-running" ] && KEEP=1
[ -n "$KEEP" ] && echo "keep-running: pulling the stick does not stop our HMI (Restore button or ignition off does)"

# The HMI = every unit that runs a Wayland client (same definition as the vendor's /usr/bin/recovery).
# parkaid (reversing camera) is not one of them and keeps running.
# The Android Auto daemon draws its own Wayland surface but is not HMI: our HMI drives it (notes/projection.md), so
# it keeps running with the setup the vendor app gave it at boot. With nachmi-aa it is stopped too: both would
# claim the phone.
KEEPAA=oip-pi-androidauto.service; [ -n "$OWNAA" ] && KEEPAA=none
grep -l 'platform wayland' /etc/systemd/system/*.service /lib/systemd/system/*.service 2>/dev/null \
    | xargs -n1 basename | sort -u | grep -vxF "$KEEPAA" >"$W/wayland-units"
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

active_units >"$W/active-before"
nhm_counts >"$W/nhm-before"
echo "--- failed units before"; systemctl --failed --no-pager --no-legend

restore() {
    trap - EXIT INT TERM HUP
    [ -n "$HP" ] && kill "$HP" 2>/dev/null
    # developer settings (SSH, hotspot, joined network): our HMI undoes them as it exits; again here in case it crashed
    [ -f "$W/devnet.sh" ] && { sleep 1; sh "$W/devnet.sh" restore; }
    # nachmi-aa first: the vendor daemon restarted below needs the phone
    [ -n "$AP" ] && { kill "$AP" 2>/dev/null; sleep 1; kill -9 "$AP" 2>/dev/null; echo "nachmi-aa stopped"; }
    # also one started by hand over SSH (a newer build swapped in while testing)
    [ -n "$OWNAA" ] && { killall nachmi-aa 2>/dev/null; sleep 1; killall -9 nachmi-aa 2>/dev/null; }
    echo "=== restoring HMI $(date)"
    # our HMI sets 50 fps while animating (ADR-0002); if it died mid-animation, back to the vendor rate
    /usr/bin/ovip-sys-framerate-reduction.sh nachmi end; echo "frame rate reset rc=$?"
    rm -f "$FLAG"; echo "flag removed: $([ -e "$FLAG" ] && echo NO || echo yes)"
    # the CarPlay daemon kept our settings (picture width): a fresh one for the vendor app (after the flag: its unit
    # does not start while the flag is there)
    systemctl restart oip-pi-dipo.service; echo "CarPlay daemon restarted rc=$?"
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
    # the restarted vendor apps set up their services (Android Auto configuration): keep logging the bus a little
    [ -n "$DL" ] && { sleep 20; kill $DL 2>/dev/null; echo "dbuslog: $(wc -l <"$W/dbus.log") messages"; }
    [ -z "$missing" ] || echo "If the screen stays wrong: switch the car off and on again (nothing was changed permanently)."
    echo "--- failed units after"; systemctl --failed --no-pager --no-legend
    echo "--- /var/lib/systemd/system_status.txt (last 10 lines)"; tail -10 /var/lib/systemd/system_status.txt 2>&1
    nhm_counts >"$W/nhm-after"
    # first number = fail count of the current lifecycle
    new=$(awk 'NR==FNR {b[$1]=$2; next} ($2+0) > (b[$1]+0) {print $1 " " b[$1] "->" $2}' "$W/nhm-before" "$W/nhm-after")
    echo "new NHM failures: ${new:-none}"
    echo "=== our HMI's output (last 60 lines)"; tail -60 "$W/hmi.out" 2>&1
    echo "=== done $(date) ==="
    save_log
    # 5 quick blinks = finished, stick can be pulled.
    blinks 5 0.2 0.3
}
trap restore EXIT
trap 'exit 1' INT TERM HUP

# Optional bus log (nachmi/dbuslog): starts before the takeover, stops after the restore.
DL=""
if [ -f "$M/nachmi/dbuslog" ]; then
    cp "$M/nachmi/dbuslog" "$W/dbuslog" && chmod 755 "$W/dbuslog"
    "$W/dbuslog" >>"$W/dbus.log" 2>"$W/dbuslog.err" & DL=$!
    sleep 1; kill -0 $DL 2>/dev/null && echo "dbuslog running (pid $DL)" || { echo "dbuslog failed:"; cat "$W/dbuslog.err"; DL=""; }
fi
touch "$FLAG" || { echo "ABORT: cannot create $FLAG"; exit 1; }
echo "=== stopping HMI $(date)"
# aatest5: plugged in right after boot, the vendor HMI went and ours never showed, and no log came back (the car was
# switched off first). So the log is saved to the stick before and after the stop, and the stop has a time limit.
copy_logs "$M"
t=$(date +%s)
# SurfaceManager too: while it runs, it keeps windows with unknown IVI ids hidden (takeover run 1).
systemctl stop $(cat "$W/hmi-units") $SM & SP=$!
n=0; while kill -0 $SP 2>/dev/null && [ $n -lt 120 ]; do sleep 1; n=$((n + 1)); done
if kill -0 $SP 2>/dev/null; then
    echo "stop still running after 120s, giving up"; systemctl list-jobs --no-pager; kill $SP; exit 1
fi
wait $SP; echo "stop rc=$? in $(($(date +%s) - t))s"
still=""
for u in $(cat "$W/hmi-units") $SM; do
    s=$(systemctl is-active "$u"); [ "$s" = inactive ] || still="$still $u($s)"
done
echo "not inactive after stop:${still:- none}"

echo "=== starting our HMI $(date)"
copy_logs "$M"
cd "$W"
AP=""
if [ -n "$OWNAA" ]; then
    # Wayland as for our HMI: nachmi-aa shows the phone in its own surface (NACHMI_AA), our HMI places it
    XDG_RUNTIME_DIR=/tmp ./nachmi-aa >>"$W/aa.log" 2>&1 & AP=$!
    sleep 1; kill -0 $AP 2>/dev/null && echo "nachmi-aa running (pid $AP)" || { echo "nachmi-aa failed:"; tail -5 "$W/aa.log"; AP=""; }
fi
# keep-running: nothing is written to the stick until it is back, so it can be pulled cleanly
[ -n "$KEEP" ] && { sync; mount -o remount,ro "$M" 2>/dev/null; }
XDG_RUNTIME_DIR=/tmp HOME=/home/root NACHMI_WRITES="$WRITES" NACHMI_TOUCH="$TOUCH" ./nachmi-hmi -platform wayland >>"$W/hmi.out" 2>&1 &
HP=$!
PULLED=""
START=$(date +%s)
LOOPS=0
while kill -0 "$HP" 2>/dev/null; do
    LOOPS=$((LOOPS + 1)); [ $((LOOPS % 15)) = 0 ] && for f in hmi.out aa.log dbus.log; do cap_log "$W/$f"; done  # every 30 s
    # our HMI must draw its first frame within 60 s, else the vendor HMI comes back (aatest5: nothing on the screen)
    if [ -n "$START" ] && ! grep -q " first frame" "$W/hmi.out" 2>/dev/null; then
        if [ $(($(date +%s) - START)) -ge 60 ]; then
            echo "our HMI showed no window within 60s, stopping it $(date)"; kill "$HP"; sleep 2; kill -9 "$HP" 2>/dev/null; break
        fi
    else
        START=""
    fi
    if [ -n "$DEV" ] && [ ! -b "$DEV" ] && [ -z "$PULLED" ]; then
        [ -z "$KEEP" ] && { echo "stick pulled $(date), stopping our HMI"; kill "$HP"; sleep 1; kill -9 "$HP" 2>/dev/null; break; }
        PULLED=1; echo "stick pulled $(date), our HMI keeps running"
    fi
    # keep-running: the stick back while our HMI runs gets a snapshot of the logs (3 quick blinks)
    if [ -n "$PULLED" ]; then
        B=$(stick_back)
        if [ -n "$B" ]; then
            echo "stick back at $B $(date): log snapshot"; copy_logs "$B"; blinks 3 0.2 0.3
            DEV=$(awk -v m="$B" '$2 == m {print $1}' /proc/mounts | head -1); M=$B; PULLED=""
        fi
    fi
    sleep 2
done
wait "$HP"; echo "our HMI exited rc=$? $(date)"
HP=
# restore() runs on exit
