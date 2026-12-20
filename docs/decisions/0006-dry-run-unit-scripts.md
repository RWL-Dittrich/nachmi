# ADR-0006: Dry-run every unit script in a firmware chroot before it goes on the stick

- **Status:** Accepted
- **Date:** 2026-10-29
- **Area:** pipelines
- **Related:** `how-to-interact-with-unit.md` §2, fpsbench run 1 (`work/stick-archive/2026-10-29-fpsbench1/`)

## Context

Each unit test costs a trip to the car. fpsbench run 1 aborted on the unit because the BusyBox 1.21.1 `ash`
has no `command` builtin, and `busybox sh -n` (syntax only) had passed. The same BusyBox's `grep -x` only
matches together with `-F`. Both were invisible without running the script against the firmware's own tools.

## Decision

Before a `.cmd` script is copied to the stick, run it end to end in a qemu-user chroot of `$NACHMI_ROOTFS`
(overlayfs, private mount namespace) with stubs for the unit-only services (`systemctl`, `dbus-send`,
`xs-output-control`, the target process). Then copy it to the stick and verify the MD5.

## Alternatives considered

- `busybox sh -n` only: misses missing builtins, applet behaviour and runtime errors.
- Test on the unit directly: one car trip per bug.

## Consequences

- Caught three bugs before they reached the car (`command`, `grep -qx`, a comment swallowing a line).
- The stubs only model the vendor services; real D-Bus replies and unit timing are still first seen on the unit.
- The harness is `scripts/unit-dryrun.sh` (stubs directory + optional stand-in process).

## Where to look

- `scripts/unit-dryrun.sh`
- `how-to-interact-with-unit.md` §2 (BusyBox gotchas)
- `scripts/unit/fpsbench.cmd`, `scripts/unit/climdump.cmd`
