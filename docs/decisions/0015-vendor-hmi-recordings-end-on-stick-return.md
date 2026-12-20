# ADR-0015: Recordings on the vendor HMI run while the stick is out and end when it comes back

- **Status:** Accepted
- **Date:** 2026-10-31
- **Area:** infra
- **Related:** ADR-0006 (dry-run unit scripts), `scripts/unit/radiorec.cmd`, `scripts/unit/sensorlog.cmd`

## Context

Some unit scripts record what the car or the vendor HMI does while the owner operates the vendor HMI (climate
signals, the radio's D-Bus traffic). `sensorlog.cmd` recorded for a fixed 5 minutes, so the owner had to sit and
wait for the end even after doing everything in a minute. The owner does not want to wait on a timer
(2026-10-31). `radiorec.cmd` already ended its recording by pulling the stick and plugging it back in, and that
worked on the car.

## Decision

Every script that records while the owner uses the vendor HMI works this way: after **1 long blink**, the owner
pulls the stick, does the steps, and plugs the stick back in. Plugging it back in ends the recording; the script
saves the results and gives **5 quick blinks**. The owner decides how long a recording lasts, never a timer.

How it works in each script:
- Everything the recording needs is copied to `/tmp` first; the log is written in `/tmp`.
- A first copy of the log goes to the stick, then the stick is remounted read-only and the long blink is given.
- The script polls every 2 s: the stick is "gone" when its block device is gone; it is "back" when a vfat mount
  has the script's own `<name>.done` file and a block device.
- Safety limits: a stick never pulled records up to 30 min, then saves to it; a dry run (no block device,
  ADR-0006) records 60 s; a stick still out after the limit is waited for 30 more min, then 2 slow blinks.

## Alternatives considered

- A fixed recording time: the owner waits for the slowest case every time; rejected by the owner.
- A tap or key on the unit to stop: the vendor HMI owns the screen and keys while it records.
- A stop file (`nacap-stop`) on a second insertion: stops the loader itself, not the script.

## Consequences

- A recording takes as long as the steps, no waiting.
- The stick has to come back to the same unit before it sleeps; otherwise the recording is lost from `/tmp`.
  The first copy of the log on the stick shows that it started.
- A `.persistent.cmd` on the same stick (`nachmi`) does not run again when the stick comes back: the loader is
  busy with the recording, and the stick returns as the same device and mount point (seen in every
  `radiorec` run). If it ever came back under another mount point, `nachmi` would start again after the save.
- The pull/return path cannot be dry-run (no block device in the chroot); only the fixed 60 s path can.

## Where to look

`scripts/unit/radiorec.cmd` and `scripts/unit/sensorlog.cmd`: `stick_gone`, `stick_back` and the loop after the
long blink. Owner steps for each in its header.
