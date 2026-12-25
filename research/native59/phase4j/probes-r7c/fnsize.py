#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7C): new file, not Codex code. Function sizes and 16 KiB text pages of bench binaries (nm -n:
# a function's size is the distance to the next symbol in __text, alignment padding included).
#   fnsize.py sizes BIN_A BIN_B          per-function size change A -> B (only functions that differ) and __text size
#   fnsize.py pages BIN [SET]            the 16 KiB pages each function covers; SET = enc|dec: the pages covered by the
#                                         functions of that side (by name, see SIDE below)
import subprocess, sys, re

PAGE = 16384

def syms(b):
    out = subprocess.run(["nm", "-n", b], capture_output=True, text=True).stdout.split("\n")
    s = []
    for ln in out:
        p = ln.split()
        if len(p) == 3 and p[1] in ("t", "T"):
            s.append((int(p[0], 16), p[2]))
    sec = subprocess.run(["size", "-m", "-l", b], capture_output=True, text=True).stdout
    m = re.search(r"Section __text: (\d+) \(addr 0x([0-9a-f]+)", sec)
    tsize, taddr = int(m.group(1)), int(m.group(2), 16)
    res = []
    for i, (a, n) in enumerate(s):
        end = s[i + 1][0] if i + 1 < len(s) else taddr + tsize
        res.append((n, a, end - a))
    return res, tsize, taddr

# Which side runs a function (by name). Decoder only: the model decoders, the inverse, the frame's decode paths.
DEC = re.compile(r"^_(dec_|pjm_dec|seg_decode|b4_unpack|b4_inverse|b4_decode_heap|mask_walk|mw_|rule_|run_walk|walk|"
                 r"links|histogram|hist_c|fill_c|visit|decode|j_links_pass|j_two_pass|prepare|check|kolmo_krans_decompress|"
                 r"j_decode_bound|inv_|chain)")

def side(n):
    return "dec" if DEC.match(n) else "enc"

def main():
    if sys.argv[1] == "sizes":
        a, ta, _ = syms(sys.argv[2]); b, tb, _ = syms(sys.argv[3])
        da = {n: z for n, _, z in a}; db = {n: z for n, _, z in b}
        tot = 0
        for n in sorted(set(da) | set(db)):
            x, y = da.get(n, 0), db.get(n, 0)
            if x != y:
                print("%-32s %7d -> %7d  %+7d" % (n, x, y, y - x)); tot += y - x
        print("__text %d -> %d (%+d bytes, %+.1f KiB)" % (ta, tb, tb - ta, (tb - ta) / 1024))
    else:
        r, t, ta = syms(sys.argv[2])
        want = sys.argv[3] if len(sys.argv) > 3 else None
        pages = set()
        for n, a, z in r:
            if want and side(n) != want:
                continue
            p0, p1 = a // PAGE, (a + max(z, 1) - 1) // PAGE
            pages.update(range(p0, p1 + 1))
            if not want:
                print("%-32s %#x %6d %-3s pages %d-%d" % (n, a, z, side(n), p0 & 0xffff, p1 & 0xffff))
        if want:
            print("%s: %d functions' pages: %d (%s)" % (want, sum(1 for n, _, _ in r if side(n) == want), len(pages),
                  " ".join(str(p & 0xffff) for p in sorted(pages))))

main()
