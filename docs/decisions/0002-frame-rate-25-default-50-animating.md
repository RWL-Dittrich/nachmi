# ADR-0002: Run at 25 fps by default and 50 fps only while animating

- **Status:** Accepted
- **Date:** 2026-10-29
- **Area:** frontend
- **Related:** `notes/display-framerate.md`, fpsbench run 2 (`work/stick-archive/2026-10-29-fpsbench2/`)

## Context

The panel refreshes at 49.65 Hz, but a vendor script sets the compositor's refresh interval to 2 after every
boot, so every client runs at ~24.8 fps. The interval can be changed at runtime with `xs-output-control`.
Benchmark run 2 showed the compositor costs almost no CPU at any rate, while our client's CPU use doubles at
50 fps and a heavy scene (200 animated rects) only reached 39 fps.

## Decision

The replacement HMI runs at 25 fps (interval 2) by default and switches to 50 fps (interval 1) only while
something animates. At animation start it sets interval 1 through the `xs_output_control` Wayland global; at
the end it runs `ovip-sys-framerate-reduction.sh nachmi end`, which recomputes the interval from the vendor's
active originators (reversing camera, speech, Android Auto) so their rate wins again.

## Alternatives considered

- 50 fps all the time: about twice the client CPU, and heavy scenes still miss frames.
- 25 fps always (vendor behaviour): animations look visibly less smooth.
- Hard-code interval 2 at animation end: would override the reversing camera's or Android Auto's 50 fps.

## Consequences

- Smooth animations without paying the 50 fps cost when the screen is static.
- Animated screens must stay lighter than the benchmark's `rects` scene to reach 50 fps.
- Implemented 2026-10-30 in `newhmi/src/main.cpp` (`onAnimating`): QML writes `carData.animating`; the switch
  runs the two commands above as detached processes; 50 fps ends 500 ms after the last animation so quick taps
  do not flip the rate. `nachmi.cmd` also runs the end command in its restore, in case our HMI dies at 50 fps.
  Not yet seen on the car.

## Where to look

- `notes/display-framerate.md`, section "Decision: frame-rate policy"
- `$NACHMI_ROOTFS/usr/bin/ovip-sys-framerate-reduction.sh`
- `scripts/unit/fpsbench.cmd`

## Update 2026-10-31: two sizes of motion

The design now wants smooth, tasteful motion (design README Motion). Small motion (switches, a key or button
fading back after a press, bars easing, toasts) stays at 25 fps; large motion (screen change, sheets such as the
password keyboard, the startup screen fading out) and Android Auto / CarPlay on screen ask for 50 fps. One place
decides: `main.qml` `fastFrames` (large animations report with `win.motion(running)`, plus `projShown`) drives
`frameRate.animating`; the 0.5 s return to the vendor rate is unchanged.
