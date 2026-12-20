#!/bin/sh
# hello.cmd - smoke test: proves the helper service runs scripts as root.
# Writes HELLO.log on the stick. Rename hello.done back to hello.cmd to re-run.
M="$1"
L="$M/HELLO.log"
exec >"$L" 2>&1
echo "=== hello $(date) ==="
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
id
uname -a
echo "uptime: $(cat /proc/uptime 2>/dev/null)"
echo "mount: $M"
df -h "$M" 2>/dev/null
echo "=== done ==="
sync
