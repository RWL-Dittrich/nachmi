#!/bin/sh
# bootcap-install.cmd - installs the boot capture, phase 0 of the early start (bootstart/README.md, ADR-0017).
# Needs on the stick:  nachmi-boot/bootcap.sh  nachmi-boot/dbuslog  nachmi-boot/nachmi-bootcap.service
#                      (bootstart/stick-push.sh install puts them there)
# Optional:            nachmi-boot/boots - how many of the next boots to capture (default 3)
# On the unit:         /Data/mnt-wt/nachmi/boot/ (script, dbuslog, capture-left); logs later in /Data/mnt-wt/nachmi/logs/.
#                      The rootfs gets one unit file and its link in oip-cpi-mandatory.target.wants: remounted rw only
#                      for that, then ro again, and only when the unit there differs. Nothing else on the rootfs.
#                      Running it again re-arms the capture for the next boots.
# Writes on the stick: BOOTCAP-INSTALL.log
# Next:                switch the car off and on (a cold boot) and leave the stick out for 3 minutes; each such boot
#                      is captured until the count is used up. Then bootcap-collect.cmd.
M="$1"
mount -o remount,rw "$M" 2>/dev/null
exec >"$M/BOOTCAP-INSTALL.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== bootcap-install $(date) ==="

S="$M/nachmi-boot"
D=/Data/mnt-wt/nachmi/boot
U=nachmi-bootcap.service
E=/etc/systemd/system
WANTS=$E/oip-cpi-mandatory.target.wants
fail() { echo "ABORT: $*"; echo "=== failed $(date) ==="; sync; exit 1; }
# the real root mount (/proc/mounts also lists the initial "rootfs / rootfs rw")
rootline() { awk '$2 == "/" && $1 != "rootfs"' /proc/mounts | tail -1; }

for f in bootcap.sh dbuslog $U; do
    [ -f "$S/$f" ] || fail "$S/$f missing, nothing changed"
done
mkdir -p "$D" /Data/mnt-wt/nachmi/logs && touch "$D/.w" && rm -f "$D/.w" || fail "/Data/mnt-wt not writable, nothing changed"

for f in bootcap.sh dbuslog; do
    cp "$S/$f" "$D/$f" || fail "copy $f failed"
    [ "$(md5sum <"$S/$f")" = "$(md5sum <"$D/$f")" ] || fail "$f differs after copy"
done
chmod 755 "$D/dbuslog"
BOOTS=$(tr -dc 0-9 <"$S/boots" 2>/dev/null)
echo "${BOOTS:-3}" >"$D/capture-left"
echo "capture armed for the next ${BOOTS:-3} boots"

if cmp -s "$S/$U" "$E/$U" && [ "$(readlink "$WANTS/$U")" = "$E/$U" ]; then
    echo "unit already installed, rootfs untouched"
else
    echo "--- remount rootfs rw"
    mount -o remount,rw / || fail "remount rw failed, rootfs untouched"
    cp "$S/$U" "$E/$U" && ln -sf "$E/$U" "$WANTS/$U"; rc=$?
    sync
    echo "--- remount rootfs ro"
    mount -o remount,ro /
    rootline
    [ $rc = 0 ] || fail "writing the unit failed (rc=$rc)"
    cmp -s "$S/$U" "$E/$U" || fail "unit file differs after copy"
fi
rootline | awk '$4 !~ /^ro(,|$)/ {exit 1}' || echo "WARNING: rootfs is not read-only: $(rootline)"
ls -la "$E/$U" "$WANTS/$U" "$D"
echo "=== done $(date) ==="
sync
