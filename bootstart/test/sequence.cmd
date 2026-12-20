#!/bin/sh
# Dry-run sequence (bootstart/test/dryrun.sh, never on the car): install, capture, collect, uninstall in the
# firmware chroot, each step checked. /Data/mnt-wt and /tmp are separate tmpfs, as on the car, so the rootfs
# remount ro in the install does not hide them. Result lines: PASS/FAIL in SEQ.log on the fake stick.
M="$1"
exec >"$M/SEQ.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
# /dev too: the chroot has none, and /dev/null cannot be created once the install remounts / read-only
mkdir -p /Data/mnt-wt && mount -t tmpfs tmpfs /Data/mnt-wt && mount -t tmpfs tmpfs /tmp && mount -t devtmpfs devtmpfs /dev \
    || echo "FAIL test setup (mounts)"
B=/Data/mnt-wt/nachmi/boot
L=/Data/mnt-wt/nachmi/logs
E=/etc/systemd/system
U=nachmi-bootcap.service
check() { if eval "$2"; then echo "PASS $1"; else echo "FAIL $1"; fi; }
ro() { awk '$2 == "/" && $1 != "rootfs"' /proc/mounts | tail -1 | awk '$4 ~ /^ro(,|$)/ {ok=1} END {exit !ok}'; }

mkdir -p /Data/mnt-wt/nachmi/ssh && echo key >/Data/mnt-wt/nachmi/ssh/host_key   # the owner's SSH keys: must survive
sh "$M/bootcap-install.cmd" "$M"
check "install finished" 'grep -q "=== done" "$M/BOOTCAP-INSTALL.log"'
check "unit file written" 'cmp -s "$M/nachmi-boot/$U" "$E/$U"'
check "unit linked into oip-cpi-mandatory" '[ "$(readlink $E/oip-cpi-mandatory.target.wants/$U)" = "$E/$U" ]'
check "rootfs read-only after install" ro
check "armed from nachmi-boot/boots" '[ "$(cat $B/capture-left)" = 2 ]'
check "dbuslog executable" '[ -x $B/dbuslog ]'

sh "$M/bootcap-install.cmd" "$M"
check "second install leaves the rootfs alone" 'grep -q "rootfs untouched" "$M/BOOTCAP-INSTALL.log"'

BOOTCAP_SECS=2 sh $B/bootcap.sh
check "capture 1 kept" '[ -f $L/boot-1/info.txt ] && [ -f $L/boot-1/dbus.log.gz ] && [ -f $L/boot-1/unit-times.txt ]'
check "capture 1 has the NSM states" 'grep -q "HmiSessionState: .*int32 3" $L/boot-1/nsm.txt'
check "count down to 1" '[ "$(cat $B/capture-left)" = 1 ]'

echo 0 >$B/capture-left
BOOTCAP_SECS=2 sh $B/bootcap.sh
check "no capture when the count is 0" '[ ! -d $L/boot-2 ]'

for k in 3 4 5 6 7 8 9; do mkdir -p $L/boot-$k; done; echo 9 >$L/seq; echo 1 >$B/capture-left
BOOTCAP_SECS=2 sh $B/bootcap.sh
check "keeps the last 5 captures" '[ -d $L/boot-10 ] && [ -d $L/boot-6 ] && [ ! -d $L/boot-5 ] && [ ! -d $L/boot-1 ]'
rm -rf $L/boot-6 $L/boot-7 $L/boot-8 $L/boot-9

echo 1 >$B/capture-left
BOOTCAP_SECS=60 sh $B/bootcap.sh & P=$!
sleep 3; kill -TERM $P; wait $P
check "shutdown keeps a partial capture" 'grep -q "stopped early" $L/boot-11/info.txt'

sh "$M/bootcap-collect.cmd" "$M"
check "collect copied to the stick" '[ -f "$M/BOOTCAP/boot-10/info.txt" ] && [ -f "$M/BOOTCAP/boot-11/dbus.log.gz" ]'
check "collect removed the copies from the unit" '[ -z "$(ls -d $L/boot-* 2>/dev/null)" ]'

sh "$M/bootcap-uninstall.cmd" "$M"
check "uninstall removed the unit and link" '[ ! -e $E/$U ] && [ ! -L $E/oip-cpi-mandatory.target.wants/$U ]'
check "uninstall removed boot/" '[ ! -d $B ]'
check "uninstall kept the SSH keys and logs/" '[ -f /Data/mnt-wt/nachmi/ssh/host_key ] && [ -d $L ]'
check "rootfs read-only after uninstall" ro
echo "=== sequence done"
