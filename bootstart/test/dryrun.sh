#!/bin/bash
# Dry runs of bootstart/ in the firmware chroot (ADR-0006), each a sequence of checked steps:
#   sequence.cmd       phase 0, boot capture: install, capture (dbuslog has no bus there and exits), count-down,
#                      keep-5, shutdown mid-capture, collect, uninstall
#   boot-sequence.cmd  phase 2, early start: vendor-units.sh on the firmware's units, gate decisions, run.sh with a
#                      fake HMI (Restore, crashes, no window, power-off)
#   install-sequence.cmd  phase 3: install, reinstall, gate, nachmi.cmd's refusal, off while running, on, rollback,
#                      logs, uninstall
# systemctl, systemd-analyze, dbus-send, the frame-rate script are stubs (test/stubs). Fails if any check fails.
# Needs sudo and binfmt qemu-arm, like scripts/unit-dryrun.sh.
set -euo pipefail
B=$(cd "$(dirname "$0")/.." && pwd)
ROOT=$(cd "$B/.." && pwd)
DBUSLOG=$ROOT/tools-src/dbuslog/build/dbuslog
[ -f "$DBUSLOG" ] || sh "$ROOT/tools-src/dbuslog/build.sh" >/dev/null
sh "$ROOT/tools-src/nachmi-cam/build.sh" >/dev/null  # the camera library goes on the fake stick as on the real one

S=$(mktemp -d)
cp "$B"/bootcap-*.cmd "$S/"
mkdir "$S/nachmi-boot"
cp "$B/bootcap.sh" "$DBUSLOG" "$B/unit/nachmi-bootcap.service" "$B/gate.sh" "$B/run.sh" "$B/vendor-units.sh" \
   "$B/test/fake-hmi.sh" "$B/test/fake-aa.sh" "$B"/unit/nachmi-gate.service "$B"/unit/nachmi.service "$B"/unit/dropin-*.conf \
   "$ROOT/tools-src/nachmi-cam/build/nachmi-cam.so" "$S/nachmi-boot/"
echo 2 >"$S/nachmi-boot/boots"
echo on >"$S/nachmi-boot/autostart"
# phase 3: the stick as bootstart/stick-push.sh nachmi-install leaves it (the fake HMI in place of the real one)
cp "$B"/nachmi-*.cmd "$S/"; cp "$ROOT/scripts/unit/nachmi.cmd" "$S/nachmi.cmd"
mkdir -p "$S/nachmi/hmi/qml"; cp "$B/test/fake-hmi.sh" "$S/nachmi/hmi/nachmi-hmi"; echo "import QtQuick 2.5" >"$S/nachmi/hmi/qml/main.qml"
echo 262 >"$S/nachmi/writes"; touch "$S/nachmi/media" "$S/nachmi/keep-running"

# All three at once (each has its own fake stick and overlay), about a third of the time; or only the ones named:
# bootstart/test/dryrun.sh boot install
want="${*:-sequence boot install}"
one() {  # $1 sequence (a file in test/, or a part made below), $2 its log name; prints the result, exits 1 on a failure
    f=$B/test/$1.cmd; [ -f "$f" ] || f=$PARTS/$1.cmd
    OUT=$(DRYRUN_STICK=$S "$ROOT/scripts/unit-dryrun.sh" "$f" "$B/test/stubs" 2>&1)
    STICK=$(echo "$OUT" | sed -n 's/^fake stick: //p')
    echo "--- $1"
    if [ ! -f "$STICK/$2.log" ]; then echo "$OUT"; echo "FAIL: no $2.log"; return 1; fi
    grep -E "^(PASS|FAIL)" "$STICK/$2.log"
    if ! grep -q "=== sequence done" "$STICK/$2.log"; then cat "$STICK/$2.log"; echo "FAIL: $1 did not finish"; return 1
    elif grep -q "^FAIL" "$STICK/$2.log"; then echo "--- logs: $STICK"; return 1
    else echo "$1: $(grep -c '^PASS' "$STICK/$2.log") checks passed"; sudo rm -rf "$(dirname "$STICK")"
    fi
}
# boot-sequence.cmd is the long one (150 s in one piece, most of it the fake HMI's waits): it runs as BOOT_PARTS parts
# side by side, each with the file's head (to the first "# --- " line) and a run of its sections. Every section
# starts from `fresh`, so none needs the one before it.
PARTS=$(mktemp -d)
BOOT_PARTS=5
awk -v n=$BOOT_PARTS -v dir="$PARTS" '
    /^# --- / { if (!sections) headlen = NR - 1; sections++ }
    { line[NR] = $0; sec[NR] = sections }
    END {
        for (i = 1; i <= NR; i++) {
            if (line[i] ~ /^echo "=== sequence done"/) continue
            for (p = 0; p < n; p++)
                if (i <= headlen || int((sec[i] - 1) * n / sections) == p) print line[i] >(dir "/boot-sequence-" p + 1 ".cmd")
        }
        for (p = 1; p <= n; p++) print "echo \"=== sequence done\"" >(dir "/boot-sequence-" p ".cmd")
    }' "$B/test/boot-sequence.cmd"
pids=""
seqs="sequence:sequence:SEQ install:install-sequence:INSTSEQ"
for p in $(seq 1 $BOOT_PARTS); do seqs="$seqs boot:boot-sequence-$p:BOOTSEQ"; done
for seq in $seqs; do
    key=${seq%%:*}; rest=${seq#*:}
    case " $want " in *" $key "*) ;; *) continue ;; esac
    one "${rest%%:*}" "${rest##*:}" >"$S.${rest%%:*}" 2>&1 & pids="$pids $!:${rest%%:*}"
done
fail=0
for p in $pids; do wait "${p%%:*}" || fail=1; cat "$S.${p##*:}"; rm -f "$S.${p##*:}"; done
rm -rf "$S" "$PARTS"
exit $fail
