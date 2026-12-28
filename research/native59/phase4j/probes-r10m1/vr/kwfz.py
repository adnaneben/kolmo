# SPDX-License-Identifier: Apache-2.0
# kwfz.py: verify:R10-review's container-level differential fuzz of lane SC's shell (CLAUDE 2026-12-27
# (verify:R10-review), new file, test only, not Codex code). Run with python3 -I.
#
#   kwfz.py WORKDIR BASE_SHELL R10_SHELL NMUT SEED [SIZES]
#
# The two shells are the same build of cli.c from the two trees (verify.sh: ASan+UBSan, and variants with small
# kwrap segments, KW_SEG_MAX 150,000, so that one file has many segments, coded and stored ones mixed, and a variant
# whose kw_cap() is n/2 so that incompressible segments are DECLINED, z = 0, and take the shell's own chain).
# For each generated input (sizes in SIZES, contents mixing text and random runs) and each policy in turn
# (KW_POLICY 0-12) and thread count (KW_THREADS 1, 3, 4):
#   1. both shells compress: exit codes equal and the .kwb files byte-identical (SC: "whole KWB1 files identical");
#   2. both decompress it: exact;
#   3. NMUT mutated copies of the .kwb (bit flips anywhere, in the container header, the segment words, the
#      container CRC, a frame's CRC word, the stored/coded bit; truncation; extension; zeroed runs) are decompressed
#      by both shells at KW_THREADS 1 or 4: exit codes equal, and when both accept, outputs identical. An ASan/UBSan
#      report makes the exit code differ from the other side's (or both 1 with the report text), and is listed.
import os, random, subprocess, sys

work, base, r10, nmut, seed = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), int(sys.argv[5])
sizes = [int(s) for s in sys.argv[6].split(',')] if len(sys.argv) > 6 else [0, 1, 1000, 149999, 150000, 150001, 300000, 450001, 700000]
rng = random.Random(seed)
os.makedirs(work, exist_ok=True)
words = [b"the ", b"of ", b"and ", b"compress ", b"block ", b"frame ", b"\n", b"42 ", b"{\"k\":", b"},"]

