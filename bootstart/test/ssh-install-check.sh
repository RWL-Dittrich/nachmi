#!/bin/bash
# scripts/ssh-install.sh against the firmware chroot (scripts/unit-dryrun.sh, stubs as dryrun.sh): a fake ssh keeps
# each tar stream and remote command, then one .cmd replays both installs there as the unit's shell would. The first
# brings a settings file (SETTINGS), the second none: the unit's conf/ must keep it. The second is sent by the
# ssh-install.sh of a release (scripts/release-pack.sh, with nachmi-aa: AA=on) unpacked from its zip, with AA=on:
# nachmi-aa comes from the release's extras/aa. Then the README's "easiest way": the release's files copied onto the
# stick, and the install and autostart lines of the README run there as they are written (finding the stick through
# /proc/mounts is left out: the fake stick is no vfat mount). Needs nachmi-aa buildable, sudo and binfmt qemu-arm.
set -euo pipefail
B=$(cd "$(dirname "$0")/.." && pwd)
ROOT=$(cd "$B/.." && pwd)
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
mkdir -p "$W/bin" "$W/stick" "$W/settings"
cat >"$W/bin/ssh" <<EOF
#!/bin/sh
n=\$(ls "$W/stick" | grep -c '^remote') ; n=\$((n + 1))
cat >"$W/stick/stream\$n.tar"; for a; do last=\$a; done; printf '%s' "\$last" >"$W/stick/remote\$n.sh"
EOF
chmod +x "$W/bin/ssh"
echo 262 >"$W/settings/writes"
PATH=$W/bin:$PATH SETTINGS=$W/settings AUTOSTART=on "$ROOT/scripts/ssh-install.sh" root@unit -p 2222 >/dev/null
AA=on "$ROOT/scripts/release-pack.sh" "$W/rel" test >/dev/null
rm -rf "$W/rel/nachmi-test"; (cd "$W/rel" && unzip -q nachmi-test.zip)
for f in nachmi/hmi/nachmi-hmi nachmi/hmi/dropbear nachmi/hmi/sftp-server nachmi/hmi/dbuslog nachmi/hmi/sigsweep extras/aa/nachmi-aa; do
    [ -f "$W/rel/nachmi-test/$f" ] || { echo "ssh-install-check: FAIL (the release has no $f)"; exit 1; }
done
[ ! -d "$W/rel/nachmi-test/nachmi/aa" ] || { echo "ssh-install-check: FAIL (nachmi-aa not aside in the release)"; exit 1; }
PATH=$W/bin:$PATH AA=on "$W/rel/nachmi-test/ssh-install.sh" root@unit >/dev/null
# the README way: everything in the release folder onto the stick, then its two command lines on the unit
cp -r "$W/rel/nachmi-test/nachmi" "$W/rel/nachmi-test/nachmi-boot" "$W/rel/nachmi-test/nachmi-install.cmd" "$W/stick/"
grep -m1 '^ *sh "$M/nachmi-install.cmd" "$M"' "$ROOT/README.md" >"$W/stick/readme-install.sh"
grep -m1 '^ *mount -o remount,rw "$M"; echo on >"$M/nachmi-boot/autostart"' "$ROOT/README.md" >"$W/stick/readme-on.sh"
[ -s "$W/stick/readme-install.sh" ] && [ -s "$W/stick/readme-on.sh" ] || { echo "ssh-install-check: FAIL (README install lines not found)"; exit 1; }
cat >"$W/replay.cmd" <<'EOF'
#!/bin/sh
M=$1
for n in 1 2; do
    sh -c "$(cat $M/remote$n.sh)" <$M/stream$n.tar >$M/ssh$n.log 2>&1; echo "rc=$?" >>$M/ssh$n.log
done
ls /Data/mnt-wt/nachmi /Data/mnt-wt/nachmi/conf >$M/after.txt 2>&1
. $M/readme-install.sh >$M/stick3.log 2>&1; echo "rc=$?" >>$M/stick3.log; cat $M/NACHMI-INSTALL.log >>$M/stick3.log
. $M/readme-on.sh >$M/stick4.log 2>&1; echo "rc=$?" >>$M/stick4.log
cat $M/NACHMI-INSTALL.log >>$M/stick4.log
ls /Data/mnt-wt/nachmi >$M/after2.txt 2>&1
EOF
OUT=$(DRYRUN_STICK=$W/stick "$ROOT/scripts/unit-dryrun.sh" "$W/replay.cmd" "$B/test/stubs" 2>&1)
S=$(echo "$OUT" | sed -n 's/^fake stick: //p'); D=$(dirname "$S")
ok=1
for n in 1 2; do
    grep -q '^=== done' "$S/ssh$n.log" && grep -qx 'rc=0' "$S/ssh$n.log" || { echo "install $n failed:"; tail -15 "$S/ssh$n.log"; ok=0; }
done
grep -q '^setting: writes 262' "$S/ssh2.log" || { echo "second install lost the unit's settings (conf/writes)"; ok=0; }
grep -q 'own Android Auto (nachmi-aa) included' "$S/ssh2.log" || { echo "the release's nachmi-aa was not installed"; ok=0; }
grep -q '^autostart: on' "$S/ssh1.log" && grep -q '^autostart: off' "$S/ssh2.log" || { echo "autostart not on, then off"; ok=0; }
grep -qx 'current' "$S/after.txt" && grep -qx 'previous' "$S/after.txt" || { echo "no current/ and previous/: $(tr '\n' ' ' <"$S/after.txt")"; ok=0; }
grep -q '=== done' "$S/stick3.log" && grep -qx 'rc=0' "$S/stick3.log" && grep -q '^autostart: off' "$S/stick3.log" \
    || { echo "README install from the stick failed:"; tail -15 "$S/stick3.log"; ok=0; }
grep -q '^=== done' "$S/stick4.log" && grep -q '^autostart: on' "$S/stick4.log" && grep -qx 'autostart' "$S/after2.txt" \
    || { echo "README autostart line did not turn it on:"; tail -15 "$S/stick4.log"; ok=0; }
sudo rm -rf "$D"
if [ $ok = 1 ]; then echo "ssh-install-check: OK"; else echo "ssh-install-check: FAIL"; exit 1; fi
