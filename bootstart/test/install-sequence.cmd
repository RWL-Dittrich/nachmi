#!/bin/sh
# Dry-run sequence for phase 3 (bootstart/test/dryrun.sh, never on the car): install, reinstall, gate on the installed
# result, nachmi.cmd's refusal, nachmi-off.cmd while our (fake) HMI runs, nachmi-on, rollback, logs, uninstall, in the
# firmware chroot. /Data/mnt-wt, /tmp, /run are separate tmpfs as on the car. Result lines: PASS/FAIL in INSTSEQ.log.
M="$1"
exec >"$M/INSTSEQ.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
mkdir -p /Data/mnt-wt && mount -t tmpfs tmpfs /Data/mnt-wt && mount -t tmpfs tmpfs /tmp && mount -t tmpfs tmpfs /run \
    && mount -t devtmpfs devtmpfs /dev || echo "FAIL test setup (mounts)"
N=/Data/mnt-wt/nachmi
E=/etc/systemd/system
check() { if eval "$2"; then echo "PASS $1"; else echo "FAIL $1"; fi; }
ro() { awk '$2 == "/" && $1 != "rootfs"' /proc/mounts | tail -1 | awk '$4 ~ /^ro(,|$)/ {ok=1} END {exit !ok}'; }
mkdir -p $N/ssh && echo key >$N/ssh/host_key   # the owner's SSH keys: must survive everything

# --- install
sh "$M/nachmi-install.cmd" "$M"
check "install finished" 'grep -q "=== done" "$M/NACHMI-INSTALL.log"'
check "units written" 'cmp -s "$M/nachmi-boot/nachmi-gate.service" $E/nachmi-gate.service && cmp -s "$M/nachmi-boot/nachmi.service" $E/nachmi.service'
check "gate linked into oip-cpi-mandatory, HMI into focussed" '[ "$(readlink $E/oip-cpi-mandatory.target.wants/nachmi-gate.service)" = $E/nachmi-gate.service ] && [ "$(readlink $E/focussed.target.wants/nachmi.service)" = $E/nachmi.service ]'
check "37 vendor drop-ins + the Android Auto one + parkaid's" '[ "$(ls $E/*.d/nachmi.conf | wc -l)" = 39 ] && [ "$(wc -l <$N/boot/dropins)" = 37 ]'
check "camera library: drop-in on parkaid, the library next to it, readable by all (ADR-0021)" 'cmp -s "$M/nachmi-boot/dropin-parkaid.conf" $E/ovip-parking-aid.service.d/nachmi.conf && cmp -s "$M/nachmi-boot/nachmi-cam.so" $E/ovip-parking-aid.service.d/nachmi-cam.so && ls -l $E/ovip-parking-aid.service.d/nachmi-cam.so | grep -q "^-rw-r--r--" && grep -qxF "Environment=LD_PRELOAD=$E/ovip-parking-aid.service.d/nachmi-cam.so" $E/ovip-parking-aid.service.d/nachmi.conf'
check "drop-in on the master and SurfaceManager, aa one on the daemon" 'cmp -s "$M/nachmi-boot/dropin-vendor.conf" $E/ovip-sys-hmi-uifwkmasterprocess.service.d/nachmi.conf && cmp -s "$M/nachmi-boot/dropin-vendor.conf" $E/ovip-sys-hmi-uifwksurfacemanager.service.d/nachmi.conf && cmp -s "$M/nachmi-boot/dropin-aa.conf" $E/oip-pi-androidauto.service.d/nachmi.conf'
check "vendor drop-ins next to the vendor own ones (restrict.conf kept)" '[ -f $E/ovip-sys-hmi-uifwkmasterprocess.service.d/nachmi.conf ] && ls $E/bluetooth.service.d/ | grep -q restrict.conf'
check "rootfs read-only after install" ro
check "current/ matches MD5SUMS, includes qml" '(cd $N/current && md5sum -c -s MD5SUMS) && grep -q "qml/main.qml" $N/current/MD5SUMS'
check "settings copied (writes, media)" '[ "$(cat $N/conf/writes)" = 262 ] && [ -f $N/conf/media ] && [ ! -f $N/conf/keep-running ]'
check "autostart on (nachmi-boot/autostart)" '[ -f $N/autostart ]'
check "bad-boot count 0" '[ "$(cat $N/boot/bad-boots)" = 0 ]'

