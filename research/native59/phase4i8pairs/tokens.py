"""Independent pure-Python token inspector for the single-block KLZMA body of an S-clean frame.

Written from M (8e2d1502) src/algo/klzma.c: the decoder at lines 823-903 and the state, probability and
range-coder functions above it. It reads bytes that were already emitted. It invokes no native decoder
or encoder and does not run on import. The body starts at frame offset 52 (32 header, 16 index, 4 plan).

Per token it records kind, start, length, actual distance, the normalization count k_i (range
normalization bytes consumed after the five initialization bytes) and the range before and after.
"""
# SPDX-License-Identifier: Apache-2.0
import math

KM_PB, KM_ONE, KM_MOVE, KM_TOP = 11, 1 << 11, 5, 1 << 24
HEADER_BYTES = 52
KINDS = ("L", "M", "R0", "R1", "R2", "R3", "S")
CREDIT_MIN, COVERAGE_MIN = 985, 0.5


class TokenError(Exception):
    """The body is not an encoder-produced single-block KLZMA stream of the expected shape."""


def st_lit(s):
    return 0 if s < 4 else s - 3 if s < 10 else s - 6


def st_match(s):
    return 7 if s < 7 else 10


def st_rep(s):
    return 8 if s < 7 else 11


def st_short(s):
    return 9 if s < 7 else 11


class Coder:
    """The decoder's range coder, instrumented. k counts normalizations since the last reset."""

    def __init__(self, body):
        self.b, self.n, self.ip = body, len(body), 6
        self.range, self.k, self.over = 0xFFFFFFFF, 0, 0
        self.code = int.from_bytes(body[1:6], "big") & 0xFFFFFFFF

    def norm(self):
        if self.range < KM_TOP:
            self.range <<= 8
            if self.ip < self.n:
                byte = self.b[self.ip]
            else:
                byte, self.over = 0, self.over + 1
            self.code = ((self.code << 8) | byte) & 0xFFFFFFFF
            self.ip += 1
            self.k += 1
            if self.range < KM_TOP:
                raise TokenError("range still below 2^24 after one normalization")

    def bit(self, probs, i):
        p = probs[i]
        bound = (self.range >> KM_PB) * p
        if self.code < bound:
            self.range = bound
            probs[i] = p + ((KM_ONE - p) >> KM_MOVE)
            b = 0
        else:
            self.code -= bound
            self.range -= bound
            probs[i] = p - (p >> KM_MOVE)
            b = 1
        self.norm()
        return b

    def tree(self, probs, nb):
        m = 1
        for _ in range(nb):
            m = (m << 1) | self.bit(probs, m)
        return m - (1 << nb)

    def rtree(self, probs, nb):
        m, v = 1, 0
        for i in range(nb):
            b = self.bit(probs, m)
            m = (m << 1) | b
            v |= b << i
        return v

    def direct(self, nb):
        x = 0
        for _ in range(nb):
            self.range >>= 1
            bit = 1 if self.code >= self.range else 0
            if bit:
                self.code -= self.range
            x = (x << 1) | bit
            self.norm()
        return x


