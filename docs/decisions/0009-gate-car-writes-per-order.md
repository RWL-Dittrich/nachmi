# ADR-0009: Send climate orders like a physical key, allowed per order id and off by default

- **Status:** Proposed (until the first write test on the car); "off by default" superseded by ADR-0020
- **Date:** 2026-10-30
- **Area:** backend
- **Related:** ADR-0004 (Sensor Framework, writes still untested), `car-controls/climate-endpoints.md` §2.2,
  `newhmi/src/main.cpp` (`sendOrder`), `scripts/unit/nachmi.cmd`

## Context

Our HMI reads the car through the Sensor Framework; its buttons did nothing. The vendor climate app's writers
(`CAirFlowFunctionLogic::writeToSensor`, `CAutoMonoFunctionLogic::writeToSensorClimAutoRequestValue`,
`CAirRecyclingFunctionLogic`, `CTemperatureFunctionLogic::writeToSensor`, …) each send one record
`setSignals([{order id, 0, [value]}])` and pass the screen's value straight through: 1 on finger down, 0 on finger
up. Nothing in the vendor logic holds, repeats or times a press; at start-up it writes 0 to every order. Nothing
has ever been written to the car from our side, and a wrong or stuck write reaches the real vehicle.

## Decision

Our buttons send the same records, the same way: `{id, 0, [1]}` on press, `{id, 0, [0]}` on release or touch
cancel. Writes are **off unless `NACHMI_WRITES` names the order ids** (`262`, `262,265`, or `all`), which
`nachmi.cmd` takes from an optional `nachmi/writes` file on the stick. Guards in `main.cpp`: only the 13 decoded
order ids (253, 254, 257–262, 265, 266, 270, 279, 280) and values 0/1 are accepted; a press not released within 2 s is
released automatically; pressed orders are released on exit; every order is logged (`sent`, `not sent`,
`failed`). A button counts as implemented (no "NOT IMPLEMENTED" caption) only while its id is allowed.

## Alternatives considered

- A single on/off switch for all writes: the first test should move exactly one function the owner can see
  and undo (recirculation), not every button at once.
- Writes always on once decoded: no way back without a new build if one order misbehaves.
- Toggle semantics (send the desired state): not what the vendor does; the car's climate ECU expects key edges.

## Consequences

- The first car test can enable one order (`echo 262 > F:\nachmi\writes`) and compare the car's own state
  (signal 649) before and after; the log shows every edge sent.
- More ids are enabled by editing one file on the stick, no rebuild.
- Still open: temperature/fan "set level" orders (272, 274, 275), which compute values; the OFF button (278)
  only exists on some codings. Not wired. Seat heating (279 right, 280 left) passes 1/0 through like the rest
  and is wired (side columns, 2026-10-30).
- Accept this ADR (and ADR-0004) after the first write behaves as expected on the car.

## Where to look

`newhmi/src/main.cpp` (`kOrderIds`, `sendOrder`, `onCarDataWritten`), `newhmi/qml/components/HmiButton.qml`
(`order`), `newhmi/qml/main.qml` (`canWrite`, `sendOrder`), `scripts/unit/nachmi.cmd` (`nachmi/writes`),
`newhmi/test/climate-check.sh` (writes checked against a fake Sensor Framework).
