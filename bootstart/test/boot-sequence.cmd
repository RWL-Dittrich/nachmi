#!/bin/sh
# Dry-run sequence for phase 2 (bootstart/test/dryrun.sh, never on the car): gate decisions and the runner (run.sh)
# with a fake HMI (fake-hmi.sh) in the firmware chroot. /Data/mnt-wt, /tmp, /run are separate tmpfs as on the car.
# systemctl "start" and "restart" are only recorded (/tmp/stub-starts). Result lines: PASS/FAIL in BOOTSEQ.log on the fake stick.
M="$1"
exec >"$M/BOOTSEQ.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
mkdir -p /Data/mnt-wt && mount -t tmpfs tmpfs /Data/mnt-wt && mount -t tmpfs tmpfs /tmp && mount -t tmpfs tmpfs /run \
    && mount -t devtmpfs devtmpfs /dev || echo "FAIL test setup (mounts)"
N=/Data/mnt-wt/nachmi
B=$N/boot
check() { if eval "$2"; then echo "PASS $1"; else echo "FAIL $1"; fi; }
fresh() {  # an installed HMI (the fake), count and flags reset
    rm -rf /run/nachmi /tmp/stub-starts /tmp/stub-framerate /tmp/uifwk.internalapp.runup_complete "$N/current" "$N/logs" "$N/conf"
    mkdir -p "$B" "$N/current/qml" "$N/conf"
    cp "$M/nachmi-boot/gate.sh" "$M/nachmi-boot/run.sh" "$M/nachmi-boot/vendor-units.sh" "$B/"
    cp "$M/nachmi-boot/fake-hmi.sh" "$N/current/nachmi-hmi"
    echo "import QtQuick 2.5" >"$N/current/qml/main.qml"
    (cd "$N/current" && md5sum nachmi-hmi qml/main.qml >MD5SUMS)
    echo 0 >"$B/bad-boots"
    touch "$N/autostart"
}
gate() { sh "$B/gate.sh"; }
run() { NACHMI_FIRST_FRAME_S=4 NACHMI_STABLE_S=2 sh "$B/run.sh"; }

# --- vendor-units.sh on the firmware's own unit files
U=$(sh "$M/nachmi-boot/vendor-units.sh")
check "vendor units: 37 (29 Wayland units without the Android Auto daemon, SurfaceManager, speech, 5 diagnostics, GenKit)" '[ "$(echo "$U" | wc -l)" = 37 ]'
check "vendor units: GenKit in (it would hold the cluster's NAV place)" 'echo "$U" | grep -qxF genkit.service'
check "vendor units: the five DLT diagnostics in" '[ "$(echo "$U" | grep -cE '"'"'^(top|topmem|conn-mqtt-healthy-monitor|ovip-sys-gmem-info|ovip-sys-diskfree-statistic)\.service$'"'"')" = 5 ]'
check "vendor units: the speech service in" 'echo "$U" | grep -qxF ovip-sys-speech-app.service'
check "vendor units: master, systemapp, SurfaceManager in" 'echo "$U" | grep -qxF ovip-sys-hmi-uifwkmasterprocess.service && echo "$U" | grep -qxF ovip-sys-hmi-systemapp.service && echo "$U" | grep -qxF ovip-sys-hmi-uifwksurfacemanager.service'
check "vendor units: Android Auto daemon, compositor, parkaid out" '! echo "$U" | grep -qE "^(oip-pi-androidauto|wayland|ovip-parking-aid)\.service$"'

