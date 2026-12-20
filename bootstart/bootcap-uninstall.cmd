#!/bin/sh
# bootcap-uninstall.cmd - removes the boot capture (bootstart/README.md): the unit file and its link from the rootfs
# (remounted rw only for that, then ro again) and /Data/mnt-wt/nachmi/boot/.
# Keeps /Data/mnt-wt/nachmi/logs/ (run bootcap-collect.cmd for them) and everything else in /Data/mnt-wt/nachmi/
# (the SSH host keys in ssh/).
# Writes on the stick: BOOTCAP-UNINSTALL.log
M="$1"
mount -o remount,rw "$M" 2>/dev/null
exec >"$M/BOOTCAP-UNINSTALL.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== bootcap-uninstall $(date) ==="
U=nachmi-bootcap.service
E=/etc/systemd/system
WANTS=$E/oip-cpi-mandatory.target.wants

if [ -e "$E/$U" ] || [ -L "$WANTS/$U" ]; then
    echo "--- remount rootfs rw"
    if mount -o remount,rw /; then
        rm -f "$WANTS/$U" "$E/$U"
        sync
        echo "--- remount rootfs ro"
        mount -o remount,ro /
    else
        echo "remount rw failed, unit left in place"
    fi
    awk '$2 == "/" && $1 != "rootfs"' /proc/mounts | tail -1
else
    echo "unit not installed, rootfs untouched"
fi
rm -rf /Data/mnt-wt/nachmi/boot
ls -la "$E/$U" "$WANTS/$U" /Data/mnt-wt/nachmi 2>&1
echo "=== done $(date) ==="
sync
