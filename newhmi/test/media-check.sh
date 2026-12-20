#!/bin/sh
# Media (src/media: RadioTuner, MediaPlayer, AudioRoute) against the emulator's fake radio core, media service and
# AudioManager (tools-src/car-emulator/media.py, androidauto.py): laptop build, off-screen, private D-Bus session bus
# as the system bus. Radio: station, presets, recall, band switch, seek, DAB list update; USB: our audio source is
# switched on by the router and starts mms, next track, library browsing from the SQLite database, picking a song;
# back to the radio pauses USB.
set -e
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
PORT=8797
TMP=$(mktemp -d)
export NACHMI_MMS_DIR=$TMP/mms NACHMI_RADIO_LOGOS=$TMP/radio
eval "$(DISPLAY= dbus-launch --sh-syntax)"  # no X: with all checks at once it sometimes failed (BadWindow)
cleanup() { kill $EP 2>/dev/null; kill $DBUS_SESSION_BUS_PID 2>/dev/null; [ -n "$KEEP" ] && echo "logs kept in $TMP" || rm -rf "$TMP"; }  # KEEP=1: keep the logs
trap cleanup EXIT
/usr/bin/python3 "$R/tools-src/car-emulator/emulator.py" --port $PORT >"$TMP/emu.log" 2>&1 & EP=$!
n=0; until curl -s http://127.0.0.1:$PORT/api/state >/dev/null; do n=$((n + 1)); [ $n -gt 50 ] && { echo "media-check: FAIL (emulator)"; cat "$TMP/emu.log"; exit 1; }; sleep 0.2; done
curl -s -X POST -d '{"action":"usbplug"}' http://127.0.0.1:$PORT/api/aa >/dev/null
# steering-wheel keys through a FIFO in place of /dev/vuc_key: (b0, 1 = key, code, press, accel), one record per read
export NACHMI_WHEEL_KEYS=$TMP/vuc_key
mkfifo "$NACHMI_WHEEL_KEYS"; exec 3<>"$NACHMI_WHEEL_KEYS"
key() { printf "$1" >&3; sleep 0.3; }
after() { n=0; until grep -qF "$1" "$TMP/hmi.log" 2>/dev/null || [ $n -gt 300 ]; do sleep 0.1; n=$((n + 1)); done; }
( after "probe: recalled"; key '\000\001\012\000\000'; key '\000\001\012\001\000'   # seek up short on DAB: next favourite
  after "probe: shuffle"; key '\005\002\001\001\000' ) &  # thumbwheel one notch down on USB (car record): previous track
DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS QT_QPA_PLATFORM=offscreen NACHMI_MEDIA=1 \
    timeout 40 "$R/newhmi/build-host/nachmi-hmi" "$D/media-probe.qml" >"$TMP/hmi.log" 2>&1 || true
exec 3>&-
ok=1
check() { grep -qF -- "$2" "$1" || { echo "missing in $(basename "$1"): $2"; ok=0; }; }
for want in "RADIO d0b00002020e" "RADIO d0450003000001" "RADIO d01000010" "RADIO d016000a0100" "RADIO d016000a0103" "RADIO d020000102" "RADIO d0440010000700404e504f20526164696f203100" \
            "AAP AudioManager.Connect 48 1" "media source ack /audio/source/media" "MMS Play MSC_EMU_0001" \
            "MMS NextTrack MSC_EMU_0001" "MMS SelectTrack MSC_EMU_0001 2 6" "MMS SetRandom MSC_EMU_0001 2" "MMS SetRepeat MSC_EMU_0001 3" "AAP AudioManager.Connect 1 1" \
            "MMS Pause MSC_EMU_0001" "RADIO source state 3" "RADIO d04600050300070007" "MMS PrevTrack MSC_EMU_0001" "AAP AudioManager.SetSystemProperty 12 1"; do
    check "$TMP/emu.log" "$want"
done
for want in "probe: radio 538 band DAB presets 4 stations 7 route 1 favourite true logo true signal 100" "probe: recalled SLAM!" \
            "probe: band FM station 100% NL list 4" "probe: seek 1ZWOLLE seeking false" "probe: seek down SLAM!" "probe: updating true found 8" "probe: search ended true list 9" "probe: stored true" \
            "probe: route 48 device usb playing true title Get Lucky cover true" "probe: radio paused true" "probe: next Beyond paused true true" \
            "probe: artists 3 Coldplay" "probe: album 3 Life in Technicolor 2:29" "probe: folders 3 songs 11 in folder 3" \
            "probe: picked Life in Technicolor playing true" "probe: shuffle true repeat 3" "probe: back route 1 playing false" \
            "media: source usb_audio available (msc-player:2932)" "radio: listening to brsCore" "keys: reading" "keys: 00010a0100" "probe: wheel next favourite 538" "probe: removed 7" "probe: removed empty true" "probe: wheel previous Beyond"; do
    check "$TMP/hmi.log" "$want"
done
if [ $ok = 1 ]; then echo "media-check: OK"; else echo "media-check: FAIL"; grep "^RADIO\|^MMS\|^AAP" "$TMP/emu.log"; grep "radio:\|media:\|audio:\|probe:\|qml\|QML" "$TMP/hmi.log"; exit 1; fi
