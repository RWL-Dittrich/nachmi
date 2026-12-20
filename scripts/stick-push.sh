#!/bin/bash
# Puts the current HMI on the USB stick, fast: builds (incremental), archives the last car run's logs
# (stick-collect.sh, which leaves nachmi/ on the stick), then copies only what changed. Checks (test/*-check.sh) are
# not run here; run the ones that cover the change, next to this.
#
# usage: scripts/stick-push.sh [NAME]     NAME names the log archive (default "push"); DRIVE=D: for the second stick
# Updates on the stick: nachmi/hmi/ (newhmi/build), nachmi/aa/nachmi-aa (tools-src/nachmi-aa/build) when the stick
# has it (with work/ev-model.bin from scripts/fetch-ev-model.sh), nachmi.persistent.cmd (scripts/unit/nachmi.cmd). Leaves alone: nachmi/media, writes, keep-running.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
DRIVE=${DRIVE:-F:}
MNT=/mnt/f
source "$ROOT/env.sh" >/dev/null 2>&1 || true

LOG=$(mktemp)
(cd "$ROOT/newhmi" && ./build.sh >"$LOG.hmi" 2>&1) & HB=$!
sh "$ROOT/tools-src/nachmi-aa/build.sh" >"$LOG.aa" 2>&1 & AB=$!
wait $HB || { tail -20 "$LOG.hmi"; echo "HMI build failed"; exit 1; }
wait $AB || { tail -20 "$LOG.aa"; echo "nachmi-aa build failed"; exit 1; }
rm -f "$LOG" "$LOG.hmi" "$LOG.aa"

DRIVE=$DRIVE "$ROOT/scripts/stick-collect.sh" "${1:-push}" | grep -E '^(archived|cleared|VERIFY)' || true

mountpoint -q $MNT || sudo mount -t drvfs "$DRIVE" $MNT -o uid=$(id -u),gid=$(id -g)
trap 'sync; sudo umount $MNT 2>/dev/null || true' EXIT
# --checksum: compare by content (FAT32 times are unreliable); rsync checks every copied file by its checksum
copy() { rsync -r --checksum --delete --out-format='  %n' "$@"; }
mkdir -p $MNT/nachmi/hmi
echo "copied:"
copy "$ROOT/newhmi/build/" $MNT/nachmi/hmi/
[ -f $MNT/nachmi/aa/nachmi-aa ] && copy "$ROOT/tools-src/nachmi-aa/build/nachmi-aa" $MNT/nachmi/aa/nachmi-aa
rm -f $MNT/nachmi/aa/vpudec $MNT/nachmi/aa/sample.h264  # VPU test of 2026-10-31, done (notes/openauto.md)
rm -f $MNT/nachmi/aa/ev-model-*.bin  # test variants of 2026-11-01 (notes/projection-vehicle-data.md §13)
[ -f $MNT/nachmi/aa/nachmi-aa ] && [ -f ~/nachmi/work/ev-model.bin ] && copy ~/nachmi/work/ev-model.bin $MNT/nachmi/aa/ev-model.bin
copy "$ROOT/scripts/unit/nachmi.cmd" $MNT/nachmi.persistent.cmd
echo "on the stick: $(cd $MNT/nachmi && ls | tr '\n' ' ')"
