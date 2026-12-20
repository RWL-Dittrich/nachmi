#!/bin/bash
# Installs our HMI as the boot-time HMI over SSH, for a unit with SSH access as root: the same nachmi-install.cmd
# the stick runs (bootstart/README.md phase 3), on the same layout, sent as a tar stream (the firmware has BusyBox
# tar but no scp or sftp). Builds first (incremental). Settings files already on the unit (conf/) are kept unless
# SETTINGS names a folder with others. Takes effect at the next boot; the drive that is on now is not changed.
# In an unpacked release (scripts/release-pack.sh: this script next to nachmi-install.cmd) it sends that release and
# builds nothing.
#
# usage: scripts/ssh-install.sh USER@HOST [SSH OPTIONS...]     e.g. scripts/ssh-install.sh root@192.168.1.10
#   AUTOSTART=on   our HMI from the next boot (default off: installed, inactive; turn on with AUTOSTART=on later)
#   AA=on          also our own Android Auto (tools-src/nachmi-aa, built first): the vendor daemon stays off
#   SETTINGS=DIR   settings files (writes, touch, media, ...) as on the stick's nachmi/, in place of the unit's
#   STAGE=DIR      only put the layout in DIR, send nothing (checks)
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
HOST=${1:-}
[ -n "$HOST" ] || [ -n "${STAGE:-}" ] || { sed -n '7,11p' "$0" | cut -c3-; exit 1; }
shift || true
AUTO=${AUTOSTART:-off}; case "$AUTO" in on|off) ;; *) echo "AUTOSTART must be on or off"; exit 1 ;; esac
source "$ROOT/env.sh" >/dev/null 2>&1 || true

T=${STAGE:-$(mktemp -d)}
[ -n "${STAGE:-}" ] || trap 'rm -rf "$T"' EXIT
HERE=$(cd "$(dirname "$0")" && pwd)
if [ -f "$HERE/nachmi-install.cmd" ]; then  # an unpacked release: its layout as it is
    cp -r "$HERE/." "$T/"; rm -rf "$T/ssh-install.sh" "$T/INSTALL.txt" "$T/extras"
    if [ "${AA:-off}" = on ]; then  # the release keeps nachmi-aa aside, so a stick copy does not turn it on
        [ -f "$HERE/extras/aa/nachmi-aa" ] || { echo "this release has no nachmi-aa (AA=on)"; exit 1; }
        cp -r "$HERE/extras/aa" "$T/nachmi/aa"
    fi
else
    (cd "$ROOT/newhmi" && ./build.sh >/dev/null 2>&1) || { echo "HMI build failed: sh newhmi/build.sh"; exit 1; }
    [ "${AA:-off}" != on ] || sh "$ROOT/tools-src/nachmi-aa/build.sh" >/dev/null 2>&1 || { echo "nachmi-aa build failed"; exit 1; }
    # the stick's layout (bootstart/stick-push.sh nachmi-install)
    mkdir -p "$T/nachmi/hmi" "$T/nachmi-boot"
    cp -r "$ROOT/newhmi/build/." "$T/nachmi/hmi/"
    if [ "${AA:-off}" = on ]; then
        mkdir -p "$T/nachmi/aa"; cp "$ROOT/tools-src/nachmi-aa/build/nachmi-aa" "$T/nachmi/aa/"
        [ ! -f ~/nachmi/work/ev-model.bin ] || cp ~/nachmi/work/ev-model.bin "$T/nachmi/aa/"  # scripts/fetch-ev-model.sh
    fi
    B=$ROOT/bootstart
    sh "$ROOT/tools-src/nachmi-cam/build.sh" >/dev/null 2>&1 || { echo "camera library build failed"; exit 1; }
    cp "$B/gate.sh" "$B/run.sh" "$B/vendor-units.sh" "$B/unit/nachmi-gate.service" "$B/unit/nachmi.service" \
       "$B/unit/dropin-vendor.conf" "$B/unit/dropin-aa.conf" "$B/unit/dropin-parkaid.conf" \
       "$ROOT/tools-src/nachmi-cam/build/nachmi-cam.so" "$T/nachmi-boot/"
    cp "$B/nachmi-install.cmd" "$T/"
fi
echo "$AUTO" >"$T/nachmi-boot/autostart"
[ -z "${SETTINGS:-}" ] || cp "$SETTINGS"/* "$T/nachmi/"
[ -z "${STAGE:-}" ] || { echo "layout in $T"; exit 0; }

echo "sending $(du -sh "$T" | cut -f1) to $HOST, autostart $AUTO, own Android Auto ${AA:-off}"
# On the unit: unpack in RAM, keep the settings there (install replaces conf/ with the stick's), install, show the log.
tar -C "$T" -cf - . | ssh "$@" "$HOST" 'S=/tmp/nachmi-ssh; N=/Data/mnt-wt/nachmi
rm -rf $S && mkdir -p $S && tar -xf - -C $S || { echo "unpack in /tmp failed"; exit 1; }
if [ "'"${SETTINGS:-}"'" = "" ] && [ -d $N/conf ]; then cp $N/conf/* $S/nachmi/ 2>/dev/null; fi
sh $S/nachmi-install.cmd $S; rc=$?
cat $S/NACHMI-INSTALL.log; rm -rf $S; exit $rc'
