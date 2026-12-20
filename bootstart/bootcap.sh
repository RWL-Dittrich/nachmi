#!/bin/sh
# bootcap.sh - boot capture, phase 0 of the early start (bootstart/README.md, ADR-0017).
# Started by nachmi-bootcap.service at every boot, as soon as the system bus and /Data/mnt-wt are up. Does something
# only while /Data/mnt-wt/nachmi/boot/capture-left is above 0, and counts it down first.
# Records for BOOTCAP_SECS (default 180) seconds: every system bus message (dbuslog, listen only), then the unit
# timings (systemd-analyze, systemctl show) and the NSM session states. Works in /tmp, then keeps the result in
# /Data/mnt-wt/nachmi/logs/boot-<n>/ (the last 5 boots; bootcap-collect.cmd moves them to the stick).
# Changes nothing on the car: every command here only reads.
PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
D=/Data/mnt-wt/nachmi/boot
LOGS=/Data/mnt-wt/nachmi/logs
SECS=${BOOTCAP_SECS:-180}
DBUS_MAX=52428800   # 50 MB of bus log at most (gzip makes it about a tenth)

left=$(tr -dc 0-9 2>/dev/null <"$D/capture-left")
[ -n "$left" ] && [ "$left" -gt 0 ] || exit 0
# counted down before anything else, so a capture that hangs or crashes cannot repeat on every boot
echo $((left - 1)) >"$D/capture-left"; sync

T=/tmp/nachmi-bootcap
rm -rf "$T"; mkdir -p "$T"
echo "start: uptime $(cut -d' ' -f1 /proc/uptime) s, $(date '+%F %T'), captures left after this one: $((left - 1))" >"$T/info.txt"

"$D/dbuslog" 2>"$T/dbuslog.err" | head -c $DBUS_MAX >"$T/dbus.log" &

finish() {
    trap - TERM INT
    killall dbuslog 2>/dev/null
    echo "end: uptime $(cut -d' ' -f1 /proc/uptime) s, $(date '+%F %T')${1:+, $1}" >>"$T/info.txt"
    systemd-analyze >"$T/analyze-time.txt" 2>&1
    systemd-analyze blame >"$T/blame.txt" 2>&1
    systemd-analyze critical-chain >"$T/critical-chain.txt" 2>&1  # systemd 204 ignores a unit argument here
    systemd-analyze plot >"$T/plot.svg" 2>"$T/plot.err"
    systemctl list-units --all --full --no-legend --no-pager >"$T/units.txt" 2>&1
    # per unit: when it started (InactiveExit) and became active (ActiveEnter), in microseconds since boot.
    # Not "-.mount": systemctl 204 reads it as an option and shows nothing (boot capture 2026-11-01).
    systemctl show -p Id -p ActiveState -p SubState -p Result -p ConditionResult \
        -p InactiveExitTimestampMonotonic -p ActiveEnterTimestampMonotonic \
        $(awk '$1 !~ /^-/ {print $1}' "$T/units.txt") >"$T/unit-times.txt" 2>&1
    for s in HmiSessionState ProductLcSession; do
        echo "$s: $(dbus-send --system --print-reply --dest=org.genivi.NodeStateManager /org/genivi/NodeStateManager/Consumer \
            org.genivi.NodeStateManager.Consumer.GetSessionState string:$s int32:1 2>&1 | awk '/int32|Error/' | tr -s ' \n' ' ')"
    done >"$T/nsm.txt"
    ps >"$T/ps.txt" 2>&1
    cat /proc/mounts >"$T/mounts.txt"
    dmesg >"$T/dmesg.txt" 2>&1

    n=$(tr -dc 0-9 2>/dev/null <"$LOGS/seq"); n=$(( ${n:-0} + 1 ))
    mkdir -p "$LOGS/boot-$n" && echo $n >"$LOGS/seq"
    free=$(df -k /Data/mnt-wt | awk 'NR == 2 {print $4}')
    if [ "${free:-0}" -gt 30000 ]; then
        gzip -c "$T/dbus.log" >"$LOGS/boot-$n/dbus.log.gz"
    else
        echo "dbus.log not kept: only ${free} kB free on /Data/mnt-wt" >>"$T/info.txt"
    fi
    for f in "$T"/*; do [ "$f" = "$T/dbus.log" ] || cp "$f" "$LOGS/boot-$n/"; done
    for d in "$LOGS"/boot-*; do
        k=${d##*-}; [ "$k" -le $((n - 5)) ] 2>/dev/null && rm -rf "$d"
    done
    sync
    exit 0
}
# shutdown during the capture: keep what there is
trap 'finish "stopped early (shutdown)"' TERM INT

n=0
while [ $n -lt "$SECS" ]; do sleep 1; n=$((n + 1)); done
finish
