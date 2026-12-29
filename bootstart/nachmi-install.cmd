#!/bin/sh
# nachmi-install.cmd - installs our HMI as the boot-time HMI (early start, ADR-0017, bootstart/README.md phase 3).
# Needs on the stick:  nachmi/hmi/ (scripts/stick-push.sh), optional nachmi/aa/nachmi-aa (+ ev-model.bin) and the
#                      settings files nachmi.cmd reads (writes, touch, media, opaque, cp-1280, camera-place, camera-z,
#                      camera-noshow, nofill, cam-off, aa-cluster, aa-cluster-ui, cluster-nav); nachmi-boot/ with gate.sh run.sh vendor-units.sh nachmi-gate.service
#                      nachmi.service dropin-vendor.conf dropin-aa.conf autostart (bootstart/stick-push.sh nachmi-install),
#                      optional dropin-parkaid.conf + nachmi-cam.so (the camera library, ADR-0021)
# On the unit:         /Data/mnt-wt/nachmi/current/ (the HMI, MD5SUMS), previous/ (the one before, for
#                      nachmi-rollback.cmd), conf/ (settings), boot/ (scripts, unit list), autostart (only when
#                      nachmi-boot/autostart says "on"; "off" removes it). The bad-boot count goes back to 0.
#                      Rootfs (remounted rw only when something there changes, then ro again): nachmi-gate.service,
#                      nachmi.service and their links; drop-in nachmi.conf on every vendor HMI unit and the Android
#                      Auto daemon; with nachmi-cam.so on the stick also the parkaid drop-in and the library next to it
#                      (without: both removed). Takes effect at the next boot; nothing changes for the drive that is on now.
# Writes on the stick: NACHMI-INSTALL.log. 5 quick blinks = done, 2 slow = failed (see the log).
M="$1"
mount -o remount,rw "$M" 2>/dev/null
exec >"$M/NACHMI-INSTALL.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== nachmi-install $(date) ==="
S=$M/nachmi-boot
H=$M/nachmi
N=/Data/mnt-wt/nachmi
E=/etc/systemd/system
blinks() {
    i=0
    while [ $i -lt "$1" ]; do
        echo 1 >/sys/class/graphics/fb0/blank 2>/dev/null; sleep "$2"
        echo 0 >/sys/class/graphics/fb0/blank 2>/dev/null; sleep "$3"; i=$((i + 1))
    done
}
fail() { echo "ABORT: $*"; echo "=== failed $(date) ==="; sync; blinks 2 1 1; exit 1; }
rootline() { awk '$2 == "/" && $1 != "rootfs"' /proc/mounts | tail -1; }

for f in gate.sh run.sh vendor-units.sh nachmi-gate.service nachmi.service dropin-vendor.conf dropin-aa.conf autostart; do
    [ -f "$S/$f" ] || fail "$S/$f missing, nothing changed"
done
for f in nachmi-hmi qml/main.qml; do
    [ -f "$H/hmi/$f" ] || fail "$H/hmi/$f missing (scripts/stick-push.sh first), nothing changed"
done
AUTO=$(tr -d ' \r\n' 2>/dev/null <"$S/autostart")
case "$AUTO" in on|off) ;; *) fail "nachmi-boot/autostart is '$AUTO', not on/off; nothing changed" ;; esac
mkdir -p "$N/boot" "$N/logs" && touch "$N/.w" && rm -f "$N/.w" || fail "/Data/mnt-wt not writable, nothing changed"
need=$(du -sk "$H/hmi" | cut -f1); [ -d "$H/aa" ] && need=$((need + $(du -sk "$H/aa" | cut -f1)))
free=$(df -k /Data/mnt-wt | awk 'NR == 2 {print $4}')
[ "$free" -gt $((need + 5000)) ] || fail "only $free kB free on /Data/mnt-wt, need $need + 5000; nothing changed"

# 1. the HMI into new/, checked against the stick, then new -> current -> previous
echo "--- HMI ($need kB)"
rm -rf "$N/new"; mkdir -p "$N/new"
cp -r "$H/hmi/." "$N/new/" || fail "copy of nachmi/hmi failed"
(cd "$H/hmi" && find . -type f | while read -r f; do md5sum "${f#./}"; done) >"$N/new/MD5SUMS"
if [ -f "$H/aa/nachmi-aa" ]; then
    mkdir -p "$N/new/aa"
    for f in nachmi-aa ev-model.bin; do
        [ -f "$H/aa/$f" ] || continue
        cp "$H/aa/$f" "$N/new/aa/$f" || fail "copy of nachmi/aa/$f failed"
        echo "$(md5sum <"$H/aa/$f" | cut -d' ' -f1)  aa/$f" >>"$N/new/MD5SUMS"
    done
    echo "own Android Auto (nachmi-aa) included: the vendor daemon stays off while our HMI runs"
fi
(cd "$N/new" && md5sum -c -s MD5SUMS) || fail "copy differs from the stick (MD5), current/ untouched"
echo "$(wc -l <"$N/new/MD5SUMS") files checked"
rm -rf "$N/previous"
[ -d "$N/current" ] && mv "$N/current" "$N/previous"
mv "$N/new" "$N/current" || fail "new -> current failed"

