#!/bin/sh
# persofind.cmd - read-only: where the vendor keeps its persistence (pclKeyWriteData), and the owner's driver display
# layouts in it (ERG_OVIP_COMBINE_PERSO_FIELD_P1 / _P2, resource ids 0x040082d9 / 0x040082da; notes/system-settings.md
# "Driver display"). Changes nothing on the unit; takes up to a minute.
#
# Writes on the stick: PERSOFIND.log, persofind/ (copies of the files that hold either key, at most 4 MB each, with
#                      their path in the name)
# On the panel:        3 blinks (loader picked it up) ... 5 quick blinks = done, pull the stick.
# Success:             PERSOFIND.log ends with "=== done".

M="$1"
mount -o remount,rw "$M" 2>/dev/null
exec >"$M/PERSOFIND.log" 2>&1
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
echo "=== persofind $(date) ==="
O="$M/persofind"
rm -rf "$O"; mkdir -p "$O"

echo "--- persistence folders"
ls -la /Data /Data/mnt-c /Data/mnt-wt /var/lib 2>&1 | head -120
echo "--- files naming either key (name or resource id), under /Data and /var"
# the key by name, or its resource id as text; -a: the stores are binary
find /Data /var -type f -size -4096k 2>/dev/null | while read -r f; do
    if grep -q -a -e COMBINE_PERSO_FIELD -e 040082d9 -e 040082da "$f" 2>/dev/null; then
        echo "$f ($(ls -l "$f" | awk '{print $5}') bytes)"
        cp "$f" "$O/$(echo "$f" | tr '/' '_')"
        grep -a -o -e 'COMBINE_PERSO_FIELD_P[12].\{0,24\}' "$f" 2>/dev/null | od -c | head -12
    fi
done
echo "=== done"
sync
i=0; while [ $i -lt 5 ]; do echo 1 >/sys/class/graphics/fb0/blank 2>/dev/null; sleep 0.2; echo 0 >/sys/class/graphics/fb0/blank 2>/dev/null; sleep 0.3; i=$((i + 1)); done
