# ADR-0011: Our HMI drives the vendor Android Auto daemon and starts it without a tap

- **Status:** Proposed (until it works on the car)
- **Date:** 2026-10-30
- **Area:** frontend
- **Related:** ADR-0007 (third-party stacks stay separate), ADR-0010 (direct touch), `notes/projection.md`

## Context

The owner uses a wireless Android Auto adapter. With the vendor HMI, Android Auto only starts if its button is
tapped within ~10 s of the adapter appearing; otherwise the adapter gives up and the phone shows "select Android
Auto in the car". The 2026-10-30 recording shows why: the vendor AndroidAutoApp calls the projection daemon's
`connect` only on that tap. The daemon (`oip-pi-androidauto`, Cinemo) does the protocol, video and touch itself and
does not need the vendor UI framework; the vendor app is only its controller.

## Decision

`nachmi-hmi` takes the controller role: it calls `connect` as soon as the USB service reports a device that can do
Android accessory mode, answers the daemon's audio and video focus requests as the vendor app did, and routes the
audio in the AudioManager. While Android Auto is shown, it is placed beside our left column through the vendor
IVI shell (Home button, driver temperature and seat stay ours) and our touch right of the column is dropped; Home,
its own exit or the end of the session gives the screen back. `nachmi.cmd` keeps the
daemon running (with the setup the vendor app gave it at boot) and stops the vendor app.

## Alternatives considered

- A helper next to the vendor HMI that only adds the auto-connect: improves the stock HMI now, but the owner chose
  to build it into our HMI.
- Our own Android Auto stack (openauto/aasdk): GPL, borrowed certificate, and the vendor daemon already works.
- Fullscreen Android Auto with our window hidden (first version): no way back to our HMI except Android Auto's
  own exit; the owner wants the left column always there.

## Consequences

- No tap, no expiry: Android Auto starts whenever the adapter connects.
- Depends on the daemon keeping its boot-time setup; a daemon restart would need our own `set*Configuration`
  calls (not recorded yet).
- Some values are guesses (marked `shortcut:` in `main.cpp`); audio extras (`SetSystemProperty`) and Bluetooth
  pairing for calls are not done.
- `moc` is now part of both builds (D-Bus signal slots).
- CarPlay (2026-10-30) follows the same pattern against the vendor CarPlay daemon (`cedc`): connect on
  availability, screen ownership by Apple's modes, same placement. Built from the vendor library without a
  recording; no CarPlay audio yet.

## Where to look

`newhmi/src/main.cpp` (`Projection`), `newhmi/qml/modules/Home.qml` (Android Auto tile), `scripts/unit/nachmi.cmd`,
`tools-src/car-emulator/androidauto.py`, `newhmi/test/aa-check.sh`.
