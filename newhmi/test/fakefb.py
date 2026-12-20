#!/usr/bin/env python3
"""Fake /dev/fb0 for camera-fill-check.sh: parkaid's two top views as on the car (hatch round the car, ground below),
scaled by our placement (ReverseCamera::placement), with the ground moving up as when reversing.
Usage: fakefb.py <out.raw> <seconds> [composite <shot.png> <out.png>]
  writes a 1920x720 BGRX frame every 100 ms (ground 6 px up per frame), or with `composite` lays the HMI's
  screenshot (alpha) over the last frame for a picture of the whole screen."""
import os, subprocess, sys, time
import numpy as np

VIEWS = [(41, 0, 861, 559, 314), (953, 0, 330, 559, 405)]  # in parkaid's 1344x648 buffer: x, y, w, h, hatch (kViews)
PX, PY, PW = 0, 10, 1680  # placement (ReverseCamera::placement default, x1.25)
BW, BH = 1344, 648


rng = np.random.default_rng(1)
WORLD = rng.integers(0, 256, (8000 // 8, 1920 // 8)).astype(float)  # coarse noise, ground like asphalt
WORLD = np.kron(WORLD, np.ones((8, 8)))
for _ in range(3):  # smooth it a little
    WORLD = (WORLD + np.roll(WORLD, 3, 0) + np.roll(WORLD, 3, 1) + np.roll(WORLD, -3, 0)) / 4


def frame(offset):
    surf = np.zeros((BH, BW, 3), np.uint8)
    yy, xx = np.mgrid[0:BH, 0:BW]
    for x, y, w, h, hatch in VIEWS:
        g = yy[y:y + h, x:x + w] + offset  # ground coordinates: moves up as offset grows
        gx = xx[y:y + h, x:x + w]
        ground = WORLD[g % 8000, gx].astype(np.uint8)
        ground[(g // 150) % 4 == 0] = 220  # painted lines across
        v = np.stack([ground] * 3, -1)
        stripes = ((xx[y:y + hatch, x:x + w] + yy[y:y + hatch, x:x + w]) // 40) % 2
        v[:hatch] = np.where(stripes[..., None] == 1, [90, 100, 108], [24, 34, 44])
        surf[y:y + h, x:x + w] = v
    s = PW / BW
    sy = ((np.arange(720) - PY) / s).astype(int)
    sx = ((np.arange(1920) - PX) / s).astype(int)
    out = surf[np.clip(sy, 0, BH - 1)][:, np.clip(sx, 0, BW - 1)]
    out[(sy < 0) | (sy >= BH)] = 0
    out[:, (sx < 0) | (sx >= BW)] = 0
    return out


def bgrx(rgb):
    return np.concatenate([rgb[..., ::-1], np.full(rgb.shape[:2] + (1,), 255, np.uint8)], -1).tobytes()


def read_png(path):  # RGBA through ffmpeg
    raw = subprocess.run(["ffmpeg", "-loglevel", "error", "-i", path, "-f", "rawvideo", "-pix_fmt", "rgba", "-"],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.uint8).reshape(720, 1920, 4)


if __name__ == "__main__":
    out = sys.argv[1]
    if len(sys.argv) > 3 and sys.argv[3] == "composite":
        sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", "scripts"))
        from fb2png import write_png
        bg = np.frombuffer(open(out, "rb").read(), np.uint8).reshape(720, 1920, 4)[..., 2::-1].astype(float)
        shot = read_png(sys.argv[4]).astype(float)
        a = shot[..., 3:4] / 255 if shot.shape[2] == 4 else 1.0
        write_png(sys.argv[5], (shot[..., :3] * a + bg * (1 - a)).astype(np.uint8))
        sys.exit(0)
    end, offset = time.time() + float(sys.argv[2]), 0
    open(out, "wb").write(bgrx(frame(0)))
    with open(out, "r+b") as f:  # in place: nachmi-hmi keeps it mapped
        while time.time() < end:
            f.seek(0); f.write(bgrx(frame(offset))); f.flush()
            offset += 6
            time.sleep(0.1)
