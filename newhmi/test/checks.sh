#!/bin/sh
# Runs every check against the car emulator at the same time (each has its own emulator port and private bus) and
# prints one line per check; exit 1 if any failed. Laptop build first (sh ../build-host.sh). About 24 s. Not in the default
# run: perf (a real-time launch, 25 s; owner: not important): test/checks.sh perf.
# usage: test/checks.sh [name...]   e.g. test/checks.sh media aa   (default: all but perf)
D=$(cd "$(dirname "$0")" && pwd)
OUT=$(mktemp -d)
set -- ${*:-aa calls camera camera-fill camlib cardata climate clusternav dev energy ev framerate hfc media keys phone power projsize cp cpaudio cpconnect cpvideo settings sound touch vehicle volume}
# own fake music library per emulator (the default /tmp/nachmi-emu-mms is shared)
for c in "$@"; do NACHMI_MMS_DIR=$OUT/$c-mms sh "$D/$c-check.sh" >"$OUT/$c" 2>&1 & done
wait
rc=0
for c in "$@"; do
    if grep -q "^$c-check: OK" "$OUT/$c"; then echo "$c: OK"; else echo "$c: FAIL"; tail -15 "$OUT/$c" | sed 's/^/    /'; rc=1; fi
done
rm -rf "$OUT"
exit $rc