# --- gate
fresh; rm -f "$N/autostart"; gate
check "gate: autostart off -> no takeover" '[ ! -e /run/nachmi/takeover ] && grep -q "autostart off" /run/nachmi/gate.log'
fresh; gate
check "gate: takeover" '[ -e /run/nachmi/takeover ] && [ ! -e /run/nachmi/own-aa ]'
check "gate: bad-boot count 0 -> 1" '[ "$(cat $B/bad-boots)" = 1 ]'
check "gate: exits 0 after a takeover (the unit shows active, not failed)" 'sh $B/gate.sh; [ $? = 0 ]'
check "run.sh: times from /proc/uptime, not the clock (the car sets it during the boot)" '! grep "date +%s" $B/run.sh | grep -qv "D/.drive\|D/drive"'  # but for the drive's start, a clock time
check "gate: decision kept in logs/gate.log" 'grep -q "takeover (try 1 of 2, gate started at" $N/logs/gate.log'
fresh; echo 2 >"$B/bad-boots"; gate
check "gate: 2 bad boots -> no takeover" '[ ! -e /run/nachmi/takeover ] && [ "$(cat $B/bad-boots)" = 2 ]'
fresh; echo broken >>"$N/current/nachmi-hmi"; gate
check "gate: damaged HMI -> takeover anyway (the gate reads no HMI file, run.sh checks)" '[ -e /run/nachmi/takeover ]'
check "gate: tells systemd to write the count file, no whole sync" 'grep -q "^fsync " $B/gate.sh && ! grep -q "^sync" $B/gate.sh'
export FAKE_HMI=stay; run
check "run/damaged: MD5 fails on the RAM copy -> restore, our HMI never started" 'grep -q "installed HMI damaged" /tmp/nachmi-boot/run.log && [ ! -f /tmp/nachmi-boot/hmi-1.out ] && [ "$(sed -n 2p /tmp/stub-starts)" = ovip-sys-hmi-uifwksurfacemanager.service ]'
fresh; rm "$N/current/MD5SUMS"; gate
check "gate: no MD5SUMS (install not finished) -> no takeover" '[ ! -e /run/nachmi/takeover ] && grep -q incomplete /run/nachmi/gate.log'
fresh; rm "$N/current/nachmi-hmi"; gate
check "gate: no nachmi-hmi -> no takeover" '[ ! -e /run/nachmi/takeover ]'
fresh; rm "$B/bad-boots"; mkdir "$B/bad-boots"; gate; rmdir "$B/bad-boots"
check "gate: bad-boot count not writable -> no takeover" '[ ! -e /run/nachmi/takeover ] && grep -q "not writable" /run/nachmi/gate.log'
fresh; mkdir -p "$N/current/aa"; echo aa >"$N/current/aa/nachmi-aa"; gate
check "gate: nachmi-aa installed -> own-aa flag" '[ -e /run/nachmi/takeover ] && [ -e /run/nachmi/own-aa ]'
fresh; gate
check "gate: takeover -> camera library flag (ADR-0021)" '[ -e /run/nachmi/cam ] && grep -q ", camera library" /run/nachmi/gate.log'
fresh; touch "$N/conf/cam-off"; gate
check "gate: conf/cam-off -> no camera library flag" '[ -e /run/nachmi/takeover ] && [ ! -e /run/nachmi/cam ]'
fresh; echo "parkaid started 2 times" >"$B/cam-off-auto"; gate; rm -f "$B/cam-off-auto"
check "gate: boot/cam-off-auto (guard tripped) -> no camera library flag" '[ -e /run/nachmi/takeover ] && [ ! -e /run/nachmi/cam ]'
fresh; rm -f "$N/autostart"; gate
check "gate: autostart off -> no camera library flag" '[ ! -e /run/nachmi/cam ]'

