# ADR-0007: Build our HMI as one process (modular monolith); keep the rear camera and third-party stacks separate

- **Status:** Accepted
- **Date:** 2026-10-29
- **Area:** frontend
- **Related:** ADR-0001, ADR-0002, ADR-0003, ADR-0004, `notes/hardware.md`

## Context

The vendor HMI is ~26 separate Qt/QML processes (one per app), each with its own systemd unit, watchdog and
crash-recovery strategy, plus a UI framework (master/app process, surface manager) to coordinate them. That
split serves a carmaker: crash isolation, staged boot, many suppliers (TomTom, Cinemo, Apple, Google, speech),
one firmware for many brands and variants, separate updates. It costs RAM (one QML engine, scene graph and GL
context per app; ~1.1 of 2 GiB in use at idle), boot CPU (dbus-daemon at 50 % right after boot) and a lot of
plumbing. Our HMI has one owner, one car, no variants and no supplier boundaries; the rootfs has ~70 MiB free.

## Decision

Our own UI is **one Qt 5.5 process** made of internal modules (home, climate, media UI, settings, …) that share
one QML engine and talk to the car through the Sensor Framework (ADR-0004). It runs under its own systemd unit
with a watchdog and automatic restart; the vendor HMI stays installed as the fallback (ADR-0001).
Kept **outside** our process:
- **Rear camera:** stays on the vendor path (`parkaid` draws through the compositor itself), so reversing works
  even if our process is down.
- **Third-party stacks** (Android Auto/CarPlay, navigation engine, media decoding): separate processes we only
  talk to. We do not write them and they are the likeliest to crash.

## Alternatives considered

- Copy the vendor model (one process per app + a UI framework): crash isolation we can get more cheaply with
  systemd restart, at several times the RAM, boot time and code.
- Everything in one process, including camera and projection: one crash would take down reversing and
  projection with it.

## Consequences

- Less RAM and CPU than the vendor HMI, faster start, one codebase.
- A bug in any of our modules restarts the whole UI (accepted; systemd restarts it, camera unaffected).
- Long-running work (map rendering, decoding) must stay off the GUI thread or in separate processes.
- Follow-up: module layout of the app; watchdog/restart unit; how our process hands the screen to the rear
  camera and projection surfaces (IVI surface ids, see `notes/qmlrun-build.md`).

## Where to look

- `tools-src/qmlrun/` (first client against the firmware's Qt, IVI registration)
- `$NACHMI_ROOTFS/etc/systemd/system/ovip-*.service` (vendor per-app units, for comparison)
