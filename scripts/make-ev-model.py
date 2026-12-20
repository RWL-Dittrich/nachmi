#!/usr/bin/env python3
"""Makes an e-208 EV energy model for Google Maps EV routing (nachmi-aa sensor 23) from the Ford one.

usage: make-ev-model.py FORD_MODEL OUT      (scripts/fetch-ev-model.sh runs it: work/ford-ev-model.bin -> work/ev-model.bin)

Keeps the Ford file's structure (the same fields in the same order, so Maps reads it as it reads the Ford's) and
replaces every value with the e-208's, except the charge time tables (field 8): Maps plans nonsense stops with ours and
sensible ones with the Ford's (car test 2026-11-01, §13). What the fields mean is inferred from the Ford's values
(notes/projection-vehicle-data.md §11); the Ford's own model, read that way, gives an F-150 Lightning's real
consumption, which the self-check below asserts. The e-208 figures are published specs and estimates (§11).
"""
import struct
import sys

# --- e-208 (2019-2023, 50 kWh pack, 100 kW motor) --------------------------------------------------------------
CAPACITY_WH = 43700           # usable, the 2026-11-09 fit (newhmi Energy.h); nachmi-aa sends our HMI's learned value at run time
ROAD_LOAD = (135.0, 1.4, 0.43)  # A [N], B [N/(m/s)], C [N/(m/s)^2]: 1530 kg x 0.009 rolling; Cd 0.30 x 2.2 m2 at 1.293
AIR_DENSITY = 1.293
DC_CURVE = [(0, 100), (16, 100), (20, 82), (32, 78), (36, 64), (50, 60), (55, 50), (65, 46), (68, 38), (75, 35),
            (80, 28), (85, 20), (90, 13), (95, 8), (100, 3)]  # (SoC %, kW), warm battery, 100 kW charger


# The two numbers below are the start values only: on the car our HMI fits them to the car's own consumption and writes
# the model file again (newhmi/src/projection/EvModel.cpp, the same formulas; change them in both places, and the
# defaults in newhmi/src/car/Energy.cpp. newhmi/test/energy-check.sh compares the two files byte for byte).
LOSS_SHARE = 0.124            # of wheel power; scripts/fit-ev-model.py, 2026-11-09 (was 0.15, fitted to battery %)
AUX_PER_K = 381               # W per K below 18 °C; scripts/fit-ev-model.py, 2026-11-09 (was 450)


def drivetrain_loss(v, p):
    """Inverter, motor, gear and battery losses [W] at speed v [m/s] and wheel power p [W]. The LOSS_SHARE also
    covers what steady speeds miss: speeding up and regenerating in towns (fitted to the drives, see aux_power)."""
    return 100 + 8 * v + 0.4 * v * v + LOSS_SHARE * p + 6e-7 * p * p


def aux_power(t):
    """Everything besides driving [W] at outside temperature t [°C]: electronics, cabin heating (PTC heater, no
    heat pump) and air conditioning. Below 18 °C it also carries what cold costs in driving (cold battery, tyres,
    wet roads), since this table is the model's only one by temperature. Fitted with LOSS_SHARE by
    scripts/fit-ev-model.py to the car's own 5-minute consumption (2026-11-09: 21 drives, 322 km at 2-10 °C, within 1 %
    of the car's kWh; the first fit, 2026-11-03, used battery % x 41.9 kWh on three drives and gave 8 % too much)."""
    return 300 + min(AUX_PER_K * max(18 - t, 0), 7000) + 40 * max(t - 24, 0)


def dc_power(soc):
    for (s0, p0), (s1, p1) in zip(DC_CURVE, DC_CURVE[1:]):
        if soc <= s1:
            return 1000 * (p0 + (p1 - p0) * (soc - s0) / (s1 - s0))
    return 1000 * DC_CURVE[-1][1]


def dc_seconds(start_soc, charger_w):
    """Seconds from start_soc % to 100 % on a DC charger of charger_w."""
    t, s, step = 0.0, start_soc, 0.1
    while s < 100:
        t += CAPACITY_WH * step / 100 / min(dc_power(s), 0.95 * charger_w) * 3600
        s += step
    return t


# --- protobuf, wire level ---------------------------------------------------------------------------------------
def varint(n):
    out = b""
    while True:
        out += bytes([(n & 0x7f) | (0x80 if n > 0x7f else 0)])
        n >>= 7
        if not n:
            return out


def read_varint(b, i):
    n = s = 0
    while True:
        c = b[i]; i += 1; n |= (c & 0x7f) << s; s += 7
        if c < 0x80:
            return n, i


def parse(b):
    """[(field, wire type, value)]; length-delimited values stay bytes."""
    i, out = 0, []
    while i < len(b):
        k, i = read_varint(b, i)
        f, w = k >> 3, k & 7
        if w == 0:
            v, i = read_varint(b, i)
        elif w == 5:
            v = struct.unpack("<f", b[i:i + 4])[0]; i += 4
        elif w == 2:
            n, i = read_varint(b, i); v = b[i:i + n]; i += n
        else:
            raise ValueError(f"wire type {w}")
        out.append((f, w, v))
    return out


def u(f, n):   # uint64; 0 left out, as the Ford's proto3 encoder does
    n = int(round(n))
    return varint(f << 3) + varint(n) if n else b""


def fl(f, x):  # float; 0 left out
    return varint(f << 3 | 5) + struct.pack("<f", x) if x else b""