# --- reinstall: nothing on the rootfs, previous/ kept
echo changed >>"$M/nachmi/hmi/qml/main.qml"
sh "$M/nachmi-install.cmd" "$M"
check "reinstall leaves the rootfs alone" 'grep -q "already installed, untouched" "$M/NACHMI-INSTALL.log"'
check "reinstall: previous/ is the first install" '[ -d $N/previous ] && ! grep -q changed $N/previous/qml/main.qml && grep -q changed $N/current/qml/main.qml'

# --- the gate on what was installed
sh $N/boot/gate.sh
check "gate takes over with the installed HMI" '[ -e /run/nachmi/takeover ]'

# --- nachmi.cmd refuses while our HMI runs from the boot start
sh "$M/nachmi.cmd" "$M"
check "nachmi.cmd refuses (boot start running)" 'grep -q "our HMI runs from the boot start" "$M"/NACHMI-logs/*/NACHMI.log'

# --- nachmi-off.cmd while our (fake) HMI runs: autostart off and the vendor HMI at once
export FAKE_HMI=stay
NACHMI_FIRST_FRAME_S=10 NACHMI_STABLE_S=60 sh $N/boot/run.sh & P=$!
sleep 4
sh "$M/nachmi-off.cmd" "$M"
wait $P
check "off: autostart removed" '[ ! -f $N/autostart ]'
check "off: vendor HMI restored at once" 'grep -q "vendor HMI: restored" "$M/NACHMI-OFF.log" && [ ! -e /run/nachmi/takeover ] && [ "$(sed -n 2p /tmp/stub-starts)" = ovip-sys-hmi-uifwksurfacemanager.service ]'
check "off: the restore names the stick" 'grep -q "requested from the stick (nachmi-off.cmd)" /tmp/nachmi-boot/run.log'
sh $N/boot/gate.sh
check "off: the next boot is the vendor's" '[ ! -e /run/nachmi/takeover ] && tail -1 /run/nachmi/gate.log | grep -q "autostart off"'

