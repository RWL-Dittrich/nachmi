# ADR-0010: Read touch directly from the Handwriting input device, not through the compositor

- **Status:** Proposed (until it works on the car)
- **Date:** 2026-10-30
- **Area:** frontend
- **Related:** `notes/touch-latency.md`, ADR-0009 (buttons send orders on finger down), `scripts/unit/touchtrace.cmd`

## Context

Taps register noticeably late on the car, with the vendor HMI and with our own clients alike. The touch driver
`lvds_ts.ko` gives the compositor's touch device (Local Gestures) every touch frame 9 frames late, from a
10-frame ring buffer it uses to spot 3-finger gestures. The same driver reports the same 5 touch slots at once
on a third device, Handwriting (`/dev/input/handwriting0`). Our HMI has no use for 3-finger gestures.

## Decision

On the car our HMI reads touch itself from `/dev/input/handwriting0` with Qt's evdev touch plugin (on the unit),
and drops the compositor's touch and pointer events so a tap is not seen twice. Multitouch stays (5 slots).
Guards in `main.cpp`: the plugin is used only when the device opens and is not grabbed; the compositor's events
are dropped only after the first direct touch has arrived, so a silent device leaves the late touch working;
`NACHMI_TOUCH=wayland` (stick file `nachmi/touch`) switches back without a rebuild.

## Alternatives considered

- Keep the compositor's touch: the delay is the problem.
- Read Local Gestures directly: the same 9 frames late.
- Patch or reload the driver to skip the ring buffer: changes the vendor firmware; the vendor HMI and its
  gestures depend on it.

## Consequences

- Taps reach our HMI without the driver's 9-frame hold. Compositor (25 fps) and render frames still add theirs.
- The vendor's 3-finger global gestures do nothing over our HMI. Gestures we want, we build in QML.
- Touch bypasses the compositor's focus and IVI routing; fine while our HMI is the only fullscreen client, to be
  revisited if an overlay (reversing camera, prompts) must take touch.
- Not tried on the car yet; `touchtrace.cmd` measures the delay on its own (read-only).

## Where to look

`newhmi/src/main.cpp` (`useDirectTouch`, `DropCompositorTouch`), `scripts/unit/nachmi.cmd` (`nachmi/touch`),
`notes/touch-latency.md`.
