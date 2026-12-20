#!/usr/bin/env python3
"""Convert a raw /dev/fb0 dump from the unit to PNG (stdlib + numpy; Pillow is not in the venv).
fb0 is 32 bpp little-endian BGRX, 1920x1440 = two 1920x720 buffers (see /sys/class/graphics/fb0/*).
Usage: fb2png.py <dump.raw> <out.png> [width height]   -> both buffers stacked, at half size"""
import struct, sys, zlib
import numpy as np


def write_png(path, rgb):
    h, w, _ = rgb.shape
    rows = b"".join(b"\x00" + rgb[y].tobytes() for y in range(h))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(rows, 6)) + chunk(b"IEND", b""))


if __name__ == "__main__":
    w, h = (int(sys.argv[3]), int(sys.argv[4])) if len(sys.argv) > 4 else (1920, 1440)
    raw = np.fromfile(sys.argv[1], dtype=np.uint8).reshape(h, w, 4)
    write_png(sys.argv[2], np.ascontiguousarray(raw[::2, ::2, [2, 1, 0]]))
