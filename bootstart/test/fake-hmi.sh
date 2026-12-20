#!/bin/sh
# Stand-in for nachmi-hmi in the dry run (bootstart/test/boot-sequence.cmd, install-sequence.cmd). FAKE_HMI says
# what it does (the heartbeat, as the real one's, but every second):
#   quit    first frame, heartbeat, then exits 0 after 5 s ("Restore factory HMI")
#   crash   exits 1 at once
#   hang    never shows a window
#   stay    first frame, heartbeat, runs until killed (SIGTERM: logs "SIGTERM: quitting" and exits 0, as the real one)
#   freeze  first frame, heartbeat for 2 s, then still running but no more heartbeat (a frozen UI)
#   chatty  5 MB of output, first frame, then a line per second ("still writing n") with the heartbeat
echo "fake-hmi $* NACHMI_BOOT=$NACHMI_BOOT NACHMI_WRITES=$NACHMI_WRITES NACHMI_HEARTBEAT=$NACHMI_HEARTBEAT"
trap 'echo "00:00:00.000 hmi: SIGTERM: quitting"; exit 0' TERM
beat() { n=0; while [ $n -lt "$1" ]; do n=$((n + 1)); [ -n "$NACHMI_HEARTBEAT" ] && echo $n >"$NACHMI_HEARTBEAT"; sleep 1; done; }
case "$FAKE_HMI" in
quit) echo "00:00:00.000 first frame"; beat 5; exit 0 ;;
crash) exit 1 ;;
hang) while :; do sleep 1; done ;;
stay) echo "00:00:00.000 first frame"; echo "00:00:00.100 power: car on: screen on"; beat 100000 ;;
chatty) head -c 5000000 /dev/zero | tr '\0' x; echo; echo "00:00:00.000 first frame"
        n=0; while :; do n=$((n + 1)); echo "still writing $n"; [ -n "$NACHMI_HEARTBEAT" ] && echo $n >"$NACHMI_HEARTBEAT"; sleep 1; done ;;
freeze) echo "00:00:00.000 first frame"; beat 2; while :; do sleep 1; done ;;
esac
