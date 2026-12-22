"""The virtual car's model: raw signal bytes, the controls that edit them, and the car's reactions to orders.

State = {signal id: bytes}, exactly what the Sensor Framework holds. Controls encode engineering values into
those bytes, the opposite of the HMI's decoder (newhmi/src/main.cpp, car-controls/climate-endpoints.md §2.1,
car-controls/vehicle-data.md). `python3 model.py` runs the self-check.
"""

# Set temperature per level around the centre (vendor calculateTempInCelcius*): half-degree steps from the centre.
HALF_STEPS = [-14, -12, -10, -8, -6, -5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5, 6, 8, 10, 12, 14]


def temp_label(level, centre_code):
    if level == 0:
        return "LO"
    if level == 22:
        return "HI"
    t = 18 + centre_code + HALF_STEPS[level - 1] / 2
    return ("%g" % t) + " °C"


def u(state, sid, default=0):
    """First payload byte of a signal (or default)."""
    b = state.get(sid)
    return b[0] if b else default


def opts(pairs):
    return [{"label": str(label), "value": value} for label, value in pairs]


# Each control: key, label, signal id, payload size, group, and its options (label -> raw value). The page shows
# 2-4 options as buttons, more as a slider. Options can depend on the state (temperature labels on the centre).
DIRECTIONS = [("auto", 0), ("feet", 2), ("body", 3), ("head", 4), ("body + feet", 5), ("head + feet", 6),
              ("head + body", 7), ("head + body + feet", 8)]
CONTROLS = [
    {"key": "tempLeft", "label": "Set temperature left", "id": 645, "group": "Climate",
     "options": lambda s: opts((temp_label(l, u(s, 634, 3)), l) for l in range(23))},
    {"key": "tempRight", "label": "Set temperature right", "id": 647, "group": "Climate",
     "options": lambda s: opts((temp_label(l, u(s, 634, 3)), l) for l in range(23))},
    {"key": "fan", "label": "Fan", "id": 650, "group": "Climate",
     "options": lambda s: opts([("AUTO", 0), ("off", 1)] + [(n, n + 1) for n in range(1, 9)])},
    {"key": "distribution", "label": "Air distribution", "id": 651, "group": "Climate",
     "options": lambda s: opts(DIRECTIONS)},
    {"key": "ac", "label": "A/C", "id": 641, "group": "Climate", "options": lambda s: opts([("on", 0), ("off", 2)])},
    {"key": "acMax", "label": "A/C MAX", "id": 643, "group": "Climate", "options": lambda s: opts([("off", 0), ("on", 1)])},
    {"key": "recirc", "label": "Recirculation", "id": 649, "group": "Climate",
     "options": lambda s: opts([("off", 0), ("on", 3)])},
    {"key": "seatHeatLeft", "label": "Seat heating left", "id": 655, "group": "Seats", "options": lambda s: opts((n, n) for n in range(4))},
    {"key": "seatHeatRight", "label": "Seat heating right", "id": 654, "group": "Seats", "options": lambda s: opts((n, n) for n in range(4))},
    {"key": "seatAirLeft", "label": "Seat ventilation left", "id": 646, "group": "Seats", "options": lambda s: opts((n, n) for n in range(4))},
    {"key": "seatAirRight", "label": "Seat ventilation right", "id": 656, "group": "Seats", "options": lambda s: opts((n, n) for n in range(4))},
    {"key": "centre", "label": "Temperature centre (coding)", "id": 634, "group": "Coding",
     "options": lambda s: opts(("%d °C" % (18 + c), c) for c in range(8))},
    {"key": "outside", "label": "Outside temperature", "id": 405, "group": "Vehicle",
     "options": lambda s: opts([("n/a", 255)] + [("%g °C" % (r / 2 - 40), r) for r in range(251)])},
    {"key": "soc", "label": "Battery", "id": 744, "group": "Vehicle",
     "options": lambda s: opts([("n/a", 255)] + [("%d %%" % p, p) for p in range(101)])},
    {"key": "range", "label": "Range", "id": 755, "size": 2, "group": "Vehicle",
     "options": lambda s: opts([("n/a", 0xFFFF)] + [("%d km" % k, k) for k in range(1000)])},
    {"key": "dayNight", "label": "Day / night (lights)", "id": 473, "group": "Vehicle",
     "options": lambda s: opts([("day", 0), ("night", 1)])},
    {"key": "reverse", "label": "Reverse camera", "id": 483, "group": "Parking",
     "options": lambda s: opts([("off", 0), ("on", 1)])},
    {"key": "parkDisplay", "label": "Park display asked (381)", "id": 381, "group": "Parking",
     "options": lambda s: opts([("no", 0), ("yes", 1)])},
] + [
    {"key": "ods" + name, "label": "Park sensor " + label, "id": sid, "group": "Parking",
     "options": lambda s, n=n: opts([("nothing", 15)] + [("raw %d" % r, r) for r in range(n)])}
    for name, label, sid, n in (("RL", "rear left", 375, 3), ("RM", "rear middle", 376, 7), ("RR", "rear right", 377, 3),
                                ("FL", "front left", 378, 4), ("FM", "front middle", 379, 7), ("FR", "front right", 380, 5))
] + [
    {"key": "tyres", "label": "Tyre check (664)", "id": 664, "group": "Tyres",
     "options": lambda s: opts([("OK", 7), ("learning", 4), ("fault", 1)])},
] + [
    {"key": "tyre" + name, "label": "Tyre " + label, "id": sid, "group": "Tyres",
     "options": lambda s: opts([("OK", 16), ("low", 2), ("very low", 4), ("flat", 1), ("not monitored", 8)])}
    for name, label, sid in (("FL", "front left", 660), ("FR", "front right", 661), ("RL", "rear left", 662), ("RR", "rear right", 663))
]
BY_KEY = {c["key"]: c for c in CONTROLS}