def content(n, k):
    out = bytearray()
    while len(out) < n:
        m = rng.choice([1000, 20000, 90000])
        if (k + len(out) // 100000) % 3 == 2:
            out += rng.randbytes(m)
        elif k % 2:
            while m > 0:
                w = rng.choice(words); out += w; m -= len(w)
        else:
            out += bytes([rng.randrange(256)]) * m
    return bytes(out[:n])

def run(shell, mode, src, dst, policy, threads):
    env = dict(os.environ, KW_POLICY=str(policy), KW_THREADS=str(threads), ASAN_OPTIONS="detect_leaks=0:abort_on_error=0:exitcode=99:allocator_may_return_null=1",
               UBSAN_OPTIONS="halt_on_error=1:exitcode=98:print_stacktrace=1")
    p = subprocess.run([shell, mode, src, dst], env=env, capture_output=True)
    err = p.stderr.decode(errors="replace")
    san = "ERROR: AddressSanitizer" in err or "runtime error" in err  # a WARNING (allocator_may_return_null) is not a report
    return p.returncode, san, err

def rd(p):
    try:
        with open(p, "rb") as f: return f.read()
    except OSError: return None

def mutate(b):
    b = bytearray(b)
    z = len(b)
    op = rng.randrange(11)
    if op <= 1:
        for _ in range(rng.randint(1, 3)): i = rng.randrange(z); b[i] ^= 1 << rng.randrange(8)
    elif op == 2: i = rng.randrange(16); b[i] ^= 1 << rng.randrange(8)                       # container header
    elif op == 3: i = z - 4 + rng.randrange(4); b[i] ^= 1 << rng.randrange(8)                # container CRC
    elif op == 4 and z > 40: i = 16 + 4 + 12 + rng.randrange(4); b[i] ^= 1 << rng.randrange(8)  # first frame's CRC word
    elif op == 5 and z > 20: b[19] ^= 0x80                                                   # first segment's coded bit
    elif op == 6: b = b[:rng.randrange(z)]                                                   # truncated
    elif op == 7: b += rng.randbytes(rng.randint(1, 40))                                     # extended
    elif op == 8:
        i = rng.randrange(z); l = rng.randint(1, 32); b[i:i + l] = bytes(len(b[i:i + l]))
    elif op == 9 and z > 24:                                                                 # a later segment word: walk the words
        pos, words_at = 16, []
        while pos + 4 <= z - 4:
            w = int.from_bytes(b[pos:pos + 4], "little"); words_at.append(pos); pos += 4 + (w & 0x7fffffff)
        i = rng.choice(words_at) + rng.randrange(4); b[i] ^= 1 << rng.randrange(8)
    else: i = rng.randrange(z); b[i] = rng.randrange(256)
    return bytes(b), op

fails, cases, muts, accepted, sanrep = 0, 0, 0, 0, 0
log = open(os.path.join(work, "kwfz.log"), "w")
def bad(msg):
    global fails
    fails += 1
    print("FAIL " + msg); log.write("FAIL " + msg + "\n"); log.flush()

for si, n in enumerate(sizes):
    x = content(n, si)
    src = os.path.join(work, "in.bin")
    with open(src, "wb") as f: f.write(x)
    policy, threads = (seed + si) % 13, [1, 3, 4][si % 3]
    kb, kr = os.path.join(work, "b.kwb"), os.path.join(work, "r.kwb")
    (eb, sb, _), (er, sr, _) = run(base, "c", src, kb, policy, threads), run(r10, "c", src, kr, policy, threads)
    cases += 1
    if eb != er or sb or sr: bad(f"compress n={n} p={policy} t={threads}: rc {eb}/{er} san {sb}/{sr}"); continue
    yb, yr = rd(kb), rd(kr)
    if yb != yr: bad(f"compress n={n} p={policy} t={threads}: .kwb files differ ({len(yb or b'')} / {len(yr or b'')})"); continue
    for sh, nm in ((base, "base"), (r10, "r10")):
        e, s, _ = run(sh, "d", kr, os.path.join(work, "o.bin"), policy, threads)
        if e or s or rd(os.path.join(work, "o.bin")) != x: bad(f"{nm} decode n={n}: rc {e} san {s}")
    log.write(f"seed n={n} p={policy} t={threads} kwb={len(yr)}\n")
    for j in range(nmut):
        m, op = mutate(yr)
        mp = os.path.join(work, "m.kwb")
        with open(mp, "wb") as f: f.write(m)
        t = 1 if j % 2 == 0 else 4
        ob, orr = os.path.join(work, "ob.bin"), os.path.join(work, "or.bin")
        for p in (ob, orr):
            if os.path.exists(p): os.remove(p)
        (eb, sb, xb), (er, sr, xr) = run(base, "d", mp, ob, policy, t), run(r10, "d", mp, orr, policy, t)
        muts += 1
        if sb or sr:
            sanrep += 1; bad(f"mut n={n} j={j} op={op}: sanitizer report base {sb} r10 {sr}\n{xb[-800:]}\n{xr[-800:]}")
        if eb != er: bad(f"mut n={n} j={j} op={op} t={t}: rc base {eb} r10 {er}")
        elif eb == 0:
            accepted += 1
            if rd(ob) != rd(orr): bad(f"mut n={n} j={j} op={op}: accepted outputs differ")
        log.write(f"mut n={n} j={j} op={op} t={t} rc={eb}/{er}\n")
    log.flush()

msg = f"KWFZ {'FAIL' if fails else 'PASS'} inputs={cases} mutated={muts} accepted_mutants={accepted} sanitizer_reports={sanrep} fails={fails}"
print(msg); log.write(msg + "\n")
sys.exit(1 if fails else 0)