# 2. settings, scripts, count
rm -rf "$N/conf"; mkdir -p "$N/conf"
for f in writes touch media opaque cp-1280 camera-place camera-z camera-noshow nofill cam-off aa-cluster aa-cluster-ui cluster-nav; do
    [ -f "$H/$f" ] && cp "$H/$f" "$N/conf/$f" && echo "setting: $f $(head -c 80 "$N/conf/$f" | tr -d '\r\n')"
done
for f in gate.sh run.sh vendor-units.sh; do cp "$S/$f" "$N/boot/$f" || fail "copy of $f failed"; done
echo 0 >"$N/boot/bad-boots"

# 3. rootfs: units, links, drop-ins; only what differs
sh "$N/boot/vendor-units.sh" >"$N/boot/dropins.new"
want() {  # $1 source, $2 target: exits 1 if the target differs
    cmp -s "$1" "$2"
}
same=1
want "$S/nachmi-gate.service" "$E/nachmi-gate.service" || same=""
want "$S/nachmi.service" "$E/nachmi.service" || same=""
[ "$(readlink "$E/oip-cpi-mandatory.target.wants/nachmi-gate.service")" = "$E/nachmi-gate.service" ] || same=""
[ "$(readlink "$E/focussed.target.wants/nachmi.service")" = "$E/nachmi.service" ] || same=""
want "$S/dropin-aa.conf" "$E/oip-pi-androidauto.service.d/nachmi.conf" || same=""
P=$E/ovip-parking-aid.service.d  # the camera library (ADR-0021): installed when the stick has it, else removed
if [ -f "$S/nachmi-cam.so" ]; then
    want "$S/dropin-parkaid.conf" "$P/nachmi.conf" || same=""
    want "$S/nachmi-cam.so" "$P/nachmi-cam.so" || same=""
else
    [ -e "$P/nachmi.conf" ] || [ -e "$P/nachmi-cam.so" ] && same=""
fi
while read -r u; do want "$S/dropin-vendor.conf" "$E/$u.d/nachmi.conf" || same=""; done <"$N/boot/dropins.new"
cmp -s "$N/boot/dropins.new" "$N/boot/dropins" || same=""
if [ -n "$same" ]; then
    echo "--- rootfs: units and drop-ins already installed, untouched"
else
    echo "--- rootfs: remount rw"
    mount -o remount,rw / || fail "remount rw failed (HMI files are installed, units are not)"
    rc=0
    cp "$S/nachmi-gate.service" "$S/nachmi.service" "$E/" || rc=1
    ln -sf "$E/nachmi-gate.service" "$E/oip-cpi-mandatory.target.wants/nachmi-gate.service" || rc=1
    ln -sf "$E/nachmi.service" "$E/focussed.target.wants/nachmi.service" || rc=1
    mkdir -p "$E/oip-pi-androidauto.service.d" && cp "$S/dropin-aa.conf" "$E/oip-pi-androidauto.service.d/nachmi.conf" || rc=1
    if [ -f "$S/nachmi-cam.so" ]; then
        # the library first, then the drop-in that loads it
        mkdir -p "$P" && cp "$S/nachmi-cam.so" "$P/nachmi-cam.so" && chmod 644 "$P/nachmi-cam.so" \
            && cp "$S/dropin-parkaid.conf" "$P/nachmi.conf" && echo "camera library installed" || rc=1
    else
        rm -f "$P/nachmi.conf" "$P/nachmi-cam.so"; echo "camera library: none on the stick, removed"
    fi
    # units no longer listed (an earlier install's list): their drop-in goes
    [ -f "$N/boot/dropins" ] && grep -vxF -f "$N/boot/dropins.new" "$N/boot/dropins" | while read -r u; do
        rm -f "$E/$u.d/nachmi.conf"; rmdir "$E/$u.d" 2>/dev/null; echo "drop-in removed: $u"
    done
    while read -r u; do
        mkdir -p "$E/$u.d" && cp "$S/dropin-vendor.conf" "$E/$u.d/nachmi.conf" || rc=1
    done <"$N/boot/dropins.new"
    sync
    echo "--- rootfs: remount ro"
    mount -o remount,ro /
    rootline
    [ $rc = 0 ] || fail "writing units or drop-ins failed; run nachmi-uninstall.cmd, then install again"
fi
mv "$N/boot/dropins.new" "$N/boot/dropins"
rootline | awk '$4 !~ /^ro(,|$)/ {exit 1}' || echo "WARNING: rootfs is not read-only: $(rootline)"
echo "drop-ins: $(wc -l <"$N/boot/dropins") vendor HMI units + the Android Auto daemon$([ -f "$P/nachmi.conf" ] && echo " + parkaid (camera library)")"
rm -f "$N/boot/cam-off-auto"  # the camera guard tripped on the installed build: a new install tries again

# 4. autostart
if [ "$AUTO" = on ]; then touch "$N/autostart"; else rm -f "$N/autostart"; fi
echo "autostart: $AUTO (from the next boot: $([ "$AUTO" = on ] && echo "our HMI" || echo "the vendor HMI"))"
ls -la "$N" "$N/current" | head -30
echo "=== done $(date) ==="
sync
blinks 5 0.2 0.3
