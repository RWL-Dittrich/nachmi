# ADR-0012: One folder per feature in the HMI's C++, vendor services behind adapters

- **Status:** Accepted
- **Date:** 2026-10-31
- **Area:** frontend
- **Related:** ADR-0007 (one HMI process), ADR-0011 (Android Auto), `notes/openauto.md` (our own Android Auto)

## Context

`newhmi/src/main.cpp` had grown to 1,260 lines: Wayland/IVI, touch, Sensor Framework reading and writing, frame
rate, Android Auto, CarPlay and the audio source in one file. QML sent commands as strings into the value map
(`carData.order = "262:1"`, `carData.projection = "hide …"`). Logic and vendor calls were mixed, and the vendor
daemons were called before our first frame: right after boot (aatest5) that can keep the screen empty.

## Decision

Ports and adapters, one folder per feature; not full domain-driven design (the domain is thin, the hard part is the
vendor services).
- `src/main.cpp` only builds the parts and hands them to QML (composition root). Screens are QML files and do not
  touch it.
- `src/shell/`: the vendor compositor (`IviShell`: window registration, surface placement, first frame),
  `FrameRate`, `DirectTouch`.
- `src/car/`: `SensorReader` (car values into `carData`), `CarOrders` (climate writes), `ClimateDecode` (pure,
  unit-tested), `StatusLineLog`.
- `src/projection/`: `ProjectionScreen` (which projection is shown and where) and the `ProjectionSource` port,
  implemented by `VendorAndroidAuto` and `VendorCarPlay`; our own `nachmi-aa` will be another source.
- QML gets typed objects for commands (`carOrders.send(id, v)`, `frameRate.animating`, `projection.show()`); car
  values stay in the `carData` map.
- Vendor daemons are called only after our first frame and only once they are on the bus (never D-Bus-activated).

## Alternatives considered

- Full domain-driven design (aggregates, repositories, domain events): ceremony around a thin domain.
- CMake: the car build links against the firmware with a hand-checked ABI and has no Qt CMake package; the build
  scripts now compile every source and run moc on every header with `Q_OBJECT`, which is all that was missing.
- One typed `Q_PROPERTY` per car value: about 17 properties of boilerplate for what a value map does.

## Consequences

- New hardware or vendor services become a class in their folder; screens never need C++ changes for layout.
- Log line formats are unchanged (tests and nachmi.cmd depend on them).
- Function-local statics remain the rule for globals in the car build (global constructors do not run there; see
  `openauto/cross/glibc-compat.c` for the cause and a fix that could be adopted).

## Where to look

`newhmi/src/main.cpp`, `newhmi/src/*/`, `newhmi/README.md` "Code structure".
