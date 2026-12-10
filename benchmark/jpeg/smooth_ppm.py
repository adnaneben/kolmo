#!/usr/bin/env python3
"""Smooth synthetic pictures as binary PPM (stdlib, integers only): content a general model codes very well as JPEG.
usage: smooth_ppm.py KIND WIDTH HEIGHT out.ppm   (KIND: hgrad dgrad flat wave radial steps)"""
import sys

ISIN = [0, 25, 50, 74, 98, 121, 142, 162, 181, 198, 213, 226, 237, 245, 251, 255, 256]   # 256 sin(i pi/32)


def isin(t):   # 256 sin(2 pi t / 64)
    t %= 64; s = 1
    if t >= 32: t -= 32; s = -1
    if t > 16: t = 32 - t
    return s * ISIN[t]


def main():
    kind, W, H, out = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
    px = bytearray(W * H * 3); i = 0
    for y in range(H):
        for x in range(W):
            if kind == "hgrad": r = g = b = x * 255 // (W - 1)
            elif kind == "dgrad": r = (x + y) * 255 // (W + H - 2); g = 255 - r; b = y * 255 // (H - 1)
            elif kind == "flat": r, g, b = 90, 140, 200
            elif kind == "wave": r = 128 + isin(x // 4) * 100 // 256; g = 128 + isin(y // 4) * 100 // 256; b = 128
            elif kind == "radial":
                d = ((x - W // 2) ** 2 + (y - H // 2) ** 2) * 255 // ((W // 2) ** 2 + (H // 2) ** 2); r = g = 255 - d; b = d
            else: r = g = b = (x // 64) * 32 + (y // 64) * 8   # steps: flat tiles on block boundaries
            px[i] = r & 255; px[i + 1] = g & 255; px[i + 2] = b & 255; i += 3
    open(out, "wb").write(b"P6\n%d %d\n255\n" % (W, H) + bytes(px))


main()
