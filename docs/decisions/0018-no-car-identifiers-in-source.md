# ADR-0018: No values that identify the car or a phone in the source

- **Status:** Accepted
- **Date:** 2026-11-19
- **Area:** frontend
- **Related:** ADR-0017 (early start, which made the HMI send the vendor apps' boot set-up itself)

## Context

The workspace became a git repository meant to be public. The owner wants no data gathered from the car in it.
Until now the boot set-up for Android Auto and CarPlay had this car's Bluetooth address, CarPlay display UUID and
Android Auto vehicle id written in, and tests and the emulator used a phone's Bluetooth address, a recorded GPS
position, a phone number and the odometer reading.

## Decision

Values that identify this car or a phone are not in the source. The HMI reads the car's own values on the unit at
run time; tests and the emulator use made-up values.

- Car Bluetooth address: the MAC of the `conti_pan` interface (the car logs show it is the Bluetooth address on
  every boot; nachmi-aa already read it there). While the interface is not up, the calls that carry the address wait.
- CarPlay display UUID and Android Auto vehicle id: where the unit keeps the vendor's own is not known, so ours are
  made once per unit and kept in the HMI's state folder.
- Protocol bytes learned from recordings (radio frames, the boot call lists, model names, the emulator's climate
  preset) stay: they are how the code talks to the vendor services and identify nothing.

## Alternatives considered

- An untracked local file with the car's values, copied to the unit by the stick scripts: predictable, but every
  car needs its own file made by hand. The owner chose reading from the unit.
- Leaving the car's values in a public repo: rejected by the owner.

## Consequences

- The source works on another unit of the same kind without edits.
- A phone sees a new car once (new vehicle id and display UUID), until the vendor's own values can be read.
- Laptop checks that reach these calls set `NACHMI_BTADDR` to a made-up address.
- Follow-up: confirm on the car that `conti_pan` is up when the early start sends its calls, and find where the unit
  keeps the vendor's UUID and vehicle id.

## Where to look

`newhmi/src/projection/VendorBootConfig.{h,cpp}` (`carBluetoothAddress`, `whenCarBluetoothKnown`,
`carPlayDisplayUuid`, `androidAutoVehicleId`), their users in `VendorAndroidAuto.cpp` and `VendorCarPlay.cpp`,
`tools-src/nachmi-aa/src/main.cpp` (`CarBluetoothDevice`).