def m(f, data):
    return varint(f << 3 | 2) + varint(len(data)) + data


def shape(b, depth=0):
    """The field layout without values: which fields, in which order, nested (repeats collapsed)."""
    out = []
    for f, w, v in parse(b):
        sub = None
        if w == 2 and depth < 6:
            try:
                sub = shape(v, depth + 1)
            except Exception:
                sub = None
        item = (f, w, sub)
        if not out or out[-1] != item:
            out.append(item)
    return tuple(out)


# --- the model --------------------------------------------------------------------------------------------------
def fields(b):
    out = {}
    for f, w, v in parse(b):
        out.setdefault(f, []).append(v)
    return out


def make(ford):
    batch = parse(ford)
    assert batch[0][0] == 23, "not a SensorBatch with an energy model"
    fm = fields(batch[0][2])
    fb = fields(fm[1][0])
    reserve = parse(fb[2][0])[0][2] * CAPACITY_WH / parse(fb[4][0])[0][2]  # meaning unknown: kept in proportion
    speeds = [fields(row).get(1, [0.0])[0] for f, w, row in parse(fm[3][0])]
    temps = [fields(e)[1][0] for e in fm[7]]

    battery = m(2, u(1, reserve)) + m(3, u(1, CAPACITY_WH / 2)) + m(4, u(1, CAPACITY_WH)) + fl(6, AIR_DENSITY) \
        + fl(7, 20.0)
    road = b"".join(m(i + 1, fl(1, c)) for i, c in enumerate(ROAD_LOAD))
    loss = b"".join(m(7, fl(1, v) + b"".join(m(2, u(1, p) + m(2, u(1, drivetrain_loss(v, p))))
                                            for p in range(0, 50 * 2100, 2100)))
                    for v in speeds)
    dc_max = b"".join(m(1, u(1, CAPACITY_WH * k / 20) + u(2, dc_power(k * 5 - 0.01))) for k in range(1, 21))
    # charging loss: the Ford's I^2R curve, larger for the smaller pack (fewer cells in parallel)
    k_loss = 4.65e-8 * 130000 / CAPACITY_WH
    charge_loss = b"".join(m(4, u(1, p) + m(2, u(1, k_loss * p * p))) for p in range(10000, 310000, 10000))
    aux = b"".join(m(7, fl(1, t) + m(2, b"") + m(3, b"") + m(4, u(1, aux_power(t)))) for t in temps)
    # shortcut: charge time tables (8) are the Ford's; ours (e-208 times, ending at the capacity) made Maps plan stops
    # that discharge or fill to 100 % (§13). The Ford's run past its capacity, which may be what Maps needs; retry ours
    # extended that way if the charging times Maps shows are too far off.
    times = fm[8][0]
    model = m(1, battery) + m(2, road) + m(3, loss) + m(4, dc_max) + m(5, charge_loss) + aux + m(8, times) \
        + m(9, fm[9][0])
    return m(23, model)


def per_100km(model, kmh, temp=20.0):
    """kWh/100 km at a steady speed, read back from a model file's own tables (as Maps would)."""
    fm = fields(parse(model)[0][2])
    a, b, c = (parse(v)[0][2] for f, w, v in parse(fm[2][0]))
    v = kmh / 3.6
    p = (a + b * v + c * v * v) * v
    rows = [(fields(r).get(1, [0.0])[0], [(fields(pt).get(1, [0])[0], parse(fields(pt)[2][0])[0][2])
                                         for pt in fields(r)[2]]) for f, w, r in parse(fm[3][0])]
    row = min(rows, key=lambda r: abs(r[0] - v))[1]
    loss = next(l1 + (l2 - l1) * (p - x1) / (x2 - x1) for (x1, l1), (x2, l2) in zip(row, row[1:]) if x1 <= p <= x2)
    aux = min((fields(e) for e in fm[7]), key=lambda e: abs(e[1][0] - temp))[4][0]
    return (p + loss + parse(aux)[0][2]) / v * 100 / 3600


def main():
    ford = open(sys.argv[1], "rb").read()
    out = make(ford)
    assert shape(out) == shape(ford), "layout differs from the Ford model"
    ford_100 = per_100km(ford, 100)
    assert 24 < ford_100 < 34, f"Ford reads {ford_100:.1f} kWh/100 km: the field meanings are off"
    use = {kmh: per_100km(out, kmh) for kmh in (50, 90, 100, 120, 130)}
    assert 12 < use[90] < 16 and 18 < use[120] < 23, use
    winter = per_100km(out, 90, -2.5)
    # steady 50 km/h at 7.5 °C; the logged drives (car's own figures, with their stops and starts) averaged 20.4
    town = per_100km(out, 50, 7.5)
    assert 14 < town < 21, town
    dc = dc_seconds(10, 100000) - dc_seconds(80, 100000)
    assert 25 * 60 < dc < 40 * 60, dc
    open(sys.argv[2], "wb").write(out)
    print(f"make-ev-model: {sys.argv[2]}: {len(out)} bytes, layout as the Ford's (reads {ford_100:.1f} kWh/100 km "
          f"at 100 km/h); e-208 kWh/100 km at 20 °C: " + ", ".join(f"{k} km/h {x:.1f}" for k, x in use.items())
          + f"; 90 km/h at -2.5 °C {winter:.1f}, 50 km/h at 7.5 °C {town:.1f}; DC 10-80 % on 100 kW {dc / 60:.0f} min")


if __name__ == "__main__":
    main()
