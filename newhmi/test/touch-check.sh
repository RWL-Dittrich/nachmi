#!/bin/sh
# Side-column touch areas (main.qml, HmiButton touchLeft/Right/Top/Bottom): none overlaps another or leaves its column.
# Laptop build, off-screen, no car needed.
D=$(cd "$(dirname "$0")" && pwd)
OUT=$(QT_QPA_PLATFORM=offscreen DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent timeout 30 "$D/../build-host/nachmi-hmi" "$D/touch-probe.qml" 2>&1)
echo "$OUT" | grep "^qml: touch:" | sed "s/^qml: //"
if echo "$OUT" | grep -q "touch: [0-9]* buttons, 0 problems" && echo "$OUT" | grep -q "touch: [1-9]"; then echo "touch-check: OK"; else echo "touch-check: FAIL"; exit 1; fi