# --- on, rollback, logs
echo 2 >$N/boot/bad-boots
sh "$M/nachmi-on.cmd" "$M"
check "on: autostart back, count 0" '[ -f $N/autostart ] && [ "$(cat $N/boot/bad-boots)" = 0 ]'
sh "$M/nachmi-rollback.cmd" "$M"
check "rollback: the first install is current again" '! grep -q changed $N/current/qml/main.qml && grep -q changed $N/previous/qml/main.qml && (cd $N/current && md5sum -c -s MD5SUMS)'
mkdir -p $N/logs/run-90 $N/logs/run-91; echo old >$N/logs/run-90/hmi-1.out; echo "1000 60" >$N/logs/run-90/drive; echo now >$N/logs/run-91/run.log
echo 91 >$N/logs/run-seq; mkdir -p "$M/NACHMI-BOOT"; echo earlier >"$M/NACHMI-BOOT/state.txt"
mkdir -p $N/logs/boot-3 $N/sweep; echo cap >$N/logs/boot-3/dbus.log; echo sw >$N/sweep/sweep-1.log
export NACHMI_LOADER_LOG=/tmp/loader.log; echo ran >$NACHMI_LOADER_LOG  # the chroot's /var cannot be written
touch /run/nachmi/takeover  # our HMI runs: run-91 is the boot being written
echo "--- runs on the unit before: $(ls $N/logs | tr "\n" " ")"
sh "$M/nachmi-logs.cmd" "$M"
echo "--- runs on the unit after: $(ls $N/logs | tr "\n" " ")"
check "logs: an earlier grab on the stick is kept as NACHMI-BOOT-1" 'grep -q earlier "$M/NACHMI-BOOT-1/state.txt"'
check "logs: the runs are cleared from the unit once on the stick, the newest and gate.log stay" '[ -z "$(ls -d $N/logs/run-[0-9]* | grep -v run-91)" ] && [ -d $N/logs/run-91 ] && [ -f $N/logs/gate.log ] && grep -q old "$M/NACHMI-BOOT/kept/run-90/hmi-1.out" && [ -f "$M/NACHMI-BOOT/kept/run-90/drive" ] && grep -q "cleared $N/logs/run-90" "$M/NACHMI-BOOT/state.txt"'
check "logs: boot captures, sweep logs and the loader log are on the stick and off the unit" '[ ! -e $N/logs/boot-3 ] && grep -q cap "$M/NACHMI-BOOT/kept/boot-3/dbus.log" && [ ! -e $N/sweep/sweep-1.log ] && grep -q sw "$M/NACHMI-BOOT/sweep/sweep-1.log" && [ ! -s $NACHMI_LOADER_LOG ] && grep -q ran "$M/NACHMI-BOOT/now/loader.log"'
rm -f /run/nachmi/takeover
check "logs: state and kept runs on the stick" 'grep -q "autostart: on" "$M/NACHMI-BOOT/state.txt" && grep -q "drop-ins: 39" "$M/NACHMI-BOOT/state.txt" && [ -f "$M/NACHMI-BOOT/kept/gate.log" ] && [ -d "$M/NACHMI-BOOT/kept/run-1" ]'
check "logs: free space and the size of logs/ in state.txt" 'grep -q "^--- free space" "$M/NACHMI-BOOT/state.txt" && grep -q "/Data/mnt-wt" "$M/NACHMI-BOOT/state.txt" && grep -qE "^logs: [0-9]+ KB" "$M/NACHMI-BOOT/state.txt"'
check "logs from the stick: no progress lines" '[ -z "$(sh "$M/nachmi-logs.cmd" "$M")" ]'
P=$(sh "$M/nachmi-logs.cmd" "$M" quiet)
check "logs from the HMI button (quiet): steps 1 to 7 on stdout, state written" '[ "$(echo $P)" = "step 1/7 step 2/7 step 3/7 step 4/7 step 5/7 step 6/7 step 7/7" ] && grep -q "=== done" "$M/NACHMI-BOOT/state.txt"'

# --- uninstall
sh "$M/nachmi-uninstall.cmd" "$M"
check "uninstall: units, links, drop-ins gone" '[ ! -e $E/nachmi-gate.service ] && [ ! -e $E/nachmi.service ] && [ ! -L $E/focussed.target.wants/nachmi.service ] && [ -z "$(ls $E/*.d/nachmi.conf 2>/dev/null)" ]'
check "uninstall: camera library gone" '[ ! -e $E/ovip-parking-aid.service.d/nachmi-cam.so ]'
check "uninstall: vendor drop-ins untouched" '[ -f $E/ovip-sys-hmi-uifwkmasterprocess.service.d/restrict.conf ] && [ -f $E/bluetooth.service.d/restrict.conf ]'
check "uninstall: rootfs read-only" ro
check "uninstall: boot/, current/, previous/, conf/, autostart gone; logs/ and ssh/ kept" '[ ! -e $N/boot ] && [ ! -e $N/current ] && [ ! -e $N/previous ] && [ ! -e $N/conf ] && [ ! -e $N/autostart ] && [ -d $N/logs ] && [ -f $N/ssh/host_key ]'
# --- the log stick with the vendor HMI and nothing of ours installed: still works, and takes the last run too
mkdir -p $N/logs/run-95; echo last >$N/logs/run-95/run.log; echo 95 >$N/logs/run-seq
sh "$M/nachmi-logs.cmd" "$M"
check "logs after uninstall (vendor HMI): finishes, journal and dmesg taken, no run left on the unit" 'grep -q "=== done" "$M/NACHMI-BOOT/state.txt" && [ -f "$M/NACHMI-BOOT/now/journal.txt" ] && [ -f "$M/NACHMI-BOOT/now/dmesg.txt" ] && [ -z "$(ls -d $N/logs/run-[0-9]* 2>/dev/null)" ] && grep -q last "$M/NACHMI-BOOT/kept/run-95/run.log"'
echo "=== sequence done"
