#!/bin/sh
# The 50 fps our HMI asks for must survive the vendor's own frame-rate script (src/shell/FrameRate.cpp; car
# 2026-11-20..23: the script's run at the end of the boot put Android Auto back at 25 fps). Runs the vendor script
# from the firmware tree on a list file of its own, with stand-ins for xs-output-control and the DLT pipe, on the
# commands FrameRate.cpp holds. Needs $NACHMI_ROOTFS (source env.sh); without it the check says so and passes.
D=$(cd "$(dirname "$0")" && pwd)
V=${NACHMI_ROOTFS:-/nonexistent}/usr/bin/ovip-sys-framerate-reduction.sh
[ -f "$V" ] || { echo "framerate-check: OK (skipped: no firmware tree)"; exit 0; }
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
mkdir "$TMP/bin"
printf '#!/bin/sh\necho "$4" >>%s/set\n' "$TMP" >"$TMP/bin/xs-output-control"
printf '#!/bin/sh\ncat >/dev/null\n' >"$TMP/bin/dlt-adaptor-stdin"
chmod +x "$TMP/bin/"*
sed "s|/run/framerate-reduction.txt|$TMP/list|g" "$V" >"$TMP/vendor.sh"
# our commands, as written in the source, on the same stand-ins
ours() { grep -o "\"$1[^\"]*\"" "$D/../src/shell/FrameRate.cpp" | head -1 | tr -d '"' \
    | sed "s|/run/framerate-reduction.txt|$TMP/list|g; s|/usr/bin/ovip-sys-framerate-reduction.sh|sh $TMP/vendor.sh|; s|/usr/bin/xs-output-control|xs-output-control|"; }
FAST=$(ours "echo nachmi-aap-hd"); SLOW=$(ours "/usr/bin/ovip-sys-framerate-reduction.sh nachmi-aap-hd end")
export PATH="$TMP/bin:$PATH"
last() { tail -1 "$TMP/set"; }
ok=1
want() { [ "$(last)" = "$1" ] || { echo "$2: interval $(last), want $1"; ok=0; }; }
[ -n "$FAST" ] && [ -n "$SLOW" ] || { echo "commands not found in FrameRate.cpp"; ok=0; }
sh -c "$FAST";                              want 1 "fast"
sh "$TMP/vendor.sh" system-startup end;     want 1 "fast, then the vendor's end of boot"
sh "$TMP/vendor.sh" speech begin; sh "$TMP/vendor.sh" speech end; want 1 "fast, then the vendor's speech"
sh -c "$SLOW";                              want 2 "slow"
sh -c "$FAST"; sh "$TMP/vendor.sh" nachmi end; want 2 "fast, then run.sh's reset at our exit"
if [ $ok = 1 ]; then echo "framerate-check: OK"; else echo "framerate-check: FAIL"; cat "$TMP/list" 2>/dev/null; exit 1; fi
