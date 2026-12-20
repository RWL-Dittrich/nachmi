#!/usr/bin/env python3
"""Minimal lzop container + LZO1X decompressor (port of Linux 3.x lib/lzo/lzo1x_decompress_safe.c).
Usage: unlzop.py <file containing an lzop stream, e.g. zImage> <out>   (no lzop/python-lzo on this host)"""
import struct, sys


def lzo1x(src, dst_len):
    out = bytearray()
    ip = 0

    def run(ip, t, base):  # zero-byte length extension
        while src[ip] == 0:
            t += 255
            ip += 1
        return t + base + src[ip], ip + 1

    def copy_match(m_pos, t):
        d = len(out) - m_pos
        if d >= t:
            out.extend(out[m_pos:m_pos + t])
        else:  # overlapping copy
            for k in range(t):
                out.append(out[m_pos + k])

    state = 0
    nxt = None
    if src[ip] > 17:
        t = src[ip] - 17
        ip += 1
        if t < 4:
            nxt = t
        else:
            out.extend(src[ip:ip + t]); ip += t
            state = 4
    while True:
        if nxt is not None:  # match_next: copy 0-3 literals
            state = nxt
            out.extend(src[ip:ip + nxt]); ip += nxt
            nxt = None
        t = src[ip]; ip += 1
        if t < 16:
            if state == 0:
                if t == 0:
                    t, ip = run(ip, 0, 15)
                t += 3
                out.extend(src[ip:ip + t]); ip += t
                state = 4
                continue
            elif state != 4:
                nxt = t & 3
                m_pos = len(out) - 1 - (t >> 2) - (src[ip] << 2); ip += 1
                copy_match(m_pos, 2)
                continue
            else:
                nxt = t & 3
                m_pos = len(out) - (1 + 0x0800) - (t >> 2) - (src[ip] << 2); ip += 1
                copy_match(m_pos, 3)
                continue
        elif t >= 64:
            nxt = t & 3
            m_pos = len(out) - 1 - ((t >> 2) & 7) - (src[ip] << 3); ip += 1
            t = (t >> 5) - 1 + 2
        elif t >= 32:
            t = (t & 31) + 2
            if t == 2:
                t, ip = run(ip, t, 31)
            v = struct.unpack_from('<H', src, ip)[0]; ip += 2
            m_pos = len(out) - 1 - (v >> 2)
            nxt = v & 3
        else:
            m_pos = len(out) - ((t & 8) << 11)
            t = (t & 7) + 2
            if t == 2:
                t, ip = run(ip, t, 7)
            v = struct.unpack_from('<H', src, ip)[0]; ip += 2
            m_pos -= v >> 2
            nxt = v & 3
            if m_pos == len(out):
                break  # end of stream
            m_pos -= 0x4000
        copy_match(m_pos, t)
    if len(out) != dst_len:
        raise ValueError(f'block size {len(out)} != {dst_len}')
    return bytes(out)


def unlzop(data):
    assert data[:9] == b'\x89LZO\x00\r\n\x1a\n', 'not an lzop stream'
    p = 9
    version, = struct.unpack_from('>H', data, p); p += 4          # version, lib_version
    if version >= 0x0940:
        p += 2                                                   # version_needed
    p += 1                                                       # method
    if version >= 0x0940:
        p += 1                                                   # level
    flags, = struct.unpack_from('>I', data, p); p += 4
    if flags & 0x800:
        p += 4                                                   # filter
    p += 8                                                       # mode, mtime_low
    if version >= 0x0940:
        p += 4                                                   # mtime_high
    p += 1 + data[p] + 4                                         # name, header checksum
    out = bytearray()
    while True:
        dst_len, = struct.unpack_from('>I', data, p); p += 4
        if dst_len == 0:
            return bytes(out)
        src_len, = struct.unpack_from('>I', data, p); p += 4
        if flags & 0x101:
            p += 4                                               # uncompressed checksum
        if src_len < dst_len and flags & 0x202:
            p += 4                                               # compressed checksum
        block = data[p:p + src_len]; p += src_len
        out += block if src_len == dst_len else lzo1x(block, dst_len)


if __name__ == '__main__':
    data = open(sys.argv[1], 'rb').read()
    magic = b'\x89LZO\x00\r\n\x1a\n'
    # A zImage also carries the magic as a constant inside its decompressor; take the first stream that decodes.
    pos = data.find(magic)
    while pos >= 0:
        try:
            out = unlzop(data[pos:])
            break
        except (ValueError, IndexError, AssertionError, struct.error):
            pos = data.find(magic, pos + 1)
    else:
        sys.exit('no decodable lzop stream found')
    open(sys.argv[2], 'wb').write(out)
    print(f'{len(out)} bytes from lzop stream at offset {pos}')
