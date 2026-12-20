#!/usr/bin/env python3
"""Rebuild the Sensor Framework signal table (ESignalId number -> SIG_ID_ name) from the vendor binary.

The navigation library fills a QHash<ESignalId, QString> in NSensorFrameWorkSignalIdStrings::NPrivate::
initializeSignalIdHash(); every entry is: ldr rX,[pc,#..]; add r0,pc,rX (name); mov/movw rY,#id;
str rY,[sp,#4]; bl QString::fromAscii_helper; bl QHash::insert.

usage: scripts/signal_ids.py > car-controls/signal-ids.txt      (needs env.sh: $NACHMI_ROOTFS, arm objdump)
"""
import os, re, struct, subprocess, sys
LIB = os.path.join(os.environ['NACHMI_ROOTFS'], 'usr/lib/ovip/Nav/libNavigationAppLogicLib.so.1.0.0')
elf = open(LIB, 'rb').read()
phoff, = struct.unpack_from('<I', elf, 0x1c); phnum, = struct.unpack_from('<H', elf, 0x2c)
segs = [struct.unpack_from('<IIIIII', elf, phoff + 32 * i) for i in range(phnum)]
def fo(va):
    for t, off, v, pa, fs, ms in segs:
        if t == 1 and v <= va < v + fs: return off + va - v
def word(va): return struct.unpack_from('<I', elf, fo(va))[0]
def cstr(va): o = fo(va); return elf[o:elf.index(b'\0', o)].decode('latin1')
lit = {}; regimm = {}; sp4 = None; s = None; out = []
sym = subprocess.run(['arm-linux-gnueabihf-nm', '-D', LIB], capture_output=True, text=True).stdout
start = int(next(l.split()[0] for l in sym.splitlines() if 'initializeSignalIdHash' in l), 16)
asm = subprocess.run(['arm-linux-gnueabihf-objdump', '-d', '-C', '--start-address=0x%x' % start,
                      '--stop-address=0x%x' % (start + 0x80000), LIB], capture_output=True, text=True).stdout
body = []
for line in asm.splitlines()[7:]:
    if re.match(r'^[0-9a-f]+ <.*>:$', line) and 'initializeSignalIdHash' not in line: break
    body.append(line)
for line in body:
    m = re.match(r'\s*([0-9a-f]+):\s+\S+\s+(\S+)\s+(.*)', line)
    if not m: continue
    a, op, args = int(m.group(1), 16), m.group(2), m.group(3)
    if op == 'ldr' and '[pc' in args:
        r = args.split(',')[0]; t = re.search(r'@ ([0-9a-f]+)', args); lit[r] = word(int(t.group(1), 16))
    elif op == 'add' and re.match(r'r0, pc, (r\d+)', args):
        r = re.match(r'r0, pc, (r\d+)', args).group(1); s = cstr((lit[r] + a + 8) & 0xffffffff)
    elif op in ('mov', 'movw') and re.match(r'(r\d+|ip|lr), #(\d+)', args):
        g = re.match(r'(r\d+|ip|lr), #(\d+)', args); regimm[g.group(1)] = int(g.group(2))
    elif op == 'movt' and re.match(r'(r\d+|ip|lr), #(\d+)', args):
        g = re.match(r'(r\d+|ip|lr), #(\d+)', args); regimm[g.group(1)] = regimm.get(g.group(1), 0) | int(g.group(2)) << 16
    elif op == 'str' and re.match(r'(r\d+|ip|lr), \[sp, #4\]', args):
        sp4 = regimm.get(re.match(r'(r\d+|ip|lr)', args).group(1))
    elif op == 'bl' and 'QHash' in args and 'insert' in args:
        if s is not None and sp4 is not None: out.append((sp4, s))
        s = None
print('# Sensor Framework signal ids (ESignalId) and their vendor names, from scripts/signal_ids.py')
print('# (libNavigationAppLogicLib initializeSignalIdHash). Not every id the car has is in this table.')
for i, n in sorted(out): print(i, n)
print(len(out), 'entries', file=sys.stderr)
# self-check: ids confirmed independently (climate handlers in ClimateApplication, car data 2026-10-29)
known = dict(out)
for i, n in ((641, 'SIG_ID_DMD_AC'), (643, 'SIG_ID_ETAT_AC_MAX'), (649, 'SIG_ID_ENTREE_AIR'), (650, 'SIG_ID_PULS_AV')):
    assert known.get(i) == n, (i, known.get(i), n)
