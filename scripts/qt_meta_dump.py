#!/usr/bin/env python3
"""Dump Qt 5 moc meta-objects (properties, signals, slots, invokables, enums, classinfo) from an ARM32 ELF.

Static: reads the exported `*staticMetaObjectE` symbols and decodes the moc tables (revision 7, Qt 5.5).
Works on stripped .so files and -rdynamic executables; nothing is executed.

usage: qt_meta_dump.py ELF [--filter REGEX] [--json]   |   qt_meta_dump.py --selftest
"""
import json
import re
import struct
import sys

import lief

QT_TYPES = {
    1: 'bool', 2: 'int', 3: 'uint', 4: 'qlonglong', 5: 'qulonglong', 6: 'double', 7: 'QChar', 8: 'QVariantMap',
    9: 'QVariantList', 10: 'QString', 11: 'QStringList', 12: 'QByteArray', 13: 'QBitArray', 14: 'QDate',
    15: 'QTime', 16: 'QDateTime', 17: 'QUrl', 18: 'QLocale', 19: 'QRect', 20: 'QRectF', 21: 'QSize',
    22: 'QSizeF', 23: 'QLine', 24: 'QLineF', 25: 'QPoint', 26: 'QPointF', 27: 'QRegExp', 28: 'QVariantHash',
    29: 'QEasingCurve', 30: 'QUuid', 31: 'void*', 32: 'long', 33: 'short', 34: 'char', 35: 'ulong',
    36: 'ushort', 37: 'uchar', 38: 'float', 39: 'QObject*', 40: 'schar', 41: 'QVariant', 42: 'QModelIndex',
    43: 'void', 44: 'QRegularExpression', 45: 'QJsonValue', 46: 'QJsonObject', 47: 'QJsonArray',
    48: 'QJsonDocument', 49: 'QByteArrayList', 50: 'QPersistentModelIndex', 51: 'std::nullptr_t',
    64: 'QFont', 65: 'QPixmap', 66: 'QBrush', 67: 'QColor', 68: 'QPalette', 69: 'QIcon', 70: 'QImage',
    71: 'QPolygon', 72: 'QRegion', 73: 'QBitmap', 74: 'QCursor', 75: 'QKeySequence', 76: 'QPen',
    77: 'QTextLength', 78: 'QTextFormat', 79: 'QMatrix', 80: 'QTransform', 81: 'QMatrix4x4',
    82: 'QVector2D', 83: 'QVector3D', 84: 'QVector4D', 85: 'QQuaternion', 86: 'QPolygonF',
}
METHOD_KIND = {0x00: 'method', 0x04: 'signal', 0x08: 'slot', 0x0c: 'constructor'}
ACCESS = {0: 'private', 1: 'protected', 2: 'public'}
P_READ, P_WRITE, P_RESET, P_CONST, P_NOTIFY, P_REVISIONED = 0x1, 0x2, 0x4, 0x400, 0x400000, 0x800000


class Image:
    def __init__(self, path):
        self.elf = lief.ELF.parse(path)
        self.segs = [(s.virtual_address, s.virtual_address + s.physical_size, bytes(s.content))
                     for s in self.elf.segments if s.type == lief.ELF.Segment.TYPE.LOAD]
        # address -> symbol name, for pointers that are relocated against external symbols (superdata)
        self.reloc_sym = {r.address: r.symbol.name for r in self.elf.dynamic_relocations if r.has_symbol}
        self.sym_at = {s.value: s.name for s in self.elf.dynamic_symbols if s.value}

    def read(self, addr, n):
        for lo, hi, data in self.segs:
            if lo <= addr and addr + n <= hi:
                return data[addr - lo:addr - lo + n]
        raise ValueError(f'address {addr:#x} not in a loaded segment')

    def u32(self, addr):
        return struct.unpack('<I', self.read(addr, 4))[0]


def demangle_meta(sym):
    # _ZN<len><name>...16staticMetaObjectE -> Class::Name
    parts, s = [], sym[3:] if sym.startswith('_ZN') else sym
    while s and s[0].isdigit():
        n = int(re.match(r'\d+', s).group())
        s = s[len(str(n)):]
        parts.append(s[:n])
        s = s[n:]
    return '::'.join(parts[:-1])


