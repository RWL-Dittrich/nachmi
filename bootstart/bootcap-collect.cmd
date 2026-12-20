#!/bin/sh
# bootcap-collect.cmd - moves the boot captures (bootcap.sh) from the unit to the stick (bootstart/README.md).
# Writes on the stick: BOOTCAP-COLLECT.log, BOOTCAP/boot-<n>/ (scripts/stick-collect.sh archives them)
# On the unit:         deletes each capture in /Data/mnt-wt/nachmi/logs/ once its copy on the stick checks out (MD5).
#                      Only reads otherwise.
M="$1"
mount -o remount,rw "$M" 2>/dev/null
exec >"$M/BOOTCAP-COLLECT.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== bootcap-collect $(date) ==="
LOGS=/Data/mnt-wt/nachmi/logs
echo "captures left: $(cat /Data/mnt-wt/nachmi/boot/capture-left 2>&1)"
echo "unit: $(ls -la /etc/systemd/system/nachmi-bootcap.service 2>&1)"
systemctl status --no-pager nachmi-bootcap.service 2>&1 | head -8
df -k /Data/mnt-wt

mkdir -p "$M/BOOTCAP"
for d in "$LOGS"/boot-*; do
    [ -d "$d" ] || continue
    b=$(basename "$d")
    rm -rf "$M/BOOTCAP/$b"; cp -r "$d" "$M/BOOTCAP/$b"
    sync
    bad=""
    for f in "$d"/*; do
        [ "$(md5sum <"$f")" = "$(md5sum <"$M/BOOTCAP/$b/$(basename "$f")" 2>/dev/null)" ] || bad="$bad $(basename "$f")"
    done
    if [ -z "$bad" ]; then
        rm -rf "$d"; echo "$b: copied, removed from the unit ($(cat "$M/BOOTCAP/$b/info.txt" | tr '\n' ' '))"
    else
        echo "$b: copy differs for$bad, kept on the unit"
    fi
done
echo "=== done $(date) ==="
sync
