#!/usr/bin/env python3
"""Fits the consumption of the Android Auto energy model (scripts/make-ev-model.py) to what the car itself reports.
usage: fit-ev-model.py HMI_LOG...      (hmi.out / hmi-N.out files from work/stick-archive, each drive once)

Truth: the car's 5-minute consumption history (sig 898, whole kWh/100 km per 5 minutes of driving, newHMI
src/car/Energy.h) times the km of that 5 minutes (odometer, sig 404). Model: make-ev-model.py's own formulas run over
the same 5 minutes' speed trace (sig 368, 0.01 km/h) at its outside temperature (sig 405), as notes/projection-vehicle-
data.md §14 did against battery %. Fits the two free numbers, the drivetrain loss share of wheel power and the
auxiliary power per K below 18 °C, by least squares over all windows (kWh), and prints both per drive.
Prints the values to put into make-ev-model.py; changes nothing. Since 2026-11-16 our HMI does the same fit on the car
(newhmi/src/car/Energy, lossFit); this script stays for checking it against the logs.
"""
import importlib.util
import os
import re
import sys

spec = importlib.util.spec_from_file_location("mk", os.path.join(os.path.dirname(os.path.abspath(__file__)), "make-ev-model.py"))
mk = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mk)

LINE = re.compile(r'^(\d\d):(\d\d):(\d\d)\.(\d+) sig (\d+) status=-?\d+ bytes=([0-9a-f]*)')


def parse(path):
    ev, day, prev = [], 0, None
    for line in open(path, errors="replace"):
        m = LINE.match(line)
        if not m:
            continue
        t = int(m[1]) * 3600 + int(m[2]) * 60 + int(m[3]) + int(m[4]) / 1000
        if prev is not None and t < prev - 3600:
            day += 86400
        prev = t
        ev.append((t + day, int(m[5]), bytes.fromhex(m[6])))
    return ev


def last(series, t):
    v = None
    for ts, x in series:
        if ts > t:
            break
        v = x
    return v


def windows(path):
    """[(car Wh, km, temp °C, [(seconds, m/s)])] per 5 minutes of the car's history in this log."""
    ev = parse(path)
    odo = [(t, int.from_bytes(b, "big") / 10) for t, i, b in ev if i == 404 and len(b) == 3]
    spd = [(t, int.from_bytes(b, "big") / 100 / 3.6) for t, i, b in ev if i == 368 and len(b) == 2]
    tmp = [(t, b[0] / 2 - 40) for t, i, b in ev if i == 405 and b and b[0] <= 250]
    if len(odo) < 10 or not spd or not tmp:
        return []
    hist, seen, shifts = {}, set(), []
    for t, i, b in ev:
        if 898 <= i <= 903:
            if i in seen and (not shifts or t - shifts[-1] > 5):
                shifts.append(t)
            seen.add(i)
            hist[i] = b[0]
    out, prev = [], None
    for t in shifts:
        bar = last([(ts, b[0]) for ts, i, b in ev if i == 898], t + 3)
        a = max(t - 300, odo[0][0], prev or 0)
        prev = t
        k0, k1 = last(odo, a), last(odo, t)
        if bar is None or bar > 100 or k0 is None or k1 - k0 < 0.3:
            continue
        trace = [(ts, v) for ts, v in spd if a <= ts <= t]
        v0 = last(spd, a)
        if v0 is not None:
            trace.insert(0, (a, v0))
        steps = [(trace[j + 1][0] - trace[j][0], trace[j][1]) for j in range(len(trace) - 1)] + [(t - trace[-1][0], trace[-1][1])]
        out.append((bar * (k1 - k0) * 10, k1 - k0, last(tmp, t) if last(tmp, t) is not None else tmp[0][1], steps))
    return out


def parts(w):
    """One window's model Wh as base + share x wheel + per_k x cold (make-ev-model.py's formulas, which are linear
    in both numbers while the 7 kW cap on auxiliary power is not reached: above 0 °C at 400 W/K)."""
    _, _, temp, steps = w
    a, b, c = mk.ROAD_LOAD
    base = wheel = 0.0
    for dt, v in steps:
        p = max((a + b * v + c * v * v) * v, 0.0)
        base += (p + 100 + 8 * v + 0.4 * v * v + 6e-7 * p * p + 300 + 40 * max(temp - 24, 0)) * dt / 3600
        wheel += p * dt / 3600
    cold = max(18 - temp, 0) * sum(dt for dt, _ in steps) / 3600
    return base, wheel, cold


def model_wh(w, share, per_k):
    base, wheel, cold = parts(w)
    return base + share * wheel + per_k * cold


def main():
    drives, keys = [], set()
    for path in sys.argv[1:]:
        ws = windows(path)
        key = round(ws[0][1], 1) if ws else None
        if ws and (path, ws[0][0]) and (ws[0][0], key) not in keys:
            keys.add((ws[0][0], key))
            drives.append((path, ws))
    allw = [w for _, ws in drives for w in ws]
    # least squares for car - base = share x wheel + per_k x cold (2 x 2 normal equations)
    rows = [(w[0] - parts(w)[0], parts(w)[1], parts(w)[2]) for w in allw]
    sww = sum(r[1] * r[1] for r in rows); swc = sum(r[1] * r[2] for r in rows); scc = sum(r[2] * r[2] for r in rows)
    syw = sum(r[0] * r[1] for r in rows); syc = sum(r[0] * r[2] for r in rows)
    det = sww * scc - swc * swc
    share, per_k = (syw * scc - syc * swc) / det, (sww * syc - swc * syw) / det
    print(f"{len(drives)} drives, {len(allw)} windows, {sum(w[1] for w in allw):.0f} km, "
          f"{min(w[2] for w in allw):.1f} to {max(w[2] for w in allw):.1f} °C")
    print(f"{'drive':60} {'km':>6} {'°C':>5} {'car kWh':>8} {'now':>6} {'fitted':>6}")
    tot = [0, 0, 0]
    for path, ws in drives:
        car = sum(w[0] for w in ws) / 1000
        now = sum(model_wh(w, mk.LOSS_SHARE, mk.AUX_PER_K) for w in ws) / 1000
        fit = sum(model_wh(w, share, per_k) for w in ws) / 1000
        tot = [tot[0] + car, tot[1] + now, tot[2] + fit]
        print(f"{path.split('stick-archive/')[-1][:60]:60} {sum(w[1] for w in ws):6.1f} {ws[0][2]:5.1f} {car:8.2f} {now:6.2f} {fit:6.2f}")
    print(f"{'all':60} {'':6} {'':5} {tot[0]:8.2f} {tot[1]:6.2f} {tot[2]:6.2f}")
    print(f"fit: drivetrain loss share {share:.3f} (now {mk.LOSS_SHARE}), auxiliary {per_k:.0f} W/K below 18 °C (now {mk.AUX_PER_K})")


if __name__ == "__main__":
    main()