# --- runner: Restore factory HMI after it ran long enough
fresh; echo 262 >"$N/conf/writes"; gate; export FAKE_HMI=quit; run; echo "--- run.log (quit)"; cat /tmp/nachmi-boot/run.log
check "run/quit: HMI started with NACHMI_BOOT and conf/writes" 'grep -q "NACHMI_BOOT=1 NACHMI_WRITES=262" /tmp/nachmi-boot/hmi-1.out'
check "run/quit: bad-boot count back to 0" '[ "$(cat $B/bad-boots)" = 0 ]'
check "run/quit: runup-complete file written after the first frame" '[ -e /tmp/uifwk.internalapp.runup_complete ] && grep -q "runup complete" /tmp/nachmi-boot/run.log'
check "run/quit: takeover flag removed" '[ ! -e /run/nachmi/takeover ]'
check "run/quit: camera library flag removed (parkaid as stock under the vendor HMI)" '[ ! -e /run/nachmi/cam ]'
# the camera guard: parkaid started twice in this boot (journal stub) -> flag gone at once, off in the boots after
fresh; gate; echo 2 >/tmp/stub-parkaid-starts; FAKE_HMI=quit NACHMI_CAM_GUARD_S=2 NACHMI_FIRST_FRAME_S=4 NACHMI_STABLE_S=2 sh "$B/run.sh"; rm -f /tmp/stub-parkaid-starts
check "run/camguard: parkaid restarted -> camera library off, logged, boot/cam-off-auto" 'grep -q "camera library off: parkaid started 2 times" /tmp/nachmi-boot/run.log && [ -s "$B/cam-off-auto" ]'
gate
check "run/camguard: the next boot has no camera library flag" '[ -e /run/nachmi/takeover ] && [ ! -e /run/nachmi/cam ]'
rm -f "$B/cam-off-auto"
fresh; gate; FAKE_HMI=quit NACHMI_CAM_GUARD_S=2 NACHMI_FIRST_FRAME_S=4 NACHMI_STABLE_S=2 sh "$B/run.sh"
check "run/camguard: parkaid started once -> camera library stays" '! grep -q "camera library off" /tmp/nachmi-boot/run.log && [ ! -e "$B/cam-off-auto" ]'
check "run/quit: a fresh CarPlay daemon first" '[ "$(sed -n 1p /tmp/stub-starts)" = "restart oip-pi-dipo.service" ]'
check "run/quit: then SurfaceManager, then the core" '[ "$(sed -n 2p /tmp/stub-starts)" = ovip-sys-hmi-uifwksurfacemanager.service ] && sed -n 3p /tmp/stub-starts | grep -q "^ovip-sys-hmi-uifwkmasterprocess.service ovip-sys-hmi-uifwkappprocess.service ovip-sys-hmi-systemapp.service$"'
check "run/quit: then the other wanted units, Android Auto daemon included, software update not" 'sed -n 4p /tmp/stub-starts | grep -q "ovip-sys-radio-app.service" && sed -n 4p /tmp/stub-starts | grep -q "oip-pi-androidauto.service" && ! sed -n 4p /tmp/stub-starts | grep -q swlapplication'
check "run/quit: then the staged boot" '[ "$(sed -n 5p /tmp/stub-starts)" = ovip-sys-start-unfocussed-staged.service ]'
check "run/quit: frame rate reset" 'grep -q "nachmi end" /tmp/stub-framerate'
check "run/quit: logs kept in logs/run-1" 'grep -q "Restore factory HMI" $N/logs/run-1/run.log && [ -f $N/logs/run-1/hmi-1.out ]'

# --- runner: crashes every time -> 3 tries, then restore; the count stays up
fresh; gate; export FAKE_HMI=crash; run; echo "--- run.log (crash)"; cat /tmp/nachmi-boot/run.log
check "run/crash: started 3 times" '[ -f /tmp/nachmi-boot/hmi-3.out ] && [ ! -f /tmp/nachmi-boot/hmi-4.out ]'
check "run/crash: then restore" 'grep -q "crashed 3 times" /tmp/nachmi-boot/run.log && [ "$(sed -n 2p /tmp/stub-starts)" = ovip-sys-hmi-uifwksurfacemanager.service ]'
check "run/crash: bad-boot count stays 1" '[ "$(cat $B/bad-boots)" = 1 ]'
check "run/crash: no runup-complete file (the vendor HMI writes it after the restore)" '[ ! -e /tmp/uifwk.internalapp.runup_complete ]'

