#!/bin/sh
# Dry run of newhmi/scripts/devnet.sh on the unit's busybox (scripts/unit-dryrun.sh, stubs in test/devnet-stubs,
# a stand-in dropbear on the fake stick): SSH on (root's password bind-mounted), hotspot, a joined network, restore.
# Run: DRYRUN_STICK=<dir with devnet.sh, dropbear, path-stubs/ = test/devnet-path-stubs> \
#        scripts/unit-dryrun.sh newhmi/test/devnet-dry.cmd newhmi/test/devnet-stubs
M="$1"
exec >"$M/DEVNET.log" 2>&1
# ip, killall and ps are busybox links on the unit: their stubs go first in PATH (test/devnet-path-stubs on the stick
# as path-stubs/), not over /usr/bin, where copying would follow the link and overwrite busybox
mkdir -p /tmp/path-stubs && cp "$M"/path-stubs/* /tmp/path-stubs/ && chmod 755 /tmp/path-stubs/*
PATH=/tmp/path-stubs:/bin:/usr/bin:/sbin:/usr/sbin
export NACHMI_PERSIST=/tmp/nachmi-persist  # instead of /Data/mnt-wt/nachmi/ssh
mkdir -p /tmp/nachmi && cp "$M/devnet.sh" "$M/dropbear" /tmp/nachmi/ && chmod 644 /tmp/nachmi/dropbear  # as from the FAT stick
D=/tmp/nachmi/devnet.sh
echo "before: $(grep '^root' /etc/passwd)"
sh $D ssh-on unifi1 abcd-efgh-jkmn; echo "ssh-on rc=$?"
echo "during: $(grep '^root' /etc/passwd | cut -c1-12)... shell $(grep '^root' /etc/passwd | cut -d: -f7)"
sh $D ssh-on unifi0 abcd-efgh-jkmn; echo "ssh-on 2 rc=$?"
sh $D ssh-off unifi1; echo "ssh-off 1 rc=$?; server $([ -f /tmp/nachmi/dev/dropbear.pid ] && echo up || echo down)"
sh $D hotspot-on; echo "hotspot-on rc=$?"
sh $D wifi-joined /net/connman/service/wifi_x 0; echo "undo: $(tr '\n' ' ' </tmp/nachmi/dev/undo)"
echo "kept host keys: $(ls /tmp/nachmi-persist | tr '\n' ' ')"
sh $D restore; echo "restore rc=$?"
echo "after: $(grep '^root' /etc/passwd)"
grep -c " /etc/passwd" /proc/mounts | sed 's/^/passwd mounts: /'
sh $D restore; echo "second restore rc=$?"
echo "kept" >/tmp/nachmi-persist/marker; rm -rf /tmp/nachmi/dev  # a new run: keys must come from the kept ones
sh $D ssh-on unifi0 abcd-efgh-jkmn >/dev/null 2>&1; grep -c "new .* host key" /tmp/nachmi/dev/dropbear.log 2>/dev/null
cmp /tmp/nachmi/dev/hostkey-rsa /tmp/nachmi-persist/hostkey-rsa && echo "second run: kept keys reused"
sh $D restore >/dev/null 2>&1
echo "=== done"
