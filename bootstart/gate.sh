#!/bin/sh
# gate.sh - decides at boot whether our HMI replaces the vendor HMI (ADR-0017, bootstart/README.md).
# Run by nachmi-gate.service before every vendor HMI unit, about 1 s before the vendor master would start: quick, no
# D-Bus, nothing that can hang. The whole boot waits for it (oip-cpi-mandatory.target wants it, and the vendor's focussed
# phase trigger waits for that target): only a few tiny files are read and written here. An md5sum of the whole HMI here
# stalled the boot by 25 s on the car (visit B, 2026-11-03); run.sh checks the MD5 on its RAM copy instead.
# Creates /run/nachmi/takeover (tmpfs, gone at the next boot) only when
#   - /Data/mnt-wt/nachmi/autostart exists (nachmi-off.cmd removes it),
#   - fewer than 2 boots in a row failed: the count goes up here and run.sh puts it back to 0 once our HMI has shown
#     its window and kept running for a minute,
#   - the installed HMI (current/) is complete: MD5SUMS (written last by the install), nachmi-hmi, qml/main.qml.
# Also /run/nachmi/own-aa when our own Android Auto is installed (current/aa/nachmi-aa): the vendor daemon stays off.
# Also /run/nachmi/cam (the camera library in parkaid acts, ADR-0021) unless conf/cam-off (the owner's switch) or
# boot/cam-off-auto (run.sh saw parkaid restart; cleared by the next install) exists.
# Every decision is one line in /run/nachmi/gate.log and /Data/mnt-wt/nachmi/logs/gate.log (kept short).
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
N=/Data/mnt-wt/nachmi
B=$N/boot
RUN=/run/nachmi
T0=$(cut -d' ' -f1 /proc/uptime)
mkdir -p "$RUN" "$N/logs"
say() {
    l="$(cut -d' ' -f1 /proc/uptime) s: $*"
    echo "$l" >>"$RUN/gate.log"
    echo "$(date '+%F %T') $l" >>"$N/logs/gate.log"
    [ "$(wc -c <"$N/logs/gate.log")" -gt 4000 ] && { tail -n 20 "$N/logs/gate.log" >"$N/logs/gate.tmp"; mv "$N/logs/gate.tmp" "$N/logs/gate.log"; }
}

[ -f "$N/autostart" ] || { say "autostart off: vendor HMI"; exit 0; }
bad=$(tr -dc 0-9 2>/dev/null <"$B/bad-boots")
bad=${bad:-0}
[ "$bad" -ge 2 ] && { say "$bad boots in a row without our HMI running: vendor HMI (nachmi-install.cmd resets the count)"; exit 0; }
[ -s "$N/current/MD5SUMS" ] && [ -s "$N/current/nachmi-hmi" ] && [ -s "$N/current/qml/main.qml" ] \
    || { say "installed HMI missing or incomplete (current/): vendor HMI"; exit 0; }

echo $((bad + 1)) >"$B/bad-boots"
fsync "$B/bad-boots"  # only this file: a whole sync waits for everything the boot has written
# without a working count a broken HMI would take over every boot (/Data/mnt-wt read-only after an error, say)
[ "$(cat "$B/bad-boots" 2>/dev/null)" = $((bad + 1)) ] || { say "bad-boot count not writable: vendor HMI"; exit 0; }
[ -f "$N/current/aa/nachmi-aa" ] && touch "$RUN/own-aa"
[ -f "$N/conf/cam-off" ] || [ -f "$B/cam-off-auto" ] || touch "$RUN/cam"
touch "$RUN/takeover"
say "takeover (try $((bad + 1)) of 2, gate started at $T0 s)$([ -f "$RUN/own-aa" ] && echo ", own Android Auto")$([ -f "$RUN/cam" ] && echo ", camera library")"
exit 0  # say ends with a false test when the log is short: the unit would show as failed