# --- runner: no window -> stopped after NACHMI_FIRST_FRAME_S, counts as a crash
fresh; gate; export FAKE_HMI=hang; run; echo "--- run.log (hang)"; cat /tmp/nachmi-boot/run.log
check "run/hang: stopped for no window, 3 times, then restore" '[ "$(grep -c "no window within 4 s: stopping" /tmp/nachmi-boot/run.log)" = 3 ] && grep -q "restoring the vendor HMI" /tmp/nachmi-boot/run.log'

# --- runner: window, then frozen (heartbeat stops) -> stopped after NACHMI_HANG_S, counts as a crash
fresh; gate; export FAKE_HMI=freeze NACHMI_HANG_S=3; run; unset NACHMI_HANG_S; echo "--- run.log (freeze)"; cat /tmp/nachmi-boot/run.log
check "run/freeze: HMI gets NACHMI_HEARTBEAT" 'grep -q "NACHMI_HEARTBEAT=/tmp/nachmi-boot/heartbeat" /tmp/nachmi-boot/hmi-1.out'
check "run/freeze: stopped as frozen, 3 times, then restore" '[ "$(grep -c "frozen: no heartbeat for 3 s: stopping" /tmp/nachmi-boot/run.log)" = 3 ] && grep -q "restoring the vendor HMI: crashed 3 times" /tmp/nachmi-boot/run.log'

# --- runner: a log over 4 MB is cut (first 256 KB + last 3 MB) while our HMI keeps writing to it
fresh; gate; export FAKE_HMI=chatty NACHMI_CAP_EVERY=2; NACHMI_FIRST_FRAME_S=10 NACHMI_STABLE_S=60 sh "$B/run.sh" & P=$!
sleep 12; kill -TERM $P; killall nachmi-hmi; wait $P; unset NACHMI_CAP_EVERY
O=/tmp/nachmi-boot/hmi-1.out
check "run/cap: HMI output cut below 4 MB" '[ "$(ls -l $O | awk "{print \$5}")" -lt 4194304 ] && grep -q "log cut: kept the first 256 KB" $O'
echo "--- end of the cut log"; tail -3 $O
check "run/cap: the HMI keeps writing after the cut, no hole (no NUL bytes)" 'sed -n "/log cut/,\$p" $O | grep -q "still writing" && [ "$(tr -cd "\000" <$O | wc -c)" = 0 ]'

# --- runner: with the eMMC the output is saved whole (the copy in RAM is cut), and the logs stay under their limit
fresh; gate; mkdir -p /mnt/e && mount -t tmpfs tmpfs /mnt/e; EL=/mnt/e/nachmi/logs
mkdir -p $N/logs/run-7; echo old >$N/logs/run-7/run.log  # a run from before the eMMC
mkdir -p $EL/run-1 $EL/run-2; echo 2 >$EL/run-seq; echo "1000 60" >$EL/run-1/drive; echo "2000 60" >$EL/run-2/drive
head -c 3000000 /dev/zero >$EL/run-1/hmi-1.out; echo small >$EL/run-2/hmi-1.out
export FAKE_HMI=chatty NACHMI_CAP_EVERY=2 NACHMI_EMMC=/mnt/e NACHMI_LOGS_MAX_KB=6000; NACHMI_FIRST_FRAME_S=10 NACHMI_STABLE_S=60 sh "$B/run.sh" & P=$!
sleep 12; kill -TERM $P; killall nachmi-hmi; wait $P; unset NACHMI_CAP_EVERY NACHMI_EMMC NACHMI_LOGS_MAX_KB
S=$EL/run-3/hmi-1.out
echo "--- eMMC: $(ls -l $EL/run-3 | tr "\n" " ")"
echo "--- saved: $(grep -c "^still writing" $S) lines, $(grep "^still writing" $S | sort -u | wc -l) different; its end:"; tail -n 4 $S | cut -c1-80; echo "--- in RAM, the end:"; tail -n 4 /tmp/nachmi-boot/hmi-1.out | cut -c1-80
check "run/whole: the saved output is whole (over 5 MB, no cut), the one in RAM is cut" '[ "$(ls -l $S | awk "{print \$5}")" -gt 5000000 ] && ! grep -q "log cut" $S && grep -q "log cut" /tmp/nachmi-boot/hmi-1.out'
check "run/whole: every line once, in order, to the end" '[ "$(grep -c "^still writing" $S)" = "$(grep "^still writing" $S | sort -u | wc -l)" ] && [ "$(grep "^still writing" $S | tail -n 1)" = "$(grep "^still writing" /tmp/nachmi-boot/hmi-1.out | tail -n 1)" ] && [ "$(tail -n 1 $S)" = "$(tail -n 1 /tmp/nachmi-boot/hmi-1.out)" ] && grep -q "stopped (power-off)" $EL/run-3/run.log'
check "run/whole: over the size limit the oldest drive goes, a newer one and this boot stay" '[ ! -d $EL/run-1 ] && [ -d $EL/run-2 ] && [ -d $EL/run-3 ]'
check "run/whole: no run on /Data: none written, the old one removed; the gate log stays" '[ -z "$(ls -d $N/logs/run-[0-9]* 2>/dev/null)" ] && [ -f $N/logs/gate.log ]'
umount /mnt/e

