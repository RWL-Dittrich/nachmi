#!/bin/bash
# Dry-run a unit .cmd script in a qemu-user chroot of the firmware (ADR-0006).
#
# usage: scripts/unit-dryrun.sh SCRIPT.cmd [STUBDIR] [-- HOST-COMMAND...]
#   STUBDIR        executables copied over /usr/bin in the chroot (e.g. fake systemctl, dbus-send). A stub should
#                  fail loudly on any call it does not expect, so a script that writes shows up as an error.
#   HOST-COMMAND   optional stand-in process started on the host first, e.g.
#                  -- bash -c 'exec -a ClimateApplication sleep 120'
#                  It sees the chroot's root as "$T/root" (exported), e.g. to create a socket in it.
#   DRYRUN_STICK   env: directory whose contents are copied onto the fake stick first (files the script needs).
# The firmware tree is never modified: overlayfs + private mount namespace, all under a temp dir.
# The fake stick is printed at the end; the script's log is on it. Needs sudo and binfmt qemu-arm.
# Limits: BusyBox dd only takes block numbers < 2^32, so /proc/<pid>/mem reads of host (64-bit) mappings fail;
# on the 32-bit unit that cannot happen. /sys is mounted read-only, so blink/backlight writes just error.
set -e
SCRIPT=$(readlink -f "$1"); shift
STUBS=""; [ $# -gt 0 ] && [ "$1" != -- ] && { STUBS=$(readlink -f "$1"); shift; }
[ "${1:-}" = -- ] && shift
. ~/nachmi/env.sh >/dev/null
W=$(mktemp -d); mkdir -p "$W/stick"
[ -n "${DRYRUN_STICK:-}" ] && cp -r "$DRYRUN_STICK"/. "$W/stick/"
NAME=$(basename "$SCRIPT" .cmd)
sudo unshare -m --propagation private bash -s "$W" "$NACHMI_ROOTFS" "$SCRIPT" "$NAME" "$STUBS" "$@" <<'EOF'
W=$1 R=$2 SCRIPT=$3 NAME=$4 STUBS=$5; shift 5
export T=$W/ovl; mkdir -p $T/upper $T/work $T/root
mount -t overlay overlay -o lowerdir=$R,upperdir=$T/upper,workdir=$T/work $T/root
[ -n "$STUBS" ] && cp --remove-destination "$STUBS"/* $T/root/usr/bin/   # replace a busybox link, never write through it
mkdir -p $T/root/media/STICK; mount --bind $W/stick $T/root/media/STICK
cp "$SCRIPT" $T/root/media/STICK/$NAME.done       # the loader renames .cmd -> .done before running it
mount -t proc proc $T/root/proc; mount -t sysfs -o ro sysfs $T/root/sys
[ $# -gt 0 ] && { "$@" & HP=$!; sleep 0.5; }
chroot $T/root /bin/sh /media/STICK/$NAME.done /media/STICK; echo "script rc=$?"
[ -n "$HP" ] && kill $HP 2>/dev/null
exit 0
EOF
echo "fake stick: $W/stick"; ls "$W/stick"
echo "clean up when done: sudo rm -rf $W"
