#!/bin/bash
# Puts one bootstart script (bootstart/README.md) on the USB stick, MD5-checked. The action is the script's name:
#   bootcap-install | bootcap-collect | bootcap-uninstall      phase 0, boot capture (BOOTS=n: capture n boots, default 3)
#   nachmi-install     our HMI as the boot-time HMI: runs scripts/stick-push.sh first (build, archive the stick's logs,
#                      nachmi/ with the HMI and the settings files), then takes nachmi.persistent.cmd off the stick so
#                      inserting it only installs. AUTOSTART=on: our HMI from the next boot; default off (installed,
#                      inactive; nachmi-on.cmd later).
#   nachmi-on | nachmi-off | nachmi-rollback | nachmi-uninstall | nachmi-logs     need nothing else on the stick
# Mounts the stick at its own /mnt/nachmi-boot (scripts/stick-push.sh uses /mnt/f). After the car run:
# scripts/stick-collect.sh <name> as always.
# usage: bootstart/stick-push.sh ACTION      DRIVE=D: for the second stick (default F:)
set -euo pipefail
ACT=${1:-}
ACTIONS="bootcap-install bootcap-collect bootcap-uninstall nachmi-install nachmi-on nachmi-off nachmi-rollback nachmi-uninstall nachmi-logs"
case " $ACTIONS " in *" $ACT "*) ;; *) echo "usage: $0 ACTION   ($ACTIONS)"; exit 1 ;; esac
B=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$B/.." && pwd)
DRIVE=${DRIVE:-F:}
MNT=/mnt/nachmi-boot
DBUSLOG=$ROOT/tools-src/dbuslog/build/dbuslog

if [ "$ACT" = nachmi-install ]; then
    case "${AUTOSTART:-off}" in on|off) ;; *) echo "AUTOSTART must be on or off"; exit 1 ;; esac
    DRIVE=$DRIVE "$ROOT/scripts/stick-push.sh" boot-install
fi
[ "$ACT" != bootcap-install ] || [ -f "$DBUSLOG" ] || sh "$ROOT/tools-src/dbuslog/build.sh"
sudo mkdir -p $MNT
mountpoint -q $MNT || sudo mount -t drvfs "$DRIVE" $MNT -o uid="$(id -u)",gid="$(id -g)"
trap 'sync; sudo umount $MNT 2>/dev/null || true' EXIT

put() {
    cp "$1" "$2"
    [ "$(md5sum <"$1")" = "$(md5sum <"$2")" ] || { echo "VERIFY FAILED: $2"; exit 1; }
    echo "  ${2#"$MNT"/}"
}
echo "on $DRIVE:"
case "$ACT" in
bootcap-install)
    mkdir -p $MNT/nachmi-boot
    put "$B/bootcap.sh" $MNT/nachmi-boot/bootcap.sh
    put "$DBUSLOG" $MNT/nachmi-boot/dbuslog
    put "$B/unit/nachmi-bootcap.service" $MNT/nachmi-boot/nachmi-bootcap.service
    echo "${BOOTS:-3}" >$MNT/nachmi-boot/boots; echo "  nachmi-boot/boots (${BOOTS:-3})" ;;
nachmi-install)
    rm -f $MNT/nachmi.persistent.cmd && echo "  nachmi.persistent.cmd taken off (scripts/stick-push.sh puts it back)"
    mkdir -p $MNT/nachmi-boot
    for f in gate.sh run.sh vendor-units.sh; do put "$B/$f" $MNT/nachmi-boot/$f; done
    for f in nachmi-gate.service nachmi.service dropin-vendor.conf dropin-aa.conf dropin-parkaid.conf; do put "$B/unit/$f" $MNT/nachmi-boot/$f; done
    sh "$ROOT/tools-src/nachmi-cam/build.sh" >/dev/null && put "$ROOT/tools-src/nachmi-cam/build/nachmi-cam.so" $MNT/nachmi-boot/nachmi-cam.so
    echo "${AUTOSTART:-off}" >$MNT/nachmi-boot/autostart; echo "  nachmi-boot/autostart (${AUTOSTART:-off})"
    echo "settings that go with it (nachmi/): $(cd $MNT/nachmi && ls -d writes touch media opaque cp-1280 camera-place camera-z camera-noshow nofill cam-off aa-cluster aa-cluster-ui cluster-nav 2>/dev/null | tr '\n' ' ')" ;;
esac
put "$B/$ACT.cmd" "$MNT/$ACT.cmd"
if [ -f $MNT/nachmi.persistent.cmd ]; then
    echo "NOTE: this stick also has nachmi.persistent.cmd: the loader runs $ACT.cmd first, then our HMI from the stick"
    echo "      (it refuses while our HMI runs from the boot start)."
fi
