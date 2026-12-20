# ADR-0003: Keep navigation out of scope and disable navapp once our HMI runs

- **Status:** Accepted
- **Date:** 2026-10-29
- **Area:** frontend
- **Related:** `notes/display-framerate.md` (navapp failures), ADR-0001

## Context

Navigation is the vendor's TomTom stack: `navkit.service` (engine), `genkit.service` (glue) and
`navapp.service` (the screen). It is a large, separate piece of UI. In both HMI-stopping test runs navapp did
not exit within its 10 s stop timeout, was killed, and counted as a crash toward the vendor recovery
(crash 4 = `DEL_PERS_APP_DATA`).

## Decision

Navigation is out of scope for now. Eventually it will be replaced by our own solution. Once our HMI is up and
running, navapp is disabled together with the rest of the vendor HMI. Test scripts are not changed to protect
navapp.

## Alternatives considered

- Embed or keep showing navapp's screen inside our HMI: ties our UI to the vendor's surface layout and keeps
  a component we plan to replace.
- Change the stop scripts to leave navapp running: dropped by the owner; not worth the effort for test runs.

## Consequences

- Our HMI design does not need to host the vendor navigation screen.
- Accepted risk: every script that stops the vendor HMI adds a navapp crash. After 4 consecutive ignition
  cycles with a crash, the vendor recovery deletes navapp's saved data (settings/destinations; exact scope
  not checked). A clean ignition cycle resets the count.
- Follow-up: own navigation solution, later.

## Where to look

- `$NACHMI_ROOTFS/etc/systemd/system/{navapp,navkit,genkit}.service`
- `notes/qmlrun-build.md` (NHM crash counting and recovery strategies)
