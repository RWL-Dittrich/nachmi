# ADR-0016: Google Maps EV routing from an e-208 energy model built on the Ford model's layout

- **Status:** Proposed
- **Date:** 2026-11-01
- **Area:** frontend
- **Related:** ADR-0011, `notes/projection-vehicle-data.md` §3.3, §10 and §11, `notes/car-data-wanted.md` 18

## Context

Google Maps in Android Auto plans EV routes (battery on arrival, charging stops) when the head unit sends an energy
model as sensor 23. The format is undocumented. The only open implementation, aa-proxy-rs, sends a model captured from
a Ford with only the battery part (energy, usable capacity, outside temperature) changed; its author reports correct
estimates on their own car. The curve fields are undocumented, but their meaning can be inferred from the Ford's values. The Ford
file is in a GPL-2.0-only project; nachmi-aa is GPLv3 (openauto). The owner wants EV routing (2026-11-01).

## Decision

Send an e-208 model with the Ford model's exact layout, and keep the Ford file out of our tree.

- aasdk gets sensor 23 through `aasdk/` (our fork, branch `nachmi`, a submodule): a fresh proto that declares only the battery fields;
  everything else in the model stays protobuf unknown fields and is passed on unchanged.
- nachmi-aa announces sensor 23 only when `ev-model.bin` is next to it, and sends the model with capacity 46 kWh,
  energy = SoC x capacity and the outside temperature from our HMI's state file, again when SoC or temperature change.
- `scripts/fetch-ev-model.sh` downloads the Ford file (pinned commit, checksum) to `work/`, and
  `scripts/make-ev-model.py` replaces its values with the e-208's: road load, drivetrain losses, auxiliary power by
  temperature, DC charging curve and charging loss (meanings inferred, `notes/projection-vehicle-data.md` §11). The
  charge time tables stay the Ford's: with ours, Maps planned nonsense stops (car test, §13).
  `stick-push.sh` puts the result on the stick. Removing it from the stick turns EV routing off.

## Alternatives considered

- **No EV routing until a better curve exists:** the owner wants the feature now, and nothing points to a better
  curve becoming available.
- **The Ford curves unchanged (aa-proxy-rs's way):** works for its author, but an F-150 uses about twice the energy
  per km and charges at twice the power: arrival estimates would be far off.
- **Battery part only, no curves:** smaller, and no third-party data, but Maps probably ignores a model without
  curves. It cannot be tested without the car, and a car run is too expensive for a likely miss.
- **Copy the Ford file (or aa-proxy's `.proto`) into nachmi-aa:** simplest, but it mixes GPL-2.0-only material into a
  GPLv3 program.

## Consequences

- Maps shows battery on arrival and plans charging stops with our model (car, 2026-11-01: Winterberg, one stop
  11 → 63 %, arrival 15 %).
- Maps plans with e-208 figures (about 14 kWh/100 km at 90 km/h, 21 at 120), as far as our reading of the fields is
  right; a wrong reading most likely shows as odd estimates.
- Undocumented and unofficial: a Maps update can stop it. Nothing else in Android Auto depends on it.
- CarPlay is not affected (Apple Maps EV routing is not possible on this unit, `notes/projection-vehicle-data.md` §4.3).
- Charging times shown by Maps come from the Ford's tables, so they are only roughly right for an e-208.
- Follow-up: confirm the pack (46 kWh usable); compare Maps's arrival estimate with the car on a real trip and tune
  the script's constants.

## Where to look

`aasdk/` (our fork, branch `nachmi`, a submodule), `scripts/make-ev-model.py`, `tools-src/nachmi-aa/openauto/src/autoapp/Service/Sensor/SensorService.cpp`
(`fillFeatures`, `sendCarData`), `scripts/fetch-ev-model.sh`, `newhmi/test/ev-check.sh`.
