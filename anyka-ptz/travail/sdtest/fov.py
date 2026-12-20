#!/usr/bin/env python3
# fov.py - horizontal shift between snapshots (phase correlation) -> horizontal field of view
import subprocess, sys
import numpy as np

W, H = 480, 270   # downscaled for speed

def load(path):
    raw = subprocess.run(["ffmpeg", "-loglevel", "quiet", "-i", path, "-vf", f"scale={W}:{H}",
                          "-f", "rawvideo", "-pix_fmt", "gray", "-"], capture_output=True, check=True).stdout
    img = np.frombuffer(raw, np.uint8).reshape(H, W).astype(np.float64)
    img -= img.mean()
    return img * np.outer(np.hanning(H), np.hanning(W))

def shift(a, b):
    F = np.fft.fft2(a) * np.conj(np.fft.fft2(b))
    r = np.fft.ifft2(F / (np.abs(F) + 1e-9)).real
    y, x = np.unravel_index(np.argmax(r), r.shape)
    if x > W // 2: x -= W
    if y > H // 2: y -= H
    return x, y, r.max()

steps, deg_per_step = 200, 360.0 / 4096
a, b, c = (load(f"/work/snap/fov_{k}.jpg") for k in "abc")
for name, (p, q) in (("centre -> +200", (a, b)), ("centre -> -200", (a, c))):
    dx, dy, peak = shift(p, q)
    px = abs(dx) * 1920 / W
    hfov = 1920 / px * steps * deg_per_step if px else float("nan")
    print(f"{name}: dx={dx} px@{W} ({px:.0f} px@1920), dy={dy}, peak={peak:.3f} -> HFOV ~ {hfov:.1f} deg")
