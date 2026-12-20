#!/bin/sh
# Car emulator + our HMI on the laptop, one command (car-emulator.md). Ctrl+C stops everything.
#   tools-src/car-emulator/run.sh             private D-Bus bus, emulator (http://localhost:8765), HMI window
#   tools-src/car-emulator/run.sh --no-hmi    emulator only (start the HMI yourself with the printed variables)
#   tools-src/car-emulator/run.sh --check     first check the QML against the unit's Qt 5.5 (qemu, ~20 s)
# Env: PORT (8765), PRESET (parked-2026-10-29), NACHMI_WRITES (all). Shown at 1:1 (1920x720): a QT_SCALE_FACTOR
# below 1 mis-draws the QML Canvas (temperature dial) in the laptop's Qt 5.15.
# The HMI is the laptop build: run newhmi/build-host.sh after changing src/main.cpp (QML needs no rebuild:
# this runs newhmi/qml directly).
set -e
export NACHMI_BTADDR=02:00:00:00:00:01  # made-up car Bluetooth address: the laptop has no conti_pan (ADR-0018)
D=$(cd "$(dirname "$0")" && pwd)
R=$(cd "$D/../.." && pwd)
HMI=$R/newhmi/build-host/nachmi-hmi
NOHMI=; CHECK=
for a in "$@"; do case "$a" in --no-hmi) NOHMI=1 ;; --check) CHECK=1 ;; *) echo "unknown option $a"; exit 2 ;; esac; done
[ -n "$NOHMI" ] || [ -x "$HMI" ] || { echo "no laptop build yet: sh newhmi/build-host.sh"; exit 1; }

. ~/nachmi/env.sh >/dev/null 2>&1    # NACHMI_ROOTFS
if [ -n "$CHECK" ]; then
    for m in Home Climate Media; do
        tmp=$(mktemp -d); cp -r "$R/newhmi/qml/." "$tmp/"
        sed -i "s/property string module: \"Home\"/property string module: \"$m\"/" "$tmp/main.qml"
        err=$(env -i PATH="$PATH" LC_ALL=C QT_PLUGIN_PATH=$NACHMI_ROOTFS/usr/lib/qt5/plugins \
              QML2_IMPORT_PATH=$NACHMI_ROOTFS/usr/lib/qt5/qml timeout 60 qemu-arm-static -L $NACHMI_ROOTFS \
              "$R/newhmi/build/nachmi-hmi" -platform offscreen "$tmp/main.qml" 2>&1 | grep -E '\.qml:' || true)
        rm -rf "$tmp"
        [ -z "$err" ] && echo "Qt 5.5 check $m: ok" || { echo "Qt 5.5 check $m:"; echo "$err"; exit 1; }
    done
fi

# Text like on the car: the unit's own Peugeot fonts from the firmware tree (proprietary, used locally only).
# Without them Qt falls back to DejaVu Sans, which is much wider and crowds the temperature dial.
FC=$(mktemp -d)
cat >"$FC/fonts.conf" <<FCEOF
<?xml version="1.0"?><!DOCTYPE fontconfig SYSTEM "fonts.dtd">
<fontconfig><include ignore_missing="yes">/etc/fonts/fonts.conf</include><dir>$NACHMI_ROOTFS/usr/lib/fonts</dir><cachedir>$FC</cachedir></fontconfig>
FCEOF
export FONTCONFIG_FILE=$FC/fonts.conf

eval "$(dbus-launch --sh-syntax)"
EMU=; HP=
trap 'kill $HP $EMU 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; rm -rf "$FC"' EXIT
trap 'exit 0' INT TERM
/usr/bin/python3 "$D/emulator.py" --port "${PORT:-8765}" --preset "${PRESET:-parked-2026-10-29}" & EMU=$!
n=0
until dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner \
        string:com.contiautomotive.sensor 2>/dev/null | grep -q true; do
    n=$((n + 1)); [ $n -gt 50 ] && { echo "emulator did not start"; exit 1; }
    sleep 0.2
done
if [ -n "$NOHMI" ]; then
    echo "start the HMI with: DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS NACHMI_WRITES=all $HMI $R/newhmi/qml/main.qml"
    wait $EMU
else
    DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS NACHMI_WRITES=${NACHMI_WRITES:-all} \
        "$HMI" "$R/newhmi/qml/main.qml" & HP=$!
    wait $HP
fi
