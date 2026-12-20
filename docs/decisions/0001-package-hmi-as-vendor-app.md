# ADR-0001: Package the replacement HMI as a vendor-style app with the original UI as fallback

- **Status:** Accepted
- **Date:** 2026-10-28
- **Area:** infra
- **Related:** `CLAUDE.md` (goal), `AGENTS.md` §2 "The app pattern" and §6

## Context

The centre display of the e-208 NAC unit runs a Qt 5.5/QML HMI made of many small vendor apps on a Wayland
compositor, each started by an `ovip-*.service` unit. The root filesystem is read-only at runtime, and the
unit is the owner's daily car, so a broken HMI must never leave the car without its screen.

## Decision

Build the replacement HMI as one more vendor-style app: a binary under `/usr/bin/ovip/<Category>/`, resources
under `/usr/share/ovip/`, and its own systemd unit next to the existing `ovip-*.service` files. The original
HMI stays installed so the unit can switch back to it.

## Alternatives considered

- Replace the vendor HMI binaries in place: no way back without reflashing if our build fails at boot.
- Run as a standalone overlay outside systemd: no lifecycle, watchdog or start ordering, and it fights the
  vendor apps for the screen.

## Consequences

- The vendor UI stays as a fallback; switching is a unit-level change.
- We must follow the vendor conventions (unit layout, D-Bus naming, compositor IVI registration).
- Follow-up: define the switch-over mechanism (which units to stop/disable, how to revert) before anything
  runs at boot.

## Where to look

- `AGENTS.md` §2 and §6
- `$NACHMI_ROOTFS/etc/systemd/system/ovip-*.service`
- `tools-src/qmlrun/` (first client built against the firmware's own Qt)