# --- runner: nachmi-off.cmd ran before our HMI started (glovebox stick in at boot) -> restore anyway
fresh; gate; echo nachmi-off.cmd >/run/nachmi/restore-request; export FAKE_HMI=stay; run
check "run/early-off: restore although the request came before our HMI" 'grep -q "restore requested: stopping it" /tmp/nachmi-boot/run.log && grep -q "requested from the stick (nachmi-off.cmd)" /tmp/nachmi-boot/run.log && [ ! -e /run/nachmi/takeover ]'

# --- runner: power-off while it runs -> no restore
fresh; gate; printf '#!/bin/sh\necho "fake-dbuslog $*"\nwhile :; do sleep 1; done\n' >"$N/current/dbuslog"
export FAKE_HMI=stay; NACHMI_FIRST_FRAME_S=4 NACHMI_STABLE_S=2 sh "$B/run.sh" & P=$!
sleep 6; kill -TERM $P; killall nachmi-hmi; wait $P  # killall: the stub (test/stubs), only this chroot's HMI
check "run/power-off: the CarPlay bus log ran with its two rules, was saved, and is stopped" 'grep -q "fake-dbuslog eavesdrop=true,sender=.com.contiautomotive.cedc. eavesdrop=true,destination=.com.contiautomotive.cedc." $N/logs/run-1/cp-bus.log && ! ps | grep -q "[n]achmi-boot/dbuslog"'
check "run/power-off: bad-boot count back to 0 before it" '[ "$(cat $B/bad-boots)" = 0 ]'
check "run/power-off: nothing restored" '[ ! -s /tmp/stub-starts ] && grep -q "stopped (power-off)" /tmp/nachmi-boot/run.log'
check "run/power-off: logs kept" 'grep -q "stopped (power-off)" $N/logs/run-1/run.log'
check "run.sh: 20 drives kept unless told otherwise" 'grep -q "^DRIVES=..NACHMI_LOGS_DRIVES:-20.$" $B/run.sh'

