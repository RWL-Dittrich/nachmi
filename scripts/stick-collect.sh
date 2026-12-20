#!/bin/bash
# Archive everything the unit scripts left on the USB stick into the project, verify it, then clear the stick.
#
# usage: scripts/stick-collect.sh NAME        -> work/stick-archive/<YYYY-MM-DD>-NAME/
#
# Stays on the stick: pending scripts (*.cmd, not yet run), switched-off ones (*.disabled), "System Volume Information",
# and $KEEP (nachmi/).
# Everything else (logs, *.done, output folders, input files) is copied, checked by MD5, and only then deleted.
# A file whose exact content (MD5) is already in work/stick-archive/ or scripts/ is not copied again.
# The stick (Windows drive $DRIVE) is mounted at /mnt/f via drvfs for the run and unmounted at the end.
set -euo pipefail
NAME=${1:?usage: stick-collect.sh NAME}
DRIVE=${DRIVE:-F:}
MNT=/mnt/f
# Extra files to leave on the stick: nachmi/ is our HMI's install (stick-push.sh updates it in place).
KEEP=(nachmi)
ROOT=$(cd "$(dirname "$0")/.." && pwd)
DEST=~/nachmi/work/stick-archive/$(date +%F)-$NAME

mountpoint -q $MNT || sudo mount -t drvfs "$DRIVE" $MNT -o uid=$(id -u),gid=$(id -g)
trap 'sync; sudo umount $MNT 2>/dev/null || true' EXIT
# nachmi-boot/ is the input of a pending nachmi-install.cmd / bootcap-install.cmd (bootstart/stick-push.sh): keep it
# while one waits on the stick (2026-11-05: deleted here, so the install aborted "gate.sh missing")
ls "$MNT"/*-install.cmd >/dev/null 2>&1 && KEEP+=(nachmi-boot)

# content index of what the project already holds
declare -A HAVE
while read -r sum _; do HAVE[$sum]=1; done < <(find ~/nachmi/work/stick-archive "$ROOT/scripts" -type f -print0 | xargs -0 md5sum)

copied=0 known=0
for item in "$MNT"/* "$MNT"/.[!.]*; do
    [ -e "$item" ] || continue
    base=$(basename "$item")
    case "$base" in "System Volume Information"|*.cmd|*.disabled) continue ;; esac  # .disabled: a script the owner switched off
    for k in "${KEEP[@]}"; do [ "${base,,}" = "$k" ] && continue 2; done  # ,, : FAT ignores case
    while IFS= read -r -d '' f; do
        rel=${f#"$MNT"/}
        sum=$(md5sum "$f" | cut -d' ' -f1)
        if [ -n "${HAVE[$sum]:-}" ]; then known=$((known + 1)); continue; fi
        mkdir -p "$DEST/$(dirname "$rel")"
        cp -p "$f" "$DEST/$rel"
        [ "$(md5sum "$DEST/$rel" | cut -d' ' -f1)" = "$sum" ] || { echo "VERIFY FAILED: $rel (nothing deleted)"; exit 1; }
        HAVE[$sum]=1; copied=$((copied + 1))
    done < <(find "$item" -type f -print0)
    rm -rf "$item"
    echo "cleared $base"
done
echo "archived $copied new file(s) to ${DEST#$ROOT/}, $known already in the project"
echo "left on the stick:"; ls -la "$MNT"
