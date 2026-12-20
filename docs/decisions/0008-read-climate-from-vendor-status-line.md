# ADR-0008: Read climate state from the vendor climate app's status line (interim)

- **Status:** Deprecated (car run `nachmi2`, 2026-10-29: the values were all correct, but the vendor climate
  widget stayed on top of our HMI. The climate app is stopped again; see ADR-0004 and the Sensor Framework peer
  connection in `car-controls/climate-endpoints.md` §2)
- **Date:** 2026-10-29
- **Area:** backend
- **Related:** ADR-0004, `car-controls/climate-endpoints.md` §2–3, stick runs `sensorsnap` and `nachmi1` of 2026-10-29

## Context

Our HMI ran on the car for the first time, with every value shown as `--`. The `sensorsnap` run showed that the
Sensor Framework has no `ISensorServer` object on D-Bus at all: `/com/contiautomotive/sensor` only offers
`ISensorConnection.getSockAddress()` / `getGNSSSockAddress()` / `getSNSSockAddress()`, so signal reads and
writes go over a private socket protocol that is not reverse-engineered yet. The same run read the climate
status line (`com.ovip.hmi.ClimateService` `/OClimateHMIService` `getStructuredata`) without problems. That
service belongs to the vendor climate app (`ovip-sys-veh-climate.service`), which `nachmi.cmd` used to stop.

## Decision

Until our HMI talks to the Sensor Framework itself, keep `ovip-sys-veh-climate.service` running while our HMI
runs and read the climate state from its status line, read-only. `nachmi-hmi` polls `getStructuredata` once a
second and exposes the fields to QML as the `climate` object; the side columns, the Home tile and the Climate
screen bind to it. Controls stay "Not implemented": nothing is written to the car.

## Alternatives considered

- Sensor Framework socket client: the right end state (ADR-0004), but the socket protocol is unknown; it needs a
  reverse-engineering pass on `libAfwSensorFwService.so` first.
- Link the vendor client library (`libAfwSensorFwService.so` / `ClimateApi` QML): pulls in the vendor UI
  framework chain (`notes/qmlrun-build.md`), against ADR-0007's single small process.
- Subscribe to `sgnClimateDataNotification` instead of polling: needs Qt 5.5 `moc`, which our build does not
  have yet; polling once a second is cheap and lags by at most 1 s.

## Consequences

- Climate values on screen now, with no new reverse-engineering and no writes to the car.
- One vendor app keeps running during our HMI. It is not shown on screen as far as we know (it registers no
  wl_ivi id); not yet confirmed on the car. If it fails while SurfaceManager is stopped, its `OnFailure=recovery@`
  handler runs, and our HMI shows `--` again.
- Only what the status line carries: driver/passenger set temperature, fan, distribution, AUTO, A/C, A/C MAX,
  recirculation, seat levels, air-quality levels. No outside or cabin temperature.
- Follow-up: replace with the Sensor Framework client (ADR-0004) and stop the climate app again.

## Where to look

`newhmi/src/main.cpp` (`pollClimate`), `newhmi/qml/main.qml` (`car` and derived state),
`newhmi/qml/modules/Climate.qml`, `scripts/unit/nachmi.cmd` (unit selection).
