#!/bin/sh
# Self-check of the car side of main.cpp: runs build/nachmi-hmi on the unit's Qt (qemu) against the car emulator
# (tools-src/car-emulator, base preset = bytes recorded on the car) on a private bus. Checks the decoded values,
# the raw-signal / status-line log lines, and writes (ADR-0009): with NACHMI_WRITES=262 exactly two recirculation
# presses and releases reach the car (on, then off again), and no press is auto-released early.
# Needs system python3 with dbus-python + gi, dbus-launch, qemu-arm-static; run after build.sh.
. ~/nachmi/env.sh >/dev/null 2>&1
D=$(cd "$(dirname "$0")" && pwd)
EMU=$D/../../tools-src/car-emulator
env -i LC_ALL=C NACHMI_SELFTEST=1 qemu-arm-static -L $NACHMI_ROOTFS "$D/../build/nachmi-hmi" 2>&1 | grep -qx "selftest: ok" \
    || { echo "climate-check: FAIL (temperature curve selftest)"; exit 1; }
/usr/bin/python3 "$EMU/model.py" | grep -qx "model selftest: ok" || { echo "climate-check: FAIL (emulator model)"; exit 1; }
eval "$(DISPLAY= dbus-launch --sh-syntax)"  # no X: with all checks at once it sometimes failed (BadWindow)
EMULOG=$(mktemp)
/usr/bin/python3 "$EMU/emulator.py" --port 8795 >"$EMULOG" 2>&1 & EMUPID=$!
n=0
until dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner \
        string:com.contiautomotive.sensor 2>/dev/null | grep -q true; do
    n=$((n + 1)); [ $n -gt 50 ] && { echo "climate-check: FAIL (emulator did not start)"; cat "$EMULOG"; exit 1; }
    sleep 0.2
done
out=$(env -i PATH="$PATH" LC_ALL=C NACHMI_WRITES=262 DBUS_SYSTEM_BUS_ADDRESS="$DBUS_SESSION_BUS_ADDRESS" \
    QT_PLUGIN_PATH=$NACHMI_ROOTFS/usr/lib/qt5/plugins QML2_IMPORT_PATH=$NACHMI_ROOTFS/usr/lib/qt5/qml \
    timeout 60 qemu-arm-static -L $NACHMI_ROOTFS "$D/../build/nachmi-hmi" -platform minimal "$D/climate-probe.qml" 2>&1)
# headless logger mode (scripts/unit/sensorlog.cmd): no QML, readers only
headless=$(env -i PATH="$PATH" LC_ALL=C NACHMI_HEADLESS=1 DBUS_SYSTEM_BUS_ADDRESS="$DBUS_SESSION_BUS_ADDRESS" \
    QT_PLUGIN_PATH=$NACHMI_ROOTFS/usr/lib/qt5/plugins timeout 6 qemu-arm-static -L $NACHMI_ROOTFS "$D/../build/nachmi-hmi" -platform minimal 2>&1)
kill $EMUPID $DBUS_SESSION_BUS_PID
sent=$(grep -c "^ORDER " "$EMULOG")
[ "$(grep -c '^ORDER 262 1' "$EMULOG")" = 2 ] && [ "$(grep -c '^ORDER 262 0' "$EMULOG")" = 2 ] && [ "$sent" = 4 ] \
    || { echo "climate-check: FAIL (writes: $sent sent)"; cat "$EMULOG"; exit 1; }
echo "$headless" | grep -q "writes allowed for: none" || { echo "climate-check: FAIL (headless must not write)"; exit 1; }
echo "$out" | grep -q "auto-release" && { echo "climate-check: FAIL (a press was auto-released early)"; echo "$out" | grep order; exit 1; }
rm -f "$EMULOG"
[ "$(echo "$out" | grep -c ' frame rate: 50 fps')" = 1 ] && [ "$(echo "$out" | grep -c ' frame rate: vendor rate')" = 1 ] \
    || { echo "climate-check: FAIL (frame rate)"; echo "$out" | grep "frame rate"; exit 1; }
echo "$headless" | grep -qF " sig 650 status=0 bytes=06" || { echo "missing in headless mode: sig 650"; out="$headless"; }
ok=1
for want in " order request '999:1' rejected" " writes allowed for: 262" " sig 645 status=0 bytes=08" " sig 720 status=0 bytes=05a0" \
            "qml: online true tempLeft 19.5 fan 6 dir 9 auto 0 ac 0 acMax 0 recycling 0 active true seatHeatLeft 0 outside 12.5 soc 57 range 267" \
            " status 1|1|0|0|19.5|0|6|9|0|0|0|0|0|8| | |1|0|3|0|0|0|0|0|0|6|0"; do
    echo "$out" | grep -qF -- "$want" || { echo "missing: $want"; ok=0; }
done
[ $ok = 1 ] && echo "$headless" | grep -qF " sig 650" && echo "climate-check: OK" || { echo "climate-check: FAIL"; echo "$out" | tail -8; exit 1; }