def decode(img, addr):
    superdata, stringdata, data = img.u32(addr), img.u32(addr + 4), img.u32(addr + 8)
    sup = img.reloc_sym.get(addr) or img.sym_at.get(superdata)
    sup = demangle_meta(sup) if sup else None

    def string(i):
        ref, size, alloc, off = struct.unpack('<iiIi', img.read(stringdata + 16 * i, 16))
        return img.read(stringdata + 16 * i + off, size).split(b'\0')[0].decode('utf-8', 'replace')  # moc strings never hold NUL

    d = lambda i: img.u32(data + 4 * i)
    rev = d(0)
    if rev < 7:
        raise ValueError(f'moc revision {rev} not supported')
    typename = lambda t: string(t & 0x7fffffff) if t & 0x80000000 else QT_TYPES.get(t, f'<metatype {t}>')
    cls = {'class': string(d(1)), 'super': sup, 'classinfo': {}, 'methods': [], 'properties': [], 'enums': []}
    for k in range(d(2)):
        cls['classinfo'][string(d(d(3) + 2 * k))] = string(d(d(3) + 2 * k + 1))
    for k in range(d(4)):
        name, argc, params, tag, flags = (d(d(5) + 5 * k + j) for j in range(5))
        ret = typename(d(params))
        args = [(typename(d(params + 1 + a)), string(d(params + 1 + argc + a))) for a in range(argc)]
        cls['methods'].append({'kind': METHOD_KIND.get(flags & 0x0c), 'access': ACCESS.get(flags & 0x03),
                               'name': string(name), 'return': ret, 'args': args})
    pc = d(6)
    notify_base = d(7) + 3 * pc
    for k in range(pc):
        name, ptype, flags = (d(d(7) + 3 * k + j) for j in range(3))
        p = {'name': string(name), 'type': typename(ptype),
             'read': bool(flags & P_READ), 'write': bool(flags & P_WRITE),
             'constant': bool(flags & P_CONST), 'notify': None}
        if flags & P_NOTIFY:
            p['notify'] = d(notify_base + k)  # index into methods (signals come first)
        cls['properties'].append(p)
    for p in cls['properties']:
        if p['notify'] is not None and p['notify'] < len(cls['methods']):
            p['notify'] = cls['methods'][p['notify']]['name']
    for k in range(d(8)):
        name, flags, count, edata = (d(d(9) + 4 * k + j) for j in range(4))
        cls['enums'].append({'name': string(name), 'flags': bool(flags & 1),
                             'values': [(string(d(edata + 2 * v)), struct.unpack('<i', struct.pack('<I', d(edata + 2 * v + 1)))[0])
                                        for v in range(count)]})
    return cls


def dump(path, flt=None):
    img = Image(path)
    out = []
    for s in img.elf.dynamic_symbols:
        if s.name.endswith('staticMetaObjectE') and s.value and s.shndx != 0:
            name = demangle_meta(s.name)
            if flt and not re.search(flt, name):
                continue
            try:
                out.append(decode(img, s.value))
            except Exception as e:  # keep going: one odd object must not hide the rest
                out.append({'class': name, 'error': str(e)})
    return sorted(out, key=lambda c: c['class'])


def fmt(c):
    if 'error' in c:
        return f"class {c['class']}: ERROR {c['error']}\n"
    lines = [f"class {c['class']}" + (f" : {c['super']}" if c['super'] else '')]
    for k, v in c['classinfo'].items():
        lines.append(f'  classinfo {k} = {v}')
    for e in c['enums']:
        lines.append(f"  enum {e['name']} {{ " + ', '.join(f'{n}={v}' for n, v in e['values']) + ' }')
    for p in c['properties']:
        acc = ('R' if p['read'] else '') + ('W' if p['write'] else '') + (' CONST' if p['constant'] else '')
        lines.append(f"  property {p['type']} {p['name']} [{acc}]" + (f" notify {p['notify']}" if p['notify'] else ''))
    for m in c['methods']:
        args = ', '.join(f'{t} {n}'.strip() for t, n in m['args'])
        lines.append(f"  {m['kind']:<6} {m['return']} {m['name']}({args})" + ('' if m['access'] == 'public' else f" [{m['access']}]"))
    return '\n'.join(lines) + '\n'


def selftest():
    # QTimer in the firmware's own QtCore has a known, stable meta-object
    import os
    core = os.path.realpath(os.path.join(os.environ['NACHMI_ROOTFS'], 'usr/lib/libQt5Core.so.5'))
    t = dump(core, '^QTimer$')[0]
    assert t['super'] == 'QObject', t
    assert [p['name'] for p in t['properties']] == ['singleShot', 'interval', 'remainingTime', 'timerType', 'active'], t
    assert {m['name'] for m in t['methods']} >= {'timeout', 'start', 'stop'}, t
    print('selftest ok')


if __name__ == '__main__':
    if sys.argv[1:] == ['--selftest']:
        sys.exit(selftest())
    args = sys.argv[1:]
    flt = args[args.index('--filter') + 1] if '--filter' in args else None
    res = dump(args[0], flt)
    if '--json' in args:
        json.dump(res, sys.stdout, indent=1)
    else:
        sys.stdout.write('\n'.join(fmt(c) for c in res))
