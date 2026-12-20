# ADR-0017: Start our HMI at boot instead of the vendor HMI, through a boot flag and drop-ins on the vendor units

- **Status:** Proposed
- **Date:** 2026-11-01
- **Area:** infra
- **Related:** ADR-0001 (vendor app with fallback; this replaces its install location), ADR-0006, ADR-0011,
  `bootstart/README.md`

## Context

Our HMI runs only from the stick (`scripts/unit/nachmi.cmd`) after the vendor HMI has booted, and an ignition
cycle undoes it. The owner wants it as the default at power-on, without the vendor HMI starting first. The NAC
cold-boots on every start. The loader (`nacap-loader.service`) is in `multi-user.target`, which systemd reaches only
after `focussed.target` (the vendor HMI master), so it starts too late to keep the vendor HMI from starting. The
rootfs is read-only and has about 70 MiB free; `/Data/mnt-wt` is writable and persistent. systemd is version 204.

## Decision

A oneshot `nachmi-gate.service`, ordered before every vendor HMI unit, creates `/run/nachmi/takeover` when autostart
is on, the installed HMI checks out and fewer than 2 boots in a row failed. A drop-in on each vendor HMI unit
(Wayland clients and SurfaceManager; not the staged boot, which also starts non-HMI units) adds `After=nachmi-gate.service` and
`ConditionPathExists=!/run/nachmi/takeover`, so systemd skips them while the flag exists. `nachmi.service` runs our
HMI from `/Data/mnt-wt/nachmi/current/`. The way back removes the flag and starts the vendor units. Only the unit files
and drop-ins go on the rootfs. Phase 0 first records a normal vendor boot (`nachmi-bootcap.service`) to find what the
vendor HMI does only at boot.

## Alternatives considered

- Take over after the vendor boot, from the loader (no rootfs change): the vendor HMI shows for about 30 s at every
  start; the owner does not want that.
- The vendor's `/run/prohibit_service_start`: it also stops 197 other units (`dbus`, `bluetooth`, `mms`).
- `systemctl mask --runtime` from a late unit: it does not cancel jobs already queued in the boot transaction.
- Binaries under `/usr/bin/ovip/` (ADR-0001): rootfs remount on every update and little free space.

## Consequences

- The vendor HMI stays installed and boots as before whenever the flag is missing (gate fails, autostart off,
  2 bad boots), because the flag lives in tmpfs.
- The vendor boot goes on past the focussed phase only when the vendor internal app writes
  `/tmp/uifwk.internalapp.runup_complete` (a path unit, then the LUC manager); our runner writes it after our first
  frame, else a backup timer would start the rest only at 50 s.
- Our HMI must do the vendor HMI's boot-only jobs itself: NSM panel on (`HmiSessionState` 3) and shutdown client,
  the Android Auto and CarPlay daemon set-up, and whatever the capture shows.
- Nobody shows the reverse camera until our first frame (the vendor's way needs SurfaceManager).
- One rootfs change, documented and reversible by an uninstall script.

## Where to look

- `bootstart/` (README, unit files, scripts, dry run)
- `notes/hmi-power-off.md`, `notes/projection.md` (boot-only jobs)
