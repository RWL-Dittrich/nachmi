#!/bin/sh
# run.sh - our HMI at boot in place of the vendor HMI (ADR-0017, bootstart/README.md). Started by nachmi.service
# once nachmi-gate.service has set /run/nachmi/takeover; the vendor HMI units are skipped meanwhile (drop-ins).
#
# Runs the installed HMI (/Data/mnt-wt/nachmi/current/, copied to /tmp/nachmi-boot first so an install cannot change
# it underneath) with NACHMI_BOOT=1, plus our own Android Auto when installed (current/aa/). Settings: the same flag
# files as nachmi/ on the stick, in /Data/mnt-wt/nachmi/conf/ (writes, touch, media, opaque, cp-1280, camera-place,
# camera-z, camera-noshow, nofill, aa-cluster, aa-cluster-ui, cluster-nav; cam-off is read by gate.sh). shortcut: read here and in nachmi.cmd separately; share them when nachmi.cmd is
# reworked (it is in use, ADR-0017 phase 2 left it alone).
#
# Way back to the vendor HMI, for the rest of this drive (restore()):
#   - "Restore factory HMI" (our HMI exits with 0 after its first frame),
#   - a crash (any other exit, no window within NACHMI_FIRST_FRAME_S, 60 s, or frozen: no heartbeat for NACHMI_HANG_S,
#     20 s): restarted twice, the third time restore,
#   - /run/nachmi/restore-request (nachmi-off.cmd, nachmi-uninstall.cmd: they write it, then stop our HMI).
# Once our HMI has shown its window and kept running for NACHMI_STABLE_S (60 s), the gate's bad-boot count goes back
# to 0. At power-off systemd stops this unit: our HMI quits (SIGTERM), nothing is restored.
# Logs: /tmp/nachmi-boot/ while it runs; at the end run.log and the end of each HMI output go to
# /mnt/mmc_ovip_rw/nachmi/logs/run-<n>/ on the eMMC (the last 20 drives and this boot, 150 MB at most, the outputs
# whole; /Data/mnt-wt/nachmi/logs/ without the eMMC), also every CAP_EVERY s while it runs.
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
N=/Data/mnt-wt/nachmi
B=$N/boot
CONF=$N/conf
RUN=/run/nachmi
W=/tmp/nachmi-boot
FIRST_FRAME_S=${NACHMI_FIRST_FRAME_S:-60}
STABLE_S=${NACHMI_STABLE_S:-60}
HANG_S=${NACHMI_HANG_S:-20}  # no heartbeat for this long = frozen (it comes every 5 s)
HB=/tmp/nachmi-boot/heartbeat
CAP_EVERY=${NACHMI_CAP_EVERY:-30}
CAM_GUARD_S=${NACHMI_CAM_GUARD_S:-10}  # seconds between the camera guard's looks (cam_guard)
MAX_RESTARTS=2
AA_RESTARTS=${NACHMI_AA_RESTARTS:-5}  # nachmi-aa restarts per boot (aa_loop)
SM=ovip-sys-hmi-uifwksurfacemanager.service
CORE="ovip-sys-hmi-uifwkmasterprocess.service ovip-sys-hmi-uifwkappprocess.service ovip-sys-hmi-systemapp.service"
STAGED=ovip-sys-start-unfocussed-staged.service
RUNUP=/tmp/uifwk.internalapp.runup_complete  # ovip-sys-hmi-uifwk-runup-complete.path

rm -rf "$W"; mkdir -p "$W"
LOG=$W/run.log
exec >>"$LOG" 2>&1
log() { echo "$(cut -d' ' -f1 /proc/uptime) s $(date '+%T'): $*"; }
log "=== nachmi boot start"
cat "$RUN/gate.log" 2>/dev/null

