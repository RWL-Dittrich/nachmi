# ADR-0004: Control the car through the Sensor Framework D-Bus API

- **Status:** Proposed (to be confirmed by the `sysinfo` + `sensorsnap` stick run of 2026-10-29)
- **Date:** 2026-10-29
- **Area:** backend
- **Related:** `car-controls/climate-endpoints.md`, `scripts/unit/sysinfo.cmd`, `scripts/unit/sensorsnap.cmd`,
  ADR-0001, ADR-0005, ADR-0007

## Context

Update 2026-10-29 (sensorpeer prep): `ISensorServer` is not on the system bus. Clients call
`ISensorConnection.getSockAddress()` on the system bus and get a private address (`unix:path=/tmp/ovip-SensorServer…`),
then open a peer-to-peer D-Bus connection to it; `ISensorServer` lives there at `/com/contiautomotive/sensorserver`.
Same methods and signatures as below, so QtDBus (`QDBusConnection::connectToPeer`) is all our HMI needs. Each
address accepts one connection, so a client keeps it open (sensorpeer run 2026-10-29); `getSignals` over it
returned real climate values with the vendor apps running, and `nachmi-hmi` reads it since 2026-10-29.

The owner's goal is to replace the whole running vendor HMI: all vendor front-end apps disabled, the platform
services below them kept. The firmware has two tiers:

```
ovip-sys-*  apps      ClimateApplication, DriveApplication, media, phone, ...
                      one process each: QML screens + business logic together
ovip-core-* services  SensorFramework, carinfo, display-manager, window-manager, audio, diagnosis, ...
                      headless, no UI
VUC / CAN             the car
```

There is no separate vehicle back-end between an app and the car. The climate screen's business logic
(`C*FunctionLogic`) is compiled into the `ClimateApplication` binary next to its UI. It sends orders as
`setSignals` calls to the Sensor Framework (`com.contiautomotive.sensor` on the system bus), which passes CAN
frames through `/dev/vuc_can` to the vehicle micro-controller. The climate app's own D-Bus service has no setter
for temperature or fan; it only covers the status line and pre-conditioning programming.

## Decision

Disable all vendor `ovip-sys-*` front-end apps; keep the `ovip-core-*` services. Our HMI reads and commands
vehicle functions directly through the Sensor Framework: `registerFor` and `newSignalNotification` for state,
`getSignals` for snapshots, `setSignals` for orders, using the same pressed/released order pattern as the vendor
logic. The business logic of each vendor app we replace is re-implemented in our HMI.

Domains that turn out to have their own headless back-end process (candidates: `AlarmBusinessApp`,
`ovip-sys-radio-adaptor-app`) may use that back-end instead; the `sysinfo` introspection decides per domain.

## Alternatives considered

- Keep the vendor apps running with their windows hidden and use their APIs: rejected by the owner; the goal
  is to replace the running HMI, not hide it. Also, `ClimateApplication` has no D-Bus setters for the core
  controls.
- Run the vendor apps headless and script their QML API: they are Wayland clients bound to the vendor UI
  framework; not separable.
- Talk to `/dev/vuc_can` directly: bypasses the Sensor Framework's arbitration and frame handling, which every
  vendor app relies on.

## Consequences

- One generic, documented path for all vehicle functions, independent of the vendor UI.
- We re-implement each replaced app's business logic (order timing, presence checks, error handling) and carry
  the risk of getting it wrong.
- We must know the signal ids, the order → id table and each payload's byte layout per function
  (climate: being mapped, see ADR-0005).
- Risk: a wrong `setSignals` reaches the car. Writes stay disabled until each id is confirmed read-only first.

## Where to look

- `car-controls/climate-endpoints.md` §1, §2, §9
- `$NACHMI_ROOTFS/usr/bin/SensorFramework` (embedded D-Bus introspection)
- `$NACHMI_ROOTFS/usr/lib/ovip/AppFwk/Domains/libAfwSensorFwService.so`