# Vehicle settings (notes/car-settings.md, newhmi/src/car/VehicleSettings.cpp): write id -> read id. The car answers
# a write ({write, value} + {54, 1}) by changing the read id; 54 itself is only the "parameter from the screen" flag.
VEHICLE_WRITES = {69: 594, 62: 586, 61: 585, 66: 591, 64: 589, 65: 590, 67: 592, 68: 593, 60: 584, 63: 587, 53: 577,
                  87: 611, 86: 610, 58: 582, 57: 581, 59: 583, 88: 612, 83: 609, 84: 606, 73: 598, 79: 605, 72: 597,
                  78: 603, 70: 595, 71: 596, 56: 580, 74: 599, 75: 600, 76: 601, 85: 607, 82: 608, 80: 604, 168: 671,
                  167: 670, 49: 573, 50: 574, 51: 575,  # 49-51: units (distance, consumption, volume); 52 (°C/°F) has no read id
                  164: 667, 165: 668, 166: 669,  # ambient "bloc", privacy (0 nothing, 1 data, 2 data and location), smart device
                  163: 665, 162: 666}  # ambient pack: colour 0..7, animation 0..15
# Delayed charging (libDriveHMILib setChargingTime): {216, [hi, lo]} start minutes -> 709, {215, [on]} -> 711.
CHARGE_WRITES = {216: 709, 215: 711}
PARAM_FLAG = 54
# Not taken over with 54 = 1: units (sent apart by the vendor), and the two sounds (sent without 54).
APART = (49, 50, 51, 167, 168)
# Under every preset: privacy present (555) and off (668 = 2); units/language from the BSI (571 available, 572 language, 573-575 units 0 = metric).
DEFAULTS = {555: b"\x01", 668: b"\x02", 571: b"\x01", 572: b"\x01", 573: b"\x00", 574: b"\x00", 575: b"\x00",
            # ambient pack present (colour 538, animation 551), colour 1, no animation; delayed charging on at 23:30
            538: b"\x01", 551: b"\x01", 552: b"\x00", 665: b"\x01", 666: b"\x00", 667: b"\x00",
            709: (23 * 60 + 30).to_bytes(2, "big"), 711: b"\x01",
            # tyres (CarTyres, notes/car-settings.md): states shown (543) and reset (539) present, general 7 = OK,
            # wheels 660-663 16 = OK, reset answer 602
            539: b"\x01", 543: b"\x01", 664: b"\x07", 660: b"\x10", 661: b"\x10", 662: b"\x10", 663: b"\x10", 602: b"\x00"}
# Driver display (newhmi/src/car/DriverDisplay, notes/system-settings.md "Driver display"): Personal 1 / 2 (218 / 219),
# personal mode (220), head unit ready (130 = 2). The car does not answer them; they are only logged (PARAM). Offered
# layouts 776-791: an example set (power, driving aids, empty, media and navigation large / small, trip computer, eco
# coaching), the e-208's real one is not recorded yet.
DRIVER_DISPLAY_WRITES = (218, 219, 220, 130)
DEFAULTS.update({i: b"\x01" for i in (776, 777, 778, 784, 785, 786, 787, 788, 790)})
DEFAULTS.update({i: b"\x00" for i in (779, 780, 781, 782, 783, 789, 791)})
# The tyre reset (77 = 1 with 54): the car starts learning (664 = 4) and 602 changes (its values are not known).
TYRE_RESET = 77


def encode(control, value):
    return int(value).to_bytes(control.get("size", 1), "big")


def raw_value(state, control):
    b = state.get(control["id"])
    return int.from_bytes(b, "big") if b else None


def controls_view(state):
    """What the page shows: every control with its options and current raw value."""
    return [{"key": c["key"], "label": c["label"], "group": c["group"], "id": c["id"],
             "options": c["options"](state), "value": raw_value(state, c)} for c in CONTROLS]


def set_control(state, key, value):
    c = BY_KEY[key]
    if value not in [o["value"] for o in c["options"](state)]:
        raise ValueError("%s: %r is not an option" % (key, value))
    state[c["id"]] = encode(c, value)