# A log in RAM over 4 MB keeps its first 256 KB and last 3 MB (from nachmi.cmd, tested on the unit's busybox). The
# writers open their files with >> (O_APPEND), so they carry on at the new end with no hole. Every CAP_EVERY s.
# What save_out had not yet saved of it (the end) is still there after the cut: its offset moves with it.
size() { ls -l "$1" | awk '{print $5}'; }
cap_log() {
    [ -f "$1" ] && s0=$(size "$1") && [ "$s0" -gt 4194304 ] || return 0
    { head -c 256k "$1"; echo; echo "=== $(date) log cut: kept the first 256 KB and the last 3 MB ==="; tail -c 3m "$1"; } >"$1.cut" \
        && cat "$1.cut" >"$1"
    rm -f "$1.cut"
    o=$(cat "$W/.off-${1##*/}" 2>/dev/null) || return 0
    o=$(( $(size "$1") - (s0 - o) )); [ $o -lt 0 ] && o=0
    echo $o >"$W/.off-${1##*/}"
}

# Where the run folders go: the eMMC (owner, 2026-11-10: "all our logging to the eMMC"). They are rewritten every
# CAP_EVERY s, about 300 KB each time, which was all written to the 113 MB NAND partition /Data. /mnt/mmc_ovip_rw is
# ext4, mounted by early-init.sh about 4 s after power-on, before this script gets here. Without it (not mounted, not
# writable): /Data as before. The run number carries on from /Data's. gate.log stays on /Data: a line per boot, and the
# gate runs before the eMMC is there.
L=$N/logs
MAX_KB=20480  # /Data is 113 MB in all: the outputs are saved cut there (keep_ends)
WHOLE=""
E=${NACHMI_EMMC:-/mnt/mmc_ovip_rw}
if grep -q " $E " /proc/mounts 2>/dev/null && mkdir -p "$E/nachmi/logs" 2>/dev/null && touch "$E/nachmi/logs/.w" 2>/dev/null; then
    rm -f "$E/nachmi/logs/.w"
    L=$E/nachmi/logs
    MAX_KB=${NACHMI_LOGS_MAX_KB:-153600}; WHOLE=1  # owner, 2026-11-16: the last 20 drive logs (was 5), 150 MB in all, on the eMMC
    [ -f "$L/run-seq" ] || cp "$N/logs/run-seq" "$L/run-seq" 2>/dev/null
    rm -rf "$N"/logs/run-[0-9]*  # the runs from before the eMMC: nothing but the drive logs stays (owner, 2026-11-13)
fi
# This boot's folder in $L, made at the start. Kept (prune_logs; owner, 2026-11-13: "I don't want any logging except
# this to stay on the car"): the last $DRIVES (20) boots in which the car was on (the file "drive", save_logs) and this boot's,
# MAX_KB in all: the oldest goes first, this boot's never. A boot without a drive (while it charges the unit boots
# every 10 minutes for two, car off) is removed by the next boot, so the last boot's log is there until then.
# save_logs fills it at the end and every CAP_EVERY s while our HMI runs: on 2026-11-04 the unit kept no run at all
# (no SIGTERM at power-off, and the vendor HMI came back without a restore here), so the logs must be on flash before
# anything goes wrong.
D=""
runs() { ls "$L" | sed -n 's/^run-\([0-9][0-9]*\)$/\1/p' | sort $1; }
DRIVES=${NACHMI_LOGS_DRIVES:-20}
prune_logs() {
    drives=0
    for k in $(runs -rn); do
        [ -f "$L/run-$k/drive" ] && drives=$((drives + 1)) && [ $drives -le $DRIVES ] && continue
        [ "$L/run-$k" = "$D" ] || rm -rf "$L/run-$k"
    done
    for k in $(runs -n); do
        [ "$(du -sk "$L" | cut -f1)" -gt "$MAX_KB" ] || break
        [ "$L/run-$k" = "$D" ] || rm -rf "$L/run-$k"
    done
}
new_run_dir() {
    n=$(tr -dc 0-9 2>/dev/null <"$L/run-seq"); n=$(( ${n:-0} + 1 ))
    D=$L/run-$n
    mkdir -p "$D" && echo $n >"$L/run-seq"
    prune_logs
}

