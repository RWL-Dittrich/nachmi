# ADR-0020: Allow the owner's car writes by default in the build; `none` turns them off

- **Status:** Accepted
- **Date:** 2026-12-20
- **Area:** backend
- **Related:** ADR-0009 (writes per order id; its "off by default" is superseded here), ADR-0018

## Context

ADR-0009 made every write to the car opt-in: nothing is sent unless a `writes` file on the stick (`conf/writes` on
the unit) lists the order ids. Since then the owner's car has run with 52 ids (13 climate orders, 39 car settings)
from 2026-11-26 on, unchanged since 2026-12-16. Releases (GitHub, `ssh-install.sh`) carry no settings files, so an
install from a release sends nothing and the buttons show "NOT IMPLEMENTED" until a `writes` file is made by hand.

## Decision

When `NACHMI_WRITES` is unset or empty, the HMI allows the 52 ids the owner's car uses, plus 120 (the automatic
high beam key, added the same day) (`main.cpp`). A `writes`
file still decides when present: ids, `all`, or `none` (nothing sent). `nachmi.cmd` and `run.sh` pass `none` on,
and a file with anything else now also counts as `none` (before, it meant the then-empty default). The guards of
ADR-0009 stay: `CarOrders` and `VehicleSettings` accept only the ids they know, values are range-checked, presses
are released after 2 s and on exit, and every order is logged.

## Alternatives considered

- An example `writes` file in the repo, still off by default: safe for other cars, but every install needs a
  manual step the owner does not want.
- The 52 ids as `nachmi/writes` in the release zip: on for releases only; a stick or SSH install from the source
  would still need the file, so two places to keep the same list.

## Consequences

- An install with no `writes` file (every release, SSH installs that keep no settings) sends to the car at once.
  The ids are tested only on the owner's 2020 e-208 (README: work in progress); other cars should start with
  `none` or a short list. This is a safety trade-off the owner chose.
- An empty `writes` file used to mean "none"; it now means the default. To switch off, write `none`.
- A changed list needs a new build, or a `writes` file for one car.

## Where to look

`newhmi/src/main.cpp` (the default list), `newhmi/src/car/CarOrders.cpp` (`kOrderIds`),
`newhmi/src/car/VehicleSettings.cpp` (`kSettings`), `scripts/unit/nachmi.cmd`, `bootstart/run.sh`.
