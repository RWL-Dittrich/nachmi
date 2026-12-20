#!/usr/bin/env python3
"""Find Qt 5 QMap trees in a process memory dump (ARM32, climdump.cmd output) and print their contents.

A QMap object is one pointer to QMapData: {int ref, int size, header{p, left=root, right}, mostLeftNode}.
Nodes are {p|color, left, right, key, value...}. Every aligned word is tried as a QMapData*; a candidate is
kept when the tree under it is well-formed and holds exactly `size` nodes.

usage: qmap_scan.py DUMPDIR [--refs-from LO-HI] [--min N] [--values LO-HI]   |   qmap_scan.py --selftest
  --refs-from   only report maps whose QMapData* is stored in this address range (e.g. the exe's .bss)
  --values      only report maps whose first value word of every node lies in this range
"""
import glob
import os
import re
import struct
import sys


class Mem:
    def __init__(self, d):
        self.regions = []
        for p in glob.glob(os.path.join(d, 'mem-*.bin')):
            lo, hi = (int(x, 16) for x in re.match(r'mem-([0-9a-f]+)-([0-9a-f]+)\.bin', os.path.basename(p)).groups())
            self.regions.append((lo, hi, open(p, 'rb').read()))
        self.regions.sort()

    def u32(self, a):
        for lo, hi, b in self.regions:
            if lo <= a <= hi - 4:
                return struct.unpack_from('<I', b, a - lo)[0]
        return None

    def words(self):
        for lo, hi, b in self.regions:
            for off in range(0, len(b) - 3, 4):
                yield lo + off, struct.unpack_from('<I', b, off)[0]


def walk(mem, d):
    """Return [(key, v0, v1)] in order, or None if d is not a well-formed QMapData."""
    ref, size = mem.u32(d), mem.u32(d + 4)
    if ref is None or size is None or not (1 <= ref < 10000) or not (1 <= size <= 512):
        return None
    root = mem.u32(d + 12)
    if not root:
        return None
    out, seen, stack, n = [], set(), [], root
    while stack or n:
        while n:
            if n in seen or mem.u32(n) is None or len(seen) > size:
                return None
            seen.add(n)
            stack.append(n)
            n = mem.u32(n + 4)
        n = stack.pop()
        if (mem.u32(n) & ~3) != (d + 8 if n == root else (mem.u32(n) & ~3)):
            return None  # root's parent must be the header
        out.append((mem.u32(n + 12), mem.u32(n + 16), mem.u32(n + 20)))
        n = mem.u32(n + 8)
    return out if len(out) == size else None


def main():
    a = sys.argv[1:]
    mem = Mem(a[0])
    rng = lambda opt: tuple(int(x, 0) for x in a[a.index(opt) + 1].split('-')) if opt in a else None
    refs, vals = rng('--refs-from'), rng('--values')
    minn = int(a[a.index('--min') + 1]) if '--min' in a else 1
    done = set()
    for addr, d in mem.words():
        if refs and not (refs[0] <= addr < refs[1]):
            continue
        if d in done or d & 3:
            continue
        nodes = walk(mem, d)
        if not nodes or len(nodes) < minn:
            continue
        if vals and not all(v0 is not None and vals[0] <= v0 < vals[1] for _, v0, _ in nodes):
            continue
        done.add(d)
        print(f'QMap at 0x{addr:08x} -> QMapData 0x{d:08x}, {len(nodes)} entries:')
        for k, v0, v1 in nodes:
            print(f'   {k:>6} -> {v0:>6}   (next word {v1:#x})')


def selftest():
    # synthetic QMap {1: 101, 2: 102, 3: 103} at 0x1000: d at 0x1100, root node 2 with children 1 and 3
    import tempfile
    base, d, n1, n2, n3 = 0x1000, 0x1100, 0x1200, 0x1220, 0x1240
    mem = bytearray(0x300)
    put = lambda a, *w: struct.pack_into('<%dI' % len(w), mem, a - base, *w)
    put(0x1000, d)                                  # the QMap object (pointer to its data)
    put(d, 1, 3, 0, n2, 0, n1)                      # ref, size, header{p, left=root, right}, mostLeft
    put(n2, d + 8, n1, n3, 2, 102, 0)               # node: parent|color, left, right, key, value, pad
    put(n1, n2, 0, 0, 1, 101, 0)
    put(n3, n2, 0, 0, 3, 103, 0)
    with tempfile.TemporaryDirectory() as t:
        open(os.path.join(t, 'mem-%08x-%08x.bin' % (base, base + len(mem))), 'wb').write(mem)
        got = [(k, v) for k, v, _ in walk(Mem(t), d)]
    assert got == [(1, 101), (2, 102), (3, 103)], got
    print('selftest ok')


if __name__ == '__main__':
    if sys.argv[1:] == ['--selftest']:
        sys.exit(selftest())
    main()