# An output's first 1500 lines and its last 3000: the start of a drive, where the phone connects, was gone from the
# kept log of a drive longer than about 40 minutes (only the end was kept before 2026-11-12).
keep_ends() {
    if [ "$(wc -l <"$1")" -gt 4500 ]; then
        head -n 1500 "$1"; echo "=== lines left out here: the first 1500 and the last 3000 are kept ==="; tail -n 3000 "$1"
    else
        cat "$1"
    fi
}

# An output to this boot's folder. On the eMMC whole: what came since the last save is added ($W/.off-<name> is how far
# it got; the copy in RAM is cut by cap_log, the saved one is not). One saved output over 14 MB keeps its first 1 MB
# and last 8 MB. shortcut: so a drive is 30 MB at most only with two big outputs; MAX_KB bounds the rest.
# On /Data: written next to its old copy and then renamed over it, so a power cut mid-save keeps the last full copy.
save_out() {
    b=${1##*/}
    if [ -z "$WHOLE" ]; then keep_ends "$1" >"$D/.$b" && mv "$D/.$b" "$D/$b"; return; fi
    o=$(cat "$W/.off-$b" 2>/dev/null); o=${o:-0}; s=$(size "$1")
    [ "$s" -gt "$o" ] || return 0
    tail -c +$((o + 1)) "$1" | head -c $((s - o)) >>"$D/$b" && echo "$s" >"$W/.off-$b"
    [ "$(size "$D/$b")" -gt 14680064 ] || return 0
    { head -c 1m "$D/$b"; echo; echo "=== $(date) log cut: kept the first 1 MB and the last 8 MB ==="; tail -c 8m "$D/$b"; } >"$D/.$b" \
        && mv "$D/.$b" "$D/$b"
}
# The file "drive" marks a boot in which the car was on (car_up: seconds since boot when it came on, set in the main
# loop) and holds "<start> <length>" for our HMI's Drive logs page: the start as seconds since 1970 and the length in
# seconds, to now while the car is on. The start is worked back from now, so it follows the clock the car sets
# during the boot.
save_logs() {
    cp "$LOG" "$D/.run.log" && mv "$D/.run.log" "$D/run.log"
    for f in "$W"/hmi-*.out "$W"/aa.log "$W"/cp-bus.log "$W"/sweep.log; do  # sweep.log: the HMI's Drive logs page starts it
        [ -f "$f" ] && save_out "$f"
    done
    [ -f /tmp/nachmi-cam.log ] && cp /tmp/nachmi-cam.log "$D/nachmi-cam.log"  # the camera library (ADR-0021), a few lines
    # the kernel's USB lines of this boot (owner, 2026-11-16: Android Auto lost after car on, run-588: did the phone
    # leave the bus or did nachmi-aa lose it?). Its times are seconds since boot: the first line ties them to the clock.
    # shortcut: the kernel's buffer as it is now, written over each time; lines pushed out of the buffer are gone.
    { echo "uptime $(cut -d' ' -f1 /proc/uptime) s at $(date '+%Y-%m-%d %H:%M:%S')"; dmesg 2>/dev/null | grep -i 'usb\|hub'; } >"$D/.kernel-usb.log" \
        && mv "$D/.kernel-usb.log" "$D/kernel-usb.log"
    # what CarPlay's connect leans on, from this boot's journal (in RAM, gone at power-off; until 2026-11-19 only the
    # boot in which the logs stick went in had it): Bonjour (mdnsd), the CarPlay daemon, the network (connman).
    timeout -t 10 journalctl -b --no-pager -u mdnsd -u oip-pi-dipo -u connman >"$D/.cp-journal.log" 2>&1 \
        && mv "$D/.cp-journal.log" "$D/cp-journal.log"
    if [ -n "$car_up" ]; then
        case "$(cat "$W"/hmi-*.out 2>/dev/null | grep "power: car o" | tail -n 1)" in
        *"car on"*|"") len=$(( $(cut -d. -f1 /proc/uptime) - car_up )); echo "$(( $(date +%s) - len )) $len" >"$D/.drive" && mv "$D/.drive" "$D/drive" ;;
        esac
        [ -f "$D/drive" ] || echo "$(date +%s) 0" >"$D/drive"
    fi
    prune_logs
    sync
}
# nachmi-aa again when it ends: a crash, or its own exit 3 when the USB hub looks stuck (the same device came again and
# again with no phone session, car 2026-11-09 17:55: Android Auto lost for the whole drive). At most AA_RESTARTS
# times per boot, 2 s apart; the last start runs without that exit. $W/aa.pid is the running one, for stop_aa.
# shortcut: a key from our HMI in the 2 s gap is lost (car off then: the new one waits for a phone); hand nachmi-aa
# the car state at start if that is ever seen.
# Ahead of the rest (nice -10): music that started within 10 s of our HMI's first frame had underruns in its first
# 10 s in 4 of 5 boots, later starts in 0 of 8 (car 2026-11-20..22): the boot and our HMI building its screens are
# busy then. shortcut: starvation is the suspect, not shown; take it out if the underruns at the start stay.
# Without a nice that takes it (checked once): started as before.
aa_loop() {
    r=0
    NICE=""; nice -n -10 true 2>/dev/null && NICE="nice -n -10"
    while :; do
        X=1; [ $r -ge "$AA_RESTARTS" ] && X=0  # the last one stays, stuck or not (a phone may still come)
        NACHMI_AA_STUCK_EXIT=$X XDG_RUNTIME_DIR=/tmp $NICE ./nachmi-aa >>"$W/aa.log" 2>&1 & echo $! >"$W/aa.pid"
        wait $!; rc=$?
        [ -e "$W/aa.stop" ] && return 0  # stop_aa
        [ $r -ge "$AA_RESTARTS" ] && { log "nachmi-aa ended (rc $rc), no restart left"; return 0; }
        r=$((r + 1)); log "nachmi-aa ended (rc $rc), restart $r of $AA_RESTARTS"
        sleep 2
        [ -e "$W/aa.stop" ] && return 0
    done
}
# the loop first (no new start), then nachmi-aa itself; "hard": SIGKILL after 1 s (restore: the vendor daemon needs the phone)
stop_aa() {
    [ -n "$BP" ] && kill "$BP" 2>/dev/null  # the bus log ends with it (restore, power-off)
    [ -n "$AP" ] || return 0
    touch "$W/aa.stop"  # the loop may see its nachmi-aa end before its own SIGTERM lands
    kill "$AP" 2>/dev/null
    C=$(cat "$W/aa.pid" 2>/dev/null)
    [ -n "$C" ] && kill "$C" 2>/dev/null
    [ "$1" = hard ] && { sleep 1; kill -9 "$AP" $C 2>/dev/null; }
    return 0
}