# --- runner: power cut (no SIGTERM: run.sh killed outright) -> the logs saved while it ran are on flash
fresh; gate; mkdir -p $N/logs; for k in 1 2 3 4 5 6 7 8 9 10 11; do mkdir $N/logs/run-$k; done; echo 11 >$N/logs/run-seq
for k in 1 2 3 4 5 6 7; do : >$N/logs/run-$k/drive; done  # older boots with the car on (an empty file: the mark of before 2026-11-13)
export FAKE_HMI=stay; NACHMI_LOGS_DRIVES=5 NACHMI_CAP_EVERY=2 NACHMI_FIRST_FRAME_S=4 NACHMI_STABLE_S=2 sh "$B/run.sh" & P=$!
sleep 6; kill -9 $P; killall nachmi-hmi; wait $P 2>/dev/null
check "run/power-cut: run log and HMI output saved while it ran" 'grep -q "first frame after" $N/logs/run-12/run.log && [ -s $N/logs/run-12/hmi-1.out ] && [ ! -e $N/logs/run-12/.run.log ]'
echo "--- kept: $(ls $N/logs | tr "\n" " "), drive: $(cat $N/logs/run-12/drive)"
check "run/power-cut: this boot is a drive, with its start and length" 'read t0 len <$N/logs/run-12/drive && [ "$t0" -gt 1000000 ] && [ "$len" -ge 0 ] && [ "$len" -lt 10 ]'
check "run/power-cut: the last 5 drives kept with NACHMI_LOGS_DRIVES=5 (this one and 4 older)" '[ -d $N/logs/run-4 ] && [ ! -d $N/logs/run-3 ] && [ ! -d $N/logs/run-1 ]'
check "run/power-cut: the boots without a drive are gone" '[ ! -d $N/logs/run-11 ] && [ ! -d $N/logs/run-8 ] && [ ! -d $N/logs/run-13 ] && [ "$(ls -d $N/logs/run-[0-9]* | wc -l)" = 5 ]'
# --- runner: nachmi-aa ends -> started again, NACHMI_AA_RESTARTS times; the restore stops the loop
fresh; mkdir -p "$N/current/aa"; cp "$M/nachmi-boot/fake-aa.sh" "$N/current/aa/nachmi-aa"; gate
export FAKE_HMI=quit FAKE_AA=exit NACHMI_AA_RESTARTS=2; run; unset NACHMI_AA_RESTARTS; echo "--- run.log (aa exits)"; cat /tmp/nachmi-boot/run.log
check "run/aa-exit: nachmi-aa started 3 times (2 restarts), then no more" '[ "$(grep -c "fake-aa exit" /tmp/nachmi-boot/aa.log)" = 3 ] && grep -q "restart 2 of 2" /tmp/nachmi-boot/run.log && grep -q "no restart left" /tmp/nachmi-boot/run.log'
check "run/aa-exit: stuck exit on for the first two, off for the last" '[ "$(grep "fake-aa exit" /tmp/nachmi-boot/aa.log | cut -d= -f2 | tr -d "\n")" = 110 ]'
check "run/aa-exit: restore as usual" 'grep -q "restoring the vendor HMI" /tmp/nachmi-boot/run.log && [ ! -e /run/nachmi/takeover ]'

# --- runner: power-off with nachmi-aa running -> it and its restart loop are gone, no restart
fresh; mkdir -p "$N/current/aa"; cp "$M/nachmi-boot/fake-aa.sh" "$N/current/aa/nachmi-aa"; gate
export FAKE_HMI=stay FAKE_AA=stay; NACHMI_FIRST_FRAME_S=4 NACHMI_STABLE_S=2 sh "$B/run.sh" & P=$!
sleep 6; AAPID=$(cat /tmp/nachmi-boot/aa.pid); kill -TERM $P; killall nachmi-hmi; wait $P; sleep 3
check "run/aa-power-off: nachmi-aa stopped, not started again" '! kill -0 $AAPID 2>/dev/null && [ "$(grep -c "fake-aa stay" /tmp/nachmi-boot/aa.log)" = 1 ] && ! grep -q "nachmi-aa ended" /tmp/nachmi-boot/run.log'
check "run/aa-power-off: power-off as usual" 'grep -q "stopped (power-off)" /tmp/nachmi-boot/run.log && [ ! -s /tmp/stub-starts ]'
unset FAKE_AA
echo "=== sequence done"
