# ADR-0023: Send the car's own values of all settings with each settings write

- **Status:** Accepted
- **Date:** 2026-12-22
- **Area:** backend
- **Related:** ADR-0009 (writes per order id), ADR-0020 (writes on by default), `notes/car-settings.md` 4c

## Context

A settings write was `{id, value}` plus 54 = 1 (`DISPO_PARAM_ECRAN`), as the vendor does for one change. On the car
one such write after a start reset the other settings (2026-11-04, 2026-11-05 and 2026-12-21: one change, ten or
eleven others changed within a second, among them the collision alert and emergency braking). 54 = 1 makes the car
take the screen value of every setting, and one never sent since the start counts as 0. The vendor drive app avoids
this by sending the whole group with the car's own values first; it is stopped under our HMI. Privacy (165) is in the
same group, and 0 there means "share nothing": the car then refuses remote commands.

## Decision

Every write that carries 54 = 1 also carries the car's last reported value of all other settings in the vendor's
group (`VehicleSettings::others()`). These go out also for ids that `NACHMI_WRITES` does not name, because leaving one
out changes it. A tap the car has not answered yet counts as the value. Before the settings have been read once, no
write goes out.

## Alternatives considered

- The whole group once at the start, as the vendor: it writes to the car on every start without anyone asking, and a
  missed send brings the resets back.
- Only the ids in `NACHMI_WRITES`: emergency braking (76) is not in the default list and would still be reset.

## Consequences

- A change in Car settings no longer changes the others.
- Ids outside `NACHMI_WRITES` are sent, but only with the value the car already has, and only along with an allowed
  write; `none` still sends nothing.
- The tyre reset (77) is never part of the group. Units (sent apart by the vendor) and the two sound settings (sent
  without 54) are not either.
- Checked against the emulator, which now resets unsent settings as the car does; not yet on the car.

## Where to look

`newhmi/src/car/VehicleSettings.cpp` (`others`, `write`, `resetTyres`), `tools-src/car-emulator/emulator.py` (`_param`),
`newhmi/test/vehicle-check.sh`.