def new_len():
    return {"choice": [KM_ONE // 2], "choice2": [KM_ONE // 2], "low": [[KM_ONE // 2] * 8 for _ in range(16)],
            "mid": [[KM_ONE // 2] * 8 for _ in range(16)], "high": [KM_ONE // 2] * 256}


def read_len(rc, model, ps):
    if not rc.bit(model["choice"], 0):
        return rc.tree(model["low"][ps], 3) + 2
    if not rc.bit(model["choice2"], 0):
        return rc.tree(model["mid"][ps], 3) + 8 + 2
    return rc.tree(model["high"], 8) + 16 + 2


def check_layout(frame, n):
    """Selected one-block layout: CZN1 v12, one block, codec 24, flag 0, zero plan, length 52+coded."""
    if len(frame) < HEADER_BYTES + 6 or frame[:4] != b"CZN1" or frame[4] != 12:
        raise TokenError("not a CZN1 version 12 frame")
    u = lambda s, w: int.from_bytes(frame[s:s + w], "little")  # noqa: E731
    if u(12, 8) != n or u(20, 4) != 1:
        raise TokenError("not a single block of the expected raw length")
    raw, comp, codec, flag = u(32, 4), u(36, 4), frame[44], frame[45]
    if (raw, codec, flag) != (n, 24, 0) or comp != len(frame) - 48 or frame[48:52] != bytes(4):
        raise TokenError("block is not one flag-zero codec-24 block with a zero plan")
    return frame[HEADER_BYTES:]


def decode(body, n):
    """Decode the body exactly as klzma.c does. Returns (output, tokens, coder)."""
    prop = body[0]
    if prop != 93 or (prop % 9, (prop // 9) % 5, prop // 45) != (3, 0, 2):
        raise TokenError(f"property byte {prop} is not 93 (lc/lp/pb 3/0/2)")
    rc = Coder(body)
    half = KM_ONE // 2
    is_match, is_rep0_long = [half] * (12 * 16), [half] * (12 * 16)
    is_rep, is_rep0, is_rep1, is_rep2 = ([half] * 12 for _ in range(4))
    slot, spec, align = [[half] * 64 for _ in range(4)], [[half] * 32 for _ in range(14)], [half] * 16
    length_model, rep_model = new_len(), new_len()
    lit = [half] * (0x300 << 3)
    out, pos, st, reps, tokens = bytearray(n), 0, 0, [0, 0, 0, 0], []
    while pos < n:
        if rc.ip > rc.n + 4:
            raise TokenError("read past the end of the body")
        ps, before, k0, start = pos & 3, rc.range, rc.k, pos
        kind, dist = "L", 0
        if not rc.bit(is_match, st * 16 + ps):
            prev = out[pos - 1] if pos else 0
            base = 0x300 * (prev >> 5)
            sym = 1
            if st >= 7:
                if reps[0] >= pos:
                    raise TokenError("matched literal before its distance exists")
                mb, off = out[pos - reps[0] - 1], 0x100
                for _ in range(8):
                    mb <<= 1
                    mbit = mb & off
                    bit = rc.bit(lit, base + off + mbit + sym)
                    sym = (sym << 1) | bit
                    off &= mbit ^ ((bit - 1) & 0xFFFFFFFF)
            else:
                for _ in range(8):
                    sym = (sym << 1) | rc.bit(lit, base + sym)
            out[pos] = sym & 255
            pos += 1
            st = st_lit(st)
            length = 1
        else:
            if not rc.bit(is_rep, st):
                kind = "M"
                length = read_len(rc, length_model, ps)
                s = rc.tree(slot[min(length - 2, 3)], 6)
                if s < 4:
                    d = s
                else:
                    nb = (s >> 1) - 1
                    d = (2 | (s & 1)) << nb
                    if s < 14:
                        d += rc.rtree(spec[s], nb)
                    else:
                        x = rc.direct(nb - 4)
                        d += (x << 4) + rc.rtree(align, 4)
                reps = [d] + reps[:3]
                st = st_match(st)
            else:
                short = False
                if not rc.bit(is_rep0, st):
                    if not rc.bit(is_rep0_long, st * 16 + ps):
                        short = True
                    kind = "R0"
                else:
                    if not rc.bit(is_rep1, st):
                        d, kind = reps[1], "R1"
                        reps[1] = reps[0]
                    else:
                        if not rc.bit(is_rep2, st):
                            d, kind = reps[2], "R2"
                        else:
                            d, kind = reps[3], "R3"
                            reps[3] = reps[2]
                        reps[2], reps[1] = reps[1], reps[0]
                    reps[0] = d
                if short:
                    if reps[0] >= pos:
                        raise TokenError("short rep reaches before the start")
                    kind, length, st = "S", 1, st_short(st)
                else:
                    length = read_len(rc, rep_model, ps)
                    st = st_rep(st)
            if reps[0] >= pos or length > n - pos:
                raise TokenError(f"copy out of bounds at {pos} (distance {reps[0] + 1}, length {length})")
            dist = reps[0] + 1
            for t in range(length):          # sequential: overlapping copies read earlier output
                out[pos + t] = out[pos + t - dist]
            pos += length
        tokens.append([kind, start, length, dist, rc.k - k0, before, rc.range])
    return bytes(out), tokens, rc


def build_marks(family, design, n):
    """Required distance per destination byte (0: unmarked). P and H only; J has no mask."""
    if family == "P":
        want = [0] * n
        pi = design["P"]["pi"]
        for k in range(32):
            dest, dist = 768 * (32 + k), 768 * (32 + k - pi[k])
            for j in range(192):
                want[dest + j] = dist
        return want
    if family == "H":
        want = [0] * n
        for a, b in design["H"]["intervals"]:
            for t in range(a + 3, b):
                want[t] = 3
        return want
    return None


def inspect(frame, n, source, marks=None):
    """Full inspection of one selected frame. Raises TokenError on any failed check."""
    body = check_layout(frame, n)
    out, tokens, rc = decode(body, n)
    if out != source:
        raise TokenError("decoded bytes differ from the input")
    total_k = sum(t[4] for t in tokens)
    if len(body) != 6 + total_k or rc.ip != rc.n or rc.over:
        raise TokenError(f"z={len(body)} is not 6+sum(k)={6 + total_k}, or the input did not end exactly")
    if sum(t[2] for t in tokens) != n:
        raise TokenError("token lengths do not sum to n")
    if n - len(body) != sum(t[2] - t[4] for t in tokens) - 6:
        raise TokenError("aggregate byte accounting fails")
    details, qsum, q_ok = [], 0.0, True
    marked_tokens = marked_u = marked_k = credit = covered = 0
    kinds = {k: {"tokens": 0, "bytes": 0} for k in KINDS}
    marked_types, marked_dist, marked_len = {}, {}, []
    long_bytes = dist3_tokens = dist3_bytes = 0
    for kind, start, length, dist, k, before, after in tokens:
        q = 8 * k + math.log2(before / after)
        q_ok = q_ok and q / 8 < k + 1
        qsum += q
        kinds[kind]["tokens"] += 1
        kinds[kind]["bytes"] += length
        if kind != "L" and length >= 16:
            long_bytes += length
        if kind != "L" and dist == 3:
            dist3_tokens, dist3_bytes = dist3_tokens + 1, dist3_bytes + length
        u = 0
        if marks is not None and kind != "L":
            u = sum(1 for t in range(start, start + length) if marks[t] == dist)
        if u:
            marked_tokens += 1
            marked_u += u
            marked_k += k
            credit += u - k - 1
            marked_types[kind] = marked_types.get(kind, 0) + 1
            marked_dist[str(dist)] = marked_dist.get(str(dist), 0) + 1
            marked_len.append(length)
        details.append([kind, start, length, dist, k, before, after, u])
    summary = {"ok": True, "z": len(body), "n": n, "sum_k": total_k, "sum_length": n, "tokens": len(tokens),
               "kinds": kinds, "q_total_bits": round(qsum, 3), "q_bound_ok": q_ok,
               "copy_bytes": sum(v["bytes"] for k, v in kinds.items() if k != "L"),
               "literal_bytes": kinds["L"]["bytes"], "long_copy_bytes_16plus": long_bytes,
               "long_copy_fraction": round(long_bytes / n, 10),
               "distance3": {"tokens": dist3_tokens, "bytes": dist3_bytes}}
    if marks is not None:
        target = sum(1 for w in marks if w)
        covered = marked_u
        coverage = covered / target if target else 0.0
        summary.update(target_total=target, covered_bytes=covered, marked_tokens=marked_tokens,
                       marked_u=marked_u, marked_k=marked_k, credit=credit, coverage=round(coverage, 10),
                       marked_type_counts=marked_types, marked_distance_counts=marked_dist,
                       marked_length_min=min(marked_len) if marked_len else None,
                       marked_length_max=max(marked_len) if marked_len else None,
                       material=bool(coverage >= COVERAGE_MIN and credit >= CREDIT_MIN))
    else:
        summary["material"] = False
    return {"summary": summary, "details": details}