def auto_on(state):
    """AUTO as the vendor derives it (CAutomaticModeDisplayingLogic): fan 0 and automatic distribution."""
    return u(state, 650, 1) == 0 and u(state, 651, 9) < 2


# --- the car's reactions to orders (key edges), acting on the press edge; a guess until the first write test ---
PARTS = {2: {"feet"}, 3: {"body"}, 4: {"head"}, 5: {"body", "feet"}, 6: {"head", "feet"}, 7: {"head", "body"},
         8: {"head", "body", "feet"}}
FAN_AFTER_AUTO = 5  # shortcut: speed 4 when leaving AUTO by fan +/- (the real car keeps its current speed)


def toggle_part(state, part):
    parts = set(PARTS.get(u(state, 651), set()))
    parts ^= {part}
    if parts:  # the car always blows somewhere
        state[651] = bytes([next(code for code, p in PARTS.items() if p == parts)])


def step_seat(state, sid):
    # shortcut: each press steps 0 -> 1 -> 2 -> 3 -> 0; the real key's order is unknown until the car shows it
    state[sid] = bytes([(u(state, sid) + 1) % 4])


def step_fan(state, delta):
    f = u(state, 650, 1)
    f = FAN_AFTER_AUTO if f == 0 else min(9, max(1, f + delta))
    state[650] = bytes([f])


REACTIONS = {
    120: lambda s: s.__setitem__(626, bytes([1 - min(1, u(s, 626))])),  # automatic high beam key: toggles its state
    128: lambda s: s.__setitem__(664, b"\x04"),  # the tyre reset push: learning (a guess, not seen on the car)
    253: lambda s: s.__setitem__(645, bytes([min(22, u(s, 645) + 1)])),
    254: lambda s: s.__setitem__(645, bytes([max(0, u(s, 645) - 1)])),
    257: lambda s: step_fan(s, +1),
    258: lambda s: step_fan(s, -1),
    259: lambda s: toggle_part(s, "feet"),
    260: lambda s: toggle_part(s, "body"),
    261: lambda s: toggle_part(s, "head"),
    262: lambda s: s.__setitem__(649, bytes([0 if u(s, 649) == 3 else 3])),
    265: lambda s: s.__setitem__(641, bytes([0 if u(s, 641) == 2 else 2])),
    266: lambda s: (s.__setitem__(650, b"\x00"), s.__setitem__(651, b"\x00")),
    270: lambda s: s.__setitem__(643, bytes([0 if u(s, 643) else 1])),
    279: lambda s: step_seat(s, 654),  # seat heating right (passenger)
    280: lambda s: step_seat(s, 655),  # seat heating left (driver)
}


# --- vendor climate status line (getStructuredata), derived from the state; the HMI only logs it ---
def status_line(state):
    lvl = lambda sid: u(state, sid)
    def temp(sid):
        l = lvl(sid)
        return "0" if l == 0 else "100" if l == 22 else "%g" % (18 + u(state, 634, 3) + HALF_STEPS[l - 1] / 2)
    d = u(state, 651)
    return ([True, True, False, False]
            + [temp(645), temp(647), str(u(state, 650)), str(9 if d < 2 else d), "1" if auto_on(state) else "0",
               "1" if u(state, 649) == 3 else "0", "0", str(u(state, 643)), str(u(state, 641)), str(lvl(645)),
               " ", " ", "1", "0", "3", "0", str(u(state, 646)), str(u(state, 656)), str(u(state, 655)),
               str(u(state, 654))]
            + [False, 6, 0])


def selftest():
    s = {634: b"\x03"}
    for c in CONTROLS:  # every option round-trips through its bytes
        for o in c["options"](s):
            set_control(s, c["key"], o["value"])
            assert raw_value(s, c) == o["value"], (c["key"], o)
    assert temp_label(8, 3) == "19.5 °C" and temp_label(1, 3) == "14 °C" and temp_label(21, 3) == "28 °C"
    s = {634: b"\x03", 645: b"\x08", 650: b"\x06", 651: b"\x00", 641: b"\x00", 643: b"\x00", 649: b"\x00"}
    REACTIONS[262](s); assert s[649] == b"\x03"; REACTIONS[262](s); assert s[649] == b"\x00"
    REACTIONS[253](s); assert s[645] == b"\x09"
    REACTIONS[266](s); assert auto_on(s)
    REACTIONS[257](s); assert not auto_on(s) and s[650] == bytes([FAN_AFTER_AUTO])
    REACTIONS[259](s); assert s[651] == b"\x02"; REACTIONS[260](s); assert s[651] == b"\x05"
    REACTIONS[259](s); REACTIONS[260](s); assert s[651] == b"\x03"  # last part stays on
    REACTIONS[265](s); assert s[641] == b"\x02"
    for level in (1, 2, 3, 0):
        REACTIONS[280](s); assert s[655] == bytes([level])
    REACTIONS[279](s); assert s[654] == b"\x01"
    print("model selftest: ok")


if __name__ == "__main__":
    selftest()