BP=""
new_run_dir

# The vendor HMI as it would have started at boot: SurfaceManager and the core first (as nachmi.cmd's restore), then
# every other vendor HMI unit a target wants, then the staged boot again (it starts the remaining apps).
restore() {
    log "=== restoring the vendor HMI: $*"
    stop_aa hard
    [ -f "$W/devnet.sh" ] && sh "$W/devnet.sh" restore  # our HMI undoes it as it exits; again in case it crashed
    /usr/bin/ovip-sys-framerate-reduction.sh nachmi end; log "frame rate reset rc=$?"
    rm -f "$RUN/takeover" "$RUN/own-aa" "$RUN/restore-request" "$RUN/cam"  # cam: parkaid as stock under the vendor HMI
    # The CarPlay daemon kept running under our HMI with our settings (picture width): a fresh one, which the vendor
    # CarPlay app sets up as at boot (car 2026-11-08: the vendor's CarPlay showed no picture after a Restore).
    systemctl restart oip-pi-dipo.service; log "CarPlay daemon restarted rc=$?"
    systemctl start "$SM"; log "start SurfaceManager rc=$?"
    systemctl start $CORE; log "start core rc=$?"
    rest=""
    for u in $(sh "$B/vendor-units.sh") oip-pi-androidauto.service; do
        case " $SM $CORE " in *" $u "*) continue ;; esac
        ls /etc/systemd/system/*.wants/"$u" /lib/systemd/system/*.wants/"$u" >/dev/null 2>&1 && rest="$rest $u"
    done
    systemctl start $rest; log "start $(echo $rest | wc -w) other units rc=$?"
    systemctl start "$STAGED"; log "staged boot rc=$?"
    save_logs
    exit 0
}

# The camera library's guard (ADR-0021): parkaid started more than once in this boot (the vendor restarts it after a
# failure, 3 times, then the whole unit): the library may be the cause, so it stops acting at once (flag gone; it
# looks once a second) and in the boots after (boot/cam-off-auto, cleared by the next install).
cam_guard() {
    [ -e "$RUN/cam" ] || return 0
    n=$(timeout -t 5 journalctl -b --no-pager -o cat -u ovip-parking-aid.service 2>/dev/null | grep -c "^Started ")
    [ "${n:-0}" -gt 1 ] || return 0
    rm -f "$RUN/cam"
    echo "parkaid started $n times ($(basename "$D"))" >"$B/cam-off-auto"
    log "camera library off: parkaid started $n times in this boot (boot/cam-off-auto until the next install)"
}

# power-off (systemd stops us; our HMI gets SIGTERM at the same time): no restore
stopping() {
    trap - TERM INT
    log "=== stopped (power-off)"
    [ -n "$HP" ] && kill "$HP" 2>/dev/null
    stop_aa
    sleep 1
    save_logs
    exit 0
}
trap stopping TERM INT

cp -r "$N/current/." "$W/" || restore "copy of current/ failed"
# the gate only checks that the install is complete (an md5sum there stalls the whole boot): the full check is here,
# on the copy in RAM that runs
(cd "$W" && md5sum -c -s MD5SUMS) || restore "installed HMI damaged (MD5SUMS)"
log "MD5 ok"
chmod 755 "$W/nachmi-hmi"
for f in dropbear sftp-server; do [ -f "$W/$f" ] && chmod 755 "$W/$f"; done

# settings (as nachmi.cmd reads them from the stick)
flag() { tr -d ' \r\n' 2>/dev/null <"$CONF/$1"; }
WRITES=$(flag writes)
# ADR-0020: no file or an empty one: the HMI's default ids; anything but ids, "all" or "none" counts as none
case "$WRITES" in all|none) ;; *[!0-9,]*) log "conf/writes ignored: '$WRITES'"; WRITES=none ;; esac
log "car writes allowed for: ${WRITES:-the HMI's default}"
TOUCH=$(flag touch)
[ -f "$CONF/media" ] && export NACHMI_MEDIA=1
[ -f "$CONF/opaque" ] && export NACHMI_OPAQUE=1
[ -f "$CONF/cp-1280" ] && export NACHMI_CP_1280=1
[ -f "$CONF/nofill" ] && export NACHMI_CAMERA_FILL=off
[ -f "$CONF/camera-noshow" ] && export NACHMI_CAMERA_SHOW=off
[ -s "$CONF/camera-place" ] && export NACHMI_CAMERA_PLACE="$(flag camera-place)"
[ -s "$CONF/camera-z" ] && export NACHMI_CAMERA_Z="$(flag camera-z)"
# what nachmi-aa gives the instrument cluster (on, map, turns, off) and the layout the phone draws its map for (words
# "name=number", tools-src/nachmi-aa/src/ClusterVideo.h; spaces kept)
[ -s "$CONF/aa-cluster" ] && export NACHMI_AA_CLUSTER="$(flag aa-cluster)"
[ -s "$CONF/aa-cluster-ui" ] && export NACHMI_AA_CLUSTER_UI="$(tr -d '\r\n' <"$CONF/aa-cluster-ui")"
# which of the cluster widget's message families our HMI sends the turns in (infonav,zoom,rosace,nav2; default all)
[ -s "$CONF/cluster-nav" ] && export NACHMI_CLUSTER_NAV="$(flag cluster-nav)"
log "touch: ${TOUCH:-direct}, media: ${NACHMI_MEDIA:-off}"

# The CarPlay daemon's side of the system bus, to cp-bus.log (tools-src/dbuslog, listen only; in current/ when the HMI
# build had it): every message from and to com.contiautomotive.cedc. Owner, 2026-11-13: a connect after car off and on
# that showed no connection state and no picture (18:33), and the HMI output alone cannot say whether the daemon sent one.
BP=""
if [ -f "$W/dbuslog" ]; then
    chmod 755 "$W/dbuslog"
    "$W/dbuslog" "eavesdrop=true,sender='com.contiautomotive.cedc'" "eavesdrop=true,destination='com.contiautomotive.cedc'" \
        >>"$W/cp-bus.log" 2>&1 & BP=$!
    log "CarPlay bus log started (pid $BP)"
fi
# The vendor daemons' own trace (DLT): the CarPlay daemon (conn_DigitalIPodOut) logs there and nowhere else, so why it
# takes a connect and then does nothing can only show there (owner, 2026-11-19). Not over TCP: the vendor firewall
# refuses port 3490 before it accepts lo (car 2026-11-20, iptables -S; left as it is). The DLT daemon keeps its own
# trace in RAM, /tmp/dltoffline/*.dlt (LoggingMode=3; 1.6 MB a minute after boot, 5 MB a file, 20 MB in all, so about
# the last quarter of an hour). Kept with the drive once per boot, when our HMI says a CarPlay connect went dead; the
# logs stick and Save to USB take this boot's too (nachmi-logs.cmd, grab.persistent.cmd). Read on the laptop:
# run-arm $NACHMI_ROOTFS/usr/bin/dlt-convert -a <file>.
# Also kept when hfc refuses a CarPlay call (hfc ack 0) and when the knob gets no volume change (car 2026-11-23: neither
# cause could be named without the trace), and for CarPlay trouble whose cause only the daemon knows (car 2026-12-04:
# a stream answered without a route, the screen back with the car without our request, a session lost with the car on).
# shortcut: only these are noticed here, and only the first of a boot; other trouble needs the logs stick in then.
dlt_saved=""
save_dlt() {
    [ -z "$dlt_saved" ] && [ -n "$WHOLE" ] && grep -q -e "carplay: connect .* nothing followed" -e "carplay: hfc ack 0" \
        -e "volume: knob turned, no volume change" -e "answering the daemon without a route" \
        -e "carplay: screen back to the car without our request" -e "carplay: session lost with the car on" "$1" || return 0
    dlt_saved=1
    cp /tmp/dltoffline/*.dlt "$D/" 2>/dev/null && log "CarPlay trouble, refused call or dead volume knob: DLT trace kept with this drive"
}

AP=""
if [ -f "$RUN/own-aa" ] && [ -f "$W/aa/nachmi-aa" ]; then
    cp "$W/aa/nachmi-aa" "$W/nachmi-aa" && chmod 755 "$W/nachmi-aa"
    [ -f "$W/aa/ev-model.bin" ] && cp "$W/aa/ev-model.bin" "$W/ev-model.bin"
    (cd "$W" && aa_loop) & AP=$!
    log "nachmi-aa started (loop pid $AP)"
fi

cd "$W"
i=0
tick=0
cleared=""
car_up=""
while :; do
    i=$((i + 1))
    OUT=$W/hmi-$i.out
    rm -f "$HB"
    XDG_RUNTIME_DIR=/tmp HOME=/home/root NACHMI_BOOT=1 NACHMI_HEARTBEAT="$HB" NACHMI_WRITES="$WRITES" NACHMI_TOUCH="$TOUCH" \
        ./nachmi-hmi -platform wayland >>"$OUT" 2>&1 &
    HP=$!
    log "our HMI started (run $i, pid $HP)"
    # seconds since boot, not the clock: the car sets its clock during the boot (a 22 s jump on 2026-11-03 looked like
    # a frozen HMI)
    t0=$(cut -d. -f1 /proc/uptime); framed=""; why=""; beat=""; beat_at=""
    while kill -0 "$HP" 2>/dev/null; do
        now=$(cut -d. -f1 /proc/uptime)
        tick=$((tick + 1)); [ $((tick % CAM_GUARD_S)) = 0 ] && cam_guard
        [ $((tick % CAP_EVERY)) = 0 ] && { save_logs; cap_log "$OUT"; cap_log "$W/aa.log"; cap_log "$W/cp-bus.log"; cap_log "$LOG"; save_dlt "$OUT"; }
        [ -z "$car_up" ] && grep -q "power: car on" "$OUT" && car_up=$now  # a drive from here (save_logs)
        # nachmi-off.cmd may have run before our HMI started (glovebox stick left in at boot): its killall found nothing
        [ -e "$RUN/restore-request" ] && { log "restore requested: stopping it"; kill "$HP"; sleep 2; kill -9 "$HP" 2>/dev/null; break; }
        # Hang check: our HMI writes a growing number to $HB every 5 s from its GUI thread. Checked only once a beat
        # has come (an older build without the heartbeat is not killed for it).
        b=$(cat "$HB" 2>/dev/null)
        if [ -n "$b" ] && [ "$b" != "$beat" ]; then
            beat=$b; beat_at=$now
        elif [ -n "$beat_at" ] && [ $((now - beat_at)) -ge "$HANG_S" ]; then
            why="frozen: no heartbeat for $HANG_S s"; log "$why: stopping it"
            kill "$HP"; sleep 2; kill -9 "$HP" 2>/dev/null; break
        fi
        if [ -z "$framed" ]; then
            if grep -q " first frame" "$OUT"; then
                framed=$now; log "first frame after $((now - t0)) s"
                # The vendor internal app writes this when it is up (~14 s); its path unit then lets the LUC manager
                # start the rest of the boot (staged boot -> fullUserMode -> unfocussed.target: the Android Auto and
                # CarPlay daemons among others). Without it only a backup timer does, at 50 s.
                if [ ! -e "$RUNUP" ]; then touch "$RUNUP"; log "runup complete: the vendor boot goes on"; fi
            elif [ $((now - t0)) -ge "$FIRST_FRAME_S" ]; then
                why="no window within $FIRST_FRAME_S s"; log "$why: stopping it"
                kill "$HP"; sleep 2; kill -9 "$HP" 2>/dev/null; break
            fi
        elif [ -z "$cleared" ] && [ $((now - framed)) -ge "$STABLE_S" ]; then
            echo 0 >"$B/bad-boots"; sync; cleared=1; log "running for $STABLE_S s: bad-boot count back to 0"
        fi
        sleep 1
    done
    wait "$HP"; rc=$?
    HP=""
    sleep 1  # a SIGTERM to us at the same time (power-off) runs stopping() here
    log "our HMI exited rc=$rc${why:+ ($why)}"
    # nachmi-off.cmd / nachmi-uninstall.cmd from the stick: vendor HMI now, not only from the next boot
    [ -e "$RUN/restore-request" ] && restore "requested from the stick ($(cat "$RUN/restore-request"))"
    # Restore needs a window to tap: exit 0 before the first frame is a crash too
    if [ -n "$framed" ] && [ $rc = 0 ] && ! grep -q "SIGTERM: quitting" "$OUT"; then
        restore "Restore factory HMI"
    fi
    [ $i -gt $MAX_RESTARTS ] && restore "crashed $i times"
    sleep 2
done
