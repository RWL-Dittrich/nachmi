#!/usr/bin/env python3
"""Analyse a touchtrace.cmd run: touch frame period and how much later Local Gestures (event0, what the
compositor uses) reports a touch than Handwriting (event2). notes/touch-latency.md.

usage: python3 -I scripts/touchtrace.py DIR      (DIR = .../touchtrace with event0.bin..event2.bin)
       python3 -I scripts/touchtrace.py --selftest
"""
import os
import statistics
import struct
import sys

EV_SYN, EV_KEY, BTN_TOUCH = 0, 1, 0x14A
NAMES = {0: "Local Gestures", 1: "Global Gestures", 2: "Handwriting"}


def events(data):
    """struct input_event on 32-bit ARM: tv_sec, tv_usec, type, code, value (16 bytes)."""
    for off in range(0, len(data) - len(data) % 16, 16):
        sec, usec, typ, code, value = struct.unpack_from("<IIHHi", data, off)
        yield sec + usec / 1e6, typ, code, value


def summarise(data):
    frames, downs, ups = [], [], []
    for t, typ, code, value in events(data):
        if typ == EV_SYN and code == 0:
            frames.append(t)
        elif typ == EV_KEY and code == BTN_TOUCH:
            (downs if value else ups).append(t)
    # frame period while touching: gaps under 100 ms (longer ones are pauses between touches)
    gaps = [b - a for a, b in zip(frames, frames[1:]) if b - a < 0.1]
    return {"frames": len(frames), "period": statistics.median(gaps) if gaps else None, "downs": downs, "ups": ups}


def delays(early, late):
    """For each time in early, the first time in late after it (within 1 s)."""
    out = []
    for t in early:
        after = [u - t for u in late if 0 <= u - t < 1]
        if after:
            out.append(min(after))
    return out


def report(dumps):
    s = {n: summarise(d) for n, d in dumps.items()}
    lines = []
    for n in sorted(s):
        p = s[n]["period"]
        lines.append("event%d %-16s %5d frames, period %s, %d touch-downs, %d releases" % (
            n, NAMES[n], s[n]["frames"], "%.1f ms" % (p * 1000) if p else "-", len(s[n]["downs"]), len(s[n]["ups"])))
    result = {}
    if 0 in s and 2 in s:
        period = s[2]["period"] or s[0]["period"]
        for what in ("downs", "ups"):
            d = delays(s[2][what], s[0][what])
            if d:
                med = statistics.median(d)
                result[what] = med
                lines.append("event0 %s later than event2: median %.1f ms%s over %d touches (min %.1f, max %.1f)" % (
                    "touch-down" if what == "downs" else "release", med * 1000,
                    " = %.1f frames" % (med / period) if period else "", len(d), min(d) * 1000, max(d) * 1000))
    return lines, result


def selftest():
    def dump(touches, period, shift):
        out = b""
        for start, n in touches:   # a touch lasting n frames, then one frame without
            for i in range(n + 1):
                t = start + shift + i * period
                sec, usec = int(t), int(round((t - int(t)) * 1e6))
                if i in (0, n):
                    out += struct.pack("<IIHHi", sec, usec, EV_KEY, BTN_TOUCH, 1 if i == 0 else 0)
                out += struct.pack("<IIHHi", sec, usec, EV_SYN, 0, 0)
        return out
    touches = [(100.0 + k, 6) for k in range(10)]
    lines, result = report({0: dump(touches, 0.016, 9 * 0.016), 2: dump(touches, 0.016, 0)})
    assert abs(result["downs"] - 0.144) < 0.001 and abs(result["ups"] - 0.144) < 0.001, (lines, result)
    print("touchtrace selftest: ok")


if __name__ == "__main__":
    if sys.argv[1:] == ["--selftest"]:
        selftest()
        sys.exit(0)
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    dumps = {}
    for n in (0, 1, 2):
        p = os.path.join(sys.argv[1], "event%d.bin" % n)
        if os.path.exists(p):
            dumps[n] = open(p, "rb").read()
    print("\n".join(report(dumps)[0]))
