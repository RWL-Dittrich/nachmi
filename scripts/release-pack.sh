#!/bin/bash
# Packs a release: OUT/nachmi-VERSION.zip holding the folder nachmi-VERSION/ with what goes on a USB stick for
# nachmi-install.cmd (nachmi/hmi, nachmi-boot/ with autostart off, nachmi-install.cmd), ssh-install.sh to send that
# folder over SSH instead, and INSTALL.txt. Builds the HMI (newhmi/build.sh: the open sysroot, so it also runs on CI);
# dropbear, sftp-server, dbuslog and sigsweep go in when built (newhmi/build.sh takes them from tools-src/*/build).
# With AA=on also our own Android Auto, aside in extras/aa (built first: needs openauto/cross's dependencies and
# aasdk); ssh-install.sh AA=on installs it from there.
#
# usage: scripts/release-pack.sh OUT VERSION        e.g. scripts/release-pack.sh dist 2026.12.16-c816d9a
set -euo pipefail
R=$(cd "$(dirname "$0")/.." && pwd)
OUT=${1:?usage: $0 OUT VERSION}; V=${2:?usage: $0 OUT VERSION}
mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd)
P=$OUT/nachmi-$V
rm -rf "$P" "$P.zip"
STAGE=$P AUTOSTART=off "$R/scripts/ssh-install.sh" >/dev/null
if [ -d "$P/nachmi/aa" ]; then mkdir -p "$P/extras"; mv "$P/nachmi/aa" "$P/extras/aa"; fi
cp "$R/scripts/ssh-install.sh" "$P/"
DOC="README.md of the source, section Install on the unit"
[ -z "${GITHUB_REPOSITORY:-}" ] || DOC="https://github.com/$GITHUB_REPOSITORY#install-on-the-unit"
cat >"$P/INSTALL.txt" <<EOF
nachmi $V: a replacement HMI for the Peugeot e-208 centre display (NAC). Read the disclaimer and the install
section of the README first: $DOC

The easiest way: a USB stick and SSH (root on the unit).
1. Copy everything in this folder (nachmi/, nachmi-boot/, nachmi-install.cmd) to the top of a FAT32 stick.
2. Put the stick in the car with the unit on.
3. ssh root@<unit address>, then on the unit:
   M=\$(for m in \$(awk '\$3 == "vfat" {print \$2}' /proc/mounts); do [ -f "\$m/nachmi-install.cmd" ] && echo "\$m"; done | head -n 1); echo "stick: \$M"
   sh "\$M/nachmi-install.cmd" "\$M"; tail -n 5 "\$M/NACHMI-INSTALL.log"
   The log ends with "=== done"; the screen blinks 5 times when done, 2 slow blinks when it failed.
4. Switch the car off, wait until the screen is dark, switch it on: the vendor HMI still starts (autostart is off).
   Then turn ours on and switch the car off and on again:
   mount -o remount,rw "\$M"; echo on >"\$M/nachmi-boot/autostart"; sh "\$M/nachmi-install.cmd" "\$M"

From a computer instead (no stick):  ./ssh-install.sh root@<unit address>
                                     AUTOSTART=on ./ssh-install.sh root@<unit address>     our HMI from the next boot
With the custom script loader nacap-loader (not part of the vendor firmware; no SSH): the stick alone runs
nachmi-install.cmd when it goes in.
EOF
[ ! -d "$P/extras/aa" ] || cat >>"$P/INSTALL.txt" <<EOF

Our own Android Auto (in place of the vendor's daemon while our HMI runs) is in extras/aa. On the stick: copy
extras/aa to nachmi/aa. With ssh-install.sh: AA=on in front of the command.
EOF
(cd "$OUT" && python3 -m zipfile -c "nachmi-$V.zip" "nachmi-$V")  # keeps the executable bits
echo "$P.zip ($(du -h "$P.zip" | cut -f1))"
