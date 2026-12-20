# ADR-0005: Map vehicle signals from a read-only memory dump, not a guided button session

- **Status:** Accepted
- **Date:** 2026-10-29
- **Area:** infra
- **Related:** `car-controls/climate-endpoints.md` §2.1, ADR-0004

## Context

The climate app's order → signal-id tables are filled at runtime, so static analysis of the binary could not
recover the write side. The first plan was a guided session where the owner presses every climate control on
cue while a script records the signals. The owner rejected that as too much clicking. `ClimateApplication` is
a fixed-address executable (base `0x8000`), so its global tables sit at known addresses.

## Decision

A USB script (`climdump.cmd`) copies the climate app's own writable memory (exe data/bss, heap, anonymous
mappings) from `/proc/<pid>/mem`. In the same run it takes one `getSignals` snapshot of the ids the app
registers, plus the app's decoded status line (`getStructuredata`). The tables are then walked offline, and
raw payload bytes are matched against the decoded values from the same moment.

## Alternatives considered

- Guided button session with on-screen cues: many presses per control; rejected by the owner.
- On-screen prompts drawn over the running HMI: not yet possible (IVI overlay unproven).
- Live D-Bus capture of `setSignals`: the unit has no `dbus-monitor` and D-Bus 1.8.13 has no `BecomeMonitor`;
  would need our own eavesdropping tool and may be blocked by bus policy.

## Consequences

- No user interaction; one stick run of about a minute; nothing on the unit is stopped or written.
- Reading `/proc/<pid>/mem` does not pause the process. Device (GPU) and library mappings are skipped.
- A single snapshot may not pin down every payload byte; a second snapshot with one setting changed may
  still be needed.
- Follow-up: the offline QMap walker for the dump.

## Where to look

- `scripts/unit/climdump.cmd`
- `car-controls/climate-endpoints.md` §2.1
