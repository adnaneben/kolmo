#!/usr/bin/env python3
"""A synthetic colour photograph as a binary PPM (stdlib, integer arithmetic only: the same bytes everywhere).

  python3 -I benchmark/jpeg/synth_ppm.py WIDTH HEIGHT SEED out.ppm

Smooth colour fields (bilinear over a coarse random grid), two discs with soft edges, a striped patch and mild
noise: enough structure for every part of the kjpg model (flat blocks, edges, texture) in a few kilobytes of JPEG.
The source of the test images under tests/jpeg (benchmark/jpeg/make_variants.sh).
"""
import random, sys

def main():
    W, H, seed, out = int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
    rng = random.Random(seed)
    G = 16
    gw, gh = W // G + 2, H // G + 2
    grid = [[[rng.randrange(256) for _ in range(3)] for _ in range(gw)] for _ in range(gh)]
    discs = [(rng.randrange(W), rng.randrange(H), rng.randrange(8, max(9, min(W, H) // 3)), [rng.randrange(256) for _ in range(3)]) for _ in range(2)]
    px = bytearray(W * H * 3)
    for y in range(H):
        gy, fy = y // G, y % G
        for x in range(W):
            gx, fx = x // G, x % G
            for c in range(3):
                a = grid[gy][gx][c] * (G - fx) + grid[gy][gx + 1][c] * fx
                b = grid[gy + 1][gx][c] * (G - fx) + grid[gy + 1][gx + 1][c] * fx
                v = (a * (G - fy) + b * fy) // (G * G)
                for cx, cy, r, col in discs:
                    d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy)
                    if d2 < r * r: v = (v + 3 * col[c]) // 4 if d2 > (r - 2) * (r - 2) else col[c]
                if x > W * 2 // 3 and y > H * 2 // 3 and ((x + y) // 3) & 1: v = v * 3 // 4
                v += rng.randrange(-6, 7)
                px[(y * W + x) * 3 + c] = 0 if v < 0 else 255 if v > 255 else v
    with open(out, "wb") as f:
        f.write(b"P6\n%d %d\n255\n" % (W, H)); f.write(px)

main()
