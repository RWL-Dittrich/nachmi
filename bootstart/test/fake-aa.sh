#!/bin/sh
# Stand-in for nachmi-aa in the dry run (bootstart/test/boot-sequence.cmd). FAKE_AA says what it does:
#   exit   logs a line and exits 3 at once (as nachmi-aa when its USB hub looks stuck)
#   stay   runs until killed
echo "fake-aa $FAKE_AA stuck-exit=$NACHMI_AA_STUCK_EXIT"
case "$FAKE_AA" in
exit) exit 3 ;;
stay) while :; do sleep 1; done ;;
esac
