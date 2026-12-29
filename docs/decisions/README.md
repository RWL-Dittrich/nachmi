# Architecture decision records

One file per decision, numbered in order: `NNNN-short-title.md`. Copy `0000-template.md` to start a new one.
Never edit an accepted decision's substance; write a new ADR and mark the old one `Superseded by ADR-NNNN`.

| ADR | Title | Status | Area |
|---|---|---|---|
| [0001](0001-package-hmi-as-vendor-app.md) | Package the replacement HMI as a vendor-style app with the original UI as fallback | Accepted | infra |
| [0002](0002-frame-rate-25-default-50-animating.md) | Run at 25 fps by default and 50 fps only while animating | Accepted | frontend |
| [0003](0003-navigation-out-of-scope.md) | Keep navigation out of scope and disable navapp once our HMI runs | Accepted | frontend |
| [0004](0004-control-car-through-sensor-framework.md) | Control the car through the Sensor Framework D-Bus API | Proposed | backend |
| [0005](0005-map-signals-from-memory-dump.md) | Map vehicle signals from a read-only memory dump, not a guided button session | Accepted | infra |
| [0006](0006-dry-run-unit-scripts.md) | Dry-run every unit script in a firmware chroot before it goes on the stick | Accepted | pipelines |
| [0007](0007-modular-monolith-hmi.md) | Build our HMI as one process (modular monolith); keep the rear camera and third-party stacks separate | Accepted | frontend |
| [0008](0008-read-climate-from-vendor-status-line.md) | Read climate state from the vendor climate app's status line (interim) | Deprecated | backend |
| [0009](0009-gate-car-writes-per-order.md) | Send climate orders like a physical key, allowed per order id and off by default | Proposed | backend |
| [0010](0010-read-touch-from-handwriting-device.md) | Read touch directly from the Handwriting input device, not through the compositor | Proposed | frontend |
| [0011](0011-android-auto-driven-by-our-hmi.md) | Our HMI drives the vendor Android Auto daemon and starts it without a tap | Proposed | frontend |
| [0012](0012-hmi-code-structure.md) | One folder per feature in the HMI's C++, vendor services behind adapters | Accepted | frontend |
| [0013](0013-developer-network-access.md) | Developer access over Wi-Fi from the HMI's Settings, undone when the HMI ends | Proposed | frontend |
| [0014](0014-media-through-vendor-core-services.md) | Media player on the car's own radio and media services, with our own clients | Proposed | frontend |
| [0015](0015-vendor-hmi-recordings-end-on-stick-return.md) | Recordings on the vendor HMI run while the stick is out and end when it comes back | Accepted | infra |
| [0016](0016-ev-routing-with-downloaded-ford-model.md) | Google Maps EV routing from an e-208 energy model built on the Ford model's layout | Proposed | frontend |
| [0017](0017-early-start-gate-and-drop-ins.md) | Start our HMI at boot instead of the vendor HMI, through a boot flag and drop-ins on the vendor units | Proposed | infra |
| [0018](0018-no-car-identifiers-in-source.md) | No values that identify the car or a phone in the source; the HMI reads them on the unit | Accepted | frontend |
| [0019](0019-open-sysroot-for-the-unit-build.md) | Build the unit's HMI against an open sysroot and our own IVI protocol code | Proposed | pipelines |
| [0020](0020-car-writes-on-by-default.md) | Allow the owner's car writes by default in the build; `none` turns them off | Accepted | backend |
| [0021](0021-camera-library-in-parkaid.md) | Improve the rear camera picture with our own library preloaded into parkaid, only while our HMI runs | Accepted | infra |
| [0022](0022-android-auto-on-the-cluster.md) | Show the phone's navigation (map and turns) on the instrument cluster from nachmi-aa, without the vendor navigation | Proposed | backend |
| [0023](0023-send-all-settings-with-each-write.md) | Send the car's own values of all settings with each settings write | Accepted | backend |
