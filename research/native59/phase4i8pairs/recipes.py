"""K4I8-PAIR-v1 generator. Three paired families, six raw rows of 49,152 B each.

Nothing here runs on import. The only entry that produces data is generate(), which the driver
calls once, after the registration is committed and posted. A failed invariant makes the
realization invalid: it is retained and reported, and no replacement is ever drawn.
"""
# SPDX-License-Identifier: Apache-2.0
import hashlib
import json
import math
import os
import struct
from pathlib import Path

STUDY = "K4I8-PAIR-v1"
PREFIX = b"kolmo/K4I8-PAIR-v1/"
ROW_BYTES = 49152
ROW_WORDS = 32768
PAGE = 768
PREFIX_BYTES = 192
TAIL_BYTES = 576
MAX_TRIES = 32
LENGTHS = (3, 4, 16, 96)

# order, row id, family, role, seed, counts toward the quorum, treatment id
ROWS = (
    {"order": 1, "id": "P_T", "family": "P", "name": "page-reissue", "seed": 12650401,
     "role": "treatment", "counted": True, "partner": "P_C"},
    {"order": 2, "id": "P_C", "family": "P", "name": "page-reissue", "seed": 12650401,
     "role": "control", "counted": False, "partner": "P_T"},
    {"order": 3, "id": "H_T", "family": "H", "name": "adc-hold", "seed": 12650402,
     "role": "treatment", "counted": True, "partner": "H_C"},
    {"order": 4, "id": "H_C", "family": "H", "name": "adc-hold", "seed": 12650402,
     "role": "control", "counted": False, "partner": "H_T"},
    {"order": 5, "id": "J_T", "family": "J", "name": "adc-jitter", "seed": 12650403,
     "role": "treatment", "counted": False, "partner": "J_C"},
    {"order": 6, "id": "J_C", "family": "J", "name": "adc-jitter", "seed": 12650403,
     "role": "control", "counted": False, "partner": "J_T"},
)
ROW_IDS = tuple(r["id"] for r in ROWS)
FAMILY_SEEDS = {"P": 12650401, "H": 12650402, "J": 12650403}
FAMILY_LABELS = {
    "P": ["template", "tail", "order", "break/<k>/<r> (k=0..31, r=0..3)"],
    "H": ["base", "where", "even-order", "odd/<l> (l=0..15)"],
    "J": ["initial", "step", "even-order", "odd/<l> (l=0..15)"],
}


class InvalidRealization(Exception):
    """A stream draw exhausted its tries or an invariant failed. Never redraw."""


def canonical_json(value):
    """Sorted keys, UTF-8, LF, no spaces. Floats are rounded by the callers."""
    return (json.dumps(value, sort_keys=True, separators=(",", ":"), ensure_ascii=False) + "\n").encode("utf-8")


def sha256(data):
    return hashlib.sha256(data).hexdigest()


# --------------------------------------------------------------------------- streams
class Stream:
    """One labelled stream with one continuous cursor over concatenated SHA-256 blocks."""

    def __init__(self, seed, label):
        self.seed = seed
        self.label = label
        self.counter = 0
        self.buffer = bytearray()
        self.consumed = 0
        self.draws = 0
        self.rejections = 0

    def _block(self):
        message = (PREFIX + struct.pack("<I", self.seed) + b"/" + self.label.encode("ascii") +
                   b"\x00" + struct.pack("<I", self.counter))
        self.counter += 1
        return hashlib.sha256(message).digest()

    def take(self, count):
        while len(self.buffer) < count:
            self.buffer += self._block()
        out = bytes(self.buffer[:count])
        del self.buffer[:count]
        self.consumed += count
        return out

    def word(self):
        return int.from_bytes(self.take(2), "little") & 4095

    def draw(self, m):
        assert m >= 1
        limit = (1 << 32) // m * m
        for _ in range(MAX_TRIES):
            u = int.from_bytes(self.take(4), "little")
            if u < limit:
                self.draws += 1
                return u % m
            self.rejections += 1
        raise InvalidRealization(f"draw({m}) on {self.label!r} exhausted {MAX_TRIES} tries")

    def stats(self):
        return {"blocks": self.counter, "bytes": self.consumed, "draws": self.draws,
                "rejections": self.rejections}


class Family:
    """The labelled streams of one family. Each distinct label starts once at counter 0."""

    def __init__(self, seed):
        self.seed = seed
        self.streams = {}

    def get(self, label):
        if label not in self.streams:
            self.streams[label] = Stream(self.seed, label)
        return self.streams[label]

    def consumption(self):
        return {label: s.stats() for label, s in sorted(self.streams.items())}


def shuffle(stream, items):
    """In-place Fisher-Yates, i from len-1 down through 1, swapping i and draw(i+1)."""
    for i in range(len(items) - 1, 0, -1):
        j = stream.draw(i + 1)
        items[i], items[j] = items[j], items[i]


# --------------------------------------------------------------------------- packing
def pack_words(words):
    """Pairs (a,b) of 12-bit words become the three little-endian bytes of a | (b << 12)."""
    assert len(words) % 2 == 0
    out = bytearray()
    for k in range(0, len(words), 2):
        a, b = words[k], words[k + 1]
        assert 0 <= a < 4096 and 0 <= b < 4096
        v = a | (b << 12)
        out += bytes((v & 255, (v >> 8) & 255, v >> 16))
    return bytes(out)


def unpack_bytes(data):
    assert len(data) % 3 == 0
    words = []
    for k in range(0, len(data), 3):
        A, B, C = data[k], data[k + 1], data[k + 2]
        words.append(A | ((B & 15) << 8))
        words.append((B >> 4) | (C << 4))
    return words


# --------------------------------------------------------------------------- builders
def build_p(seed):
    fam = Family(seed)
    template, tail = fam.get("template"), fam.get("tail")
    U = [template.take(PREFIX_BYTES) for _ in range(32)]
    V = [tail.take(TAIL_BYTES) for _ in range(64)]
    pi = list(range(32))
    shuffle(fam.get("order"), pi)
    first = [U[i] + V[i] for i in range(32)]
    treat = list(first)
    control = list(first)
    control_prefix = []
    for k in range(32):
        treat.append(U[pi[k]] + V[32 + k])
        prefix = bytearray(U[pi[k]])
        for r in range(4):
            entries = [prefix[r + 4 * j] for j in range(48)]
            shuffle(fam.get(f"break/{k}/{r}"), entries)
            for j in range(48):
                prefix[r + 4 * j] = entries[j]
        control_prefix.append(bytes(prefix))
        control.append(bytes(prefix) + V[32 + k])
    return {"T": b"".join(treat), "C": b"".join(control), "U": U, "V": V, "pi": pi,
            "control_prefix": control_prefix, "family": fam}


def build_h(seed):
    fam = Family(seed)
    base = fam.get("base")
    words = [base.word() for _ in range(ROW_WORDS)]
    where = fam.get("where")
    starts = [1024 * e + 128 + where.draw(640) for e in range(32)]
    treat = list(words)
    for s in starts:
        treat[s:s + 128] = [words[s]] * 128
    return {"base": words, "treat": treat, "starts": starts, "family": fam}


def build_j(seed):
    fam = Family(seed)
    x = [fam.get("initial").word()]
    step = fam.get("step")
    for _ in range(ROW_WORDS - 1):
        v = step.draw(16)
        delta = v - 8 if v < 8 else v - 7
        x.append((x[-1] + delta) & 4095)
    return {"treat": x, "family": fam}


def restricted_shuffle(fam, words):
    """H_C / J_C: whole-word pairs. sigma shuffles pairs; each output b comes from the stratum
    queue of its own low nibble. Returns (new words, original word index of every new word)."""
    pairs = len(words) // 2
    a = words[0::2]
    b = words[1::2]
    sigma = list(range(pairs))
    shuffle(fam.get("even-order"), sigma)
    queues = [[i for i in range(pairs) if (b[i] & 15) == level] for level in range(16)]
    for level in range(16):
        shuffle(fam.get(f"odd/{level}"), queues[level])
    cursor = [0] * 16
    out, origin = [], []
    for i in sigma:
        level = b[i] & 15
        j = queues[level][cursor[level]]
        cursor[level] += 1
        out += [a[i], b[j]]
        origin += [2 * i, 2 * j + 1]
    if cursor != [len(q) for q in queues]:
        raise InvalidRealization("a stratum queue was not exhausted exactly")
    return out, origin, sigma


def origin_hash(origin):
    return sha256(b"".join(struct.pack("<I", v) for v in origin))


# --------------------------------------------------------------------------- descriptors
def entropy(counts):
    total = sum(counts)
    if not total:
        return 0.0
    return -sum(c / total * math.log2(c / total) for c in counts if c)


def r10(x):
    return round(float(x), 10)


def histogram(values, size):
    h = [0] * size
    for v in values:
        h[v] += 1
    return h


def earlier_counts(data, length):
    """Starts whose `length` bytes occur at an earlier start (overlap allowed), once per start."""
    seen, count = set(), 0
    for p in range(len(data) - length + 1):
        piece = data[p:p + length]
        if piece in seen:
            count += 1
        else:
            seen.add(piece)
    return count


def longest_run(flags):
    best = cur = 0
    for f in flags:
        cur = cur + 1 if f else 0
        best = max(best, cur)
    return best


def descriptors(data):
    n = len(data)
    words = unpack_bytes(data)
    hist = histogram(data, 256)
    lanes = [histogram(data[i::3], 256) for i in range(3)]
    trans = [[0] * 256 for _ in range(8)]
    for i in range(1, n):
        trans[data[i - 1] >> 5][data[i]] += 1
    ctx_totals = [sum(row) for row in trans]
    cond = sum(t / (n - 1) * entropy(row) for t, row in zip(ctx_totals, trans) if t)
    triples = [tuple(data[i:i + 3]) for i in range(0, n, 3)]
    adjacent = {lane: sum(1 for i in range(len(triples) - 1) if triples[i][k] == triples[i + 1][k])
                for k, lane in enumerate("ABC")}
    equal_flags = [triples[i] == triples[i + 1] for i in range(len(triples) - 1)]
    deltas = [((words[t] - words[t - 1] + 2048) & 4095) - 2048 for t in range(1, len(words))]
    dh = {}
    for d in deltas:
        dh[d] = dh.get(d, 0) + 1
    wh = histogram(words, 4096)
    return {
        "bytes": n, "words": len(words), "byte_h0": r10(entropy(hist)),
        "lane_h0": {lane: r10(entropy(h)) for lane, h in zip("ABC", lanes)},
        "word_h0": r10(entropy(wh)),
        "delta_h0": r10(entropy(list(dh.values()))),
        "delta_histogram": [[d, dh[d]] for d in sorted(dh)],
        "zero_step_fraction": r10(dh.get(0, 0) / len(deltas)),
        "adjacent_lane_equal": adjacent, "adjacent_triplets": len(triples) - 1,
        "adjacent_equal_triplets": sum(equal_flags), "longest_equal_triplet_run": longest_run(equal_flags) + 1,
        "c_repeat_fraction": r10(adjacent["C"] / (len(triples) - 1)),
        "transition_counts_8x256": trans, "conditional_h0_prev_high3": r10(cond),
        "earlier_substring_starts": {str(L): earlier_counts(data, L) for L in LENGTHS},
    }


def mapped_prefix_metrics(data, pi):
    per_page, same_offset = [], 0
    for k in range(32):
        dst, src = PAGE * (32 + k), PAGE * pi[k]
        common = 0
        while common < PREFIX_BYTES and data[dst + common] == data[src + common]:
            common += 1
        per_page.append(common)
        same_offset += sum(1 for j in range(PREFIX_BYTES) if data[dst + j] == data[src + j])
    return {"common_prefix_per_page": per_page, "common_prefix_sum": sum(per_page),
            "positionwise_equal_sum": same_offset}


def hold_intervals(starts):
    return [((3 * s + 1) // 2, (3 * (s + 128)) // 2) for s in starts]


def target_metrics(data, starts):
    per, runs, total = [], [], 0
    for a, b in hold_intervals(starts):
        flags = [data[t] == data[t - 3] for t in range(a + 3, b)]
        per.append(sum(flags))
        runs.append(longest_run(flags))
        total += sum(flags)
    return {"equal_lag3_per_interval": per, "longest_run_per_interval": runs, "equal_lag3_total": total}


# --------------------------------------------------------------------------- checks
class Checks:
    def __init__(self):
        self.items = []

    def add(self, name, ok, detail=None):
        self.items.append({"name": name, "ok": bool(ok), "detail": detail})

    def failed(self):
        return [c["name"] for c in self.items if not c["ok"]]


def check_p(p, checks):
    T, C, U, V, pi = p["T"], p["C"], p["U"], p["V"], p["pi"]
    checks.add("P: both rows are 49152 bytes", len(T) == ROW_BYTES == len(C))
    checks.add("P: 32 templates distinct", len(set(U)) == 32)
    checks.add("P: 64 tails distinct", len(set(V)) == 64)
    checks.add("P: pi is a permutation of 0..31", sorted(pi) == list(range(32)))
    checks.add("P: unchanged first half", T[:32 * PAGE] == C[:32 * PAGE])
    checks.add("P: every tail unchanged", all(
        T[PAGE * i + PREFIX_BYTES:PAGE * (i + 1)] == V[i] == C[PAGE * i + PREFIX_BYTES:PAGE * (i + 1)]
        for i in range(64)))
    checks.add("P: intended P_T mapping", all(
        T[PAGE * (32 + k):PAGE * (32 + k) + PREFIX_BYTES] == U[pi[k]] ==
        T[PAGE * pi[k]:PAGE * pi[k] + PREFIX_BYTES] for k in range(32)))
    prefixes = [C[PAGE * (32 + k):PAGE * (32 + k) + PREFIX_BYTES] for k in range(32)]
    checks.add("P: P_C prefixes are the stored scatter", prefixes == p["control_prefix"])
    checks.add("P: prefix histograms equal per page", all(
        histogram(prefixes[k], 256) == histogram(U[pi[k]], 256) for k in range(32)))
    checks.add("P: prefix histograms equal per phase mod 4", all(
        histogram(prefixes[k][r::4], 256) == histogram(U[pi[k]][r::4], 256)
        for k in range(32) for r in range(4)))
    checks.add("P: no second-half P_C prefix equals a first-half template", all(
        prefix not in set(U) for prefix in prefixes))
    distances = [PAGE * (32 + k - pi[k]) for k in range(32)]
    checks.add("P: reissue distances in 768..48384", all(768 <= d <= 48384 for d in distances), distances)


def check_h(h, hc, origin, sigma, checks):
    base, treat, starts = h["base"], h["treat"], h["starts"]
    packed_t, packed_c = pack_words(treat), pack_words(hc)
    checks.add("H: 32768 base words, 32 epochs", len(base) == ROW_WORDS and len(starts) == 32)
    checks.add("H: starts inside their epochs and disjoint", all(
        1024 * e + 128 <= s <= 1024 * e + 767 and s + 127 < 1024 * (e + 1) + 128 for e, s in enumerate(starts)))
    expected = list(base)
    for s in starts:
        expected[s:s + 128] = [base[s]] * 128
    checks.add("H: words s..s+127 equal the original word at s, all others unchanged", treat == expected)
    targets = hold_intervals(starts)
    checks.add("H: byte[t]==byte[t-3] on every [a+3,b)", all(
        packed_t[t] == packed_t[t - 3] for a, b in targets for t in range(a + 3, b)))
    sizes = [b - (a + 3) for a, b in targets]
    checks.add("H: each target run is 188 or 189 bytes", all(x in (188, 189) for x in sizes), sizes)
    checks.add("H: target total in 6016..6048", 6016 <= sum(sizes) <= 6048, sum(sizes))
    restricted_checks(treat, hc, packed_t, packed_c, origin, sigma, "H", checks)


def restricted_checks(treat, ctrl, packed_t, packed_c, origin, sigma, tag, checks):
    checks.add(f"{tag}: control has 32768 words", len(ctrl) == ROW_WORDS)
    checks.add(f"{tag}: sigma is a permutation", sorted(sigma) == list(range(ROW_WORDS // 2)))
    checks.add(f"{tag}: origin is a permutation", sorted(origin) == list(range(ROW_WORDS)))
    checks.add(f"{tag}: even slots hold even originals, odd slots odd", all(
        o % 2 == k % 2 for k, o in enumerate(origin)))
    checks.add(f"{tag}: control words are the originals at origin", all(
        ctrl[k] == treat[o] for k, o in enumerate(origin)))
    checks.add(f"{tag}: even multiset equal", histogram(ctrl[0::2], 4096) == histogram(treat[0::2], 4096))
    checks.add(f"{tag}: odd multiset equal", histogram(ctrl[1::2], 4096) == histogram(treat[1::2], 4096))
    checks.add(f"{tag}: 4096-bin word histogram equal", histogram(ctrl, 4096) == histogram(treat, 4096))
    checks.add(f"{tag}: three 256-bin packed histograms equal", all(
        histogram(packed_t[i::3], 256) == histogram(packed_c[i::3], 256) for i in range(3)))
    checks.add(f"{tag}: B follows a (low nibble of b fixed per a)", all(
        (ctrl[2 * m + 1] & 15) == (treat[origin[2 * m] + 1] & 15) for m in range(ROW_WORDS // 2)))
    checks.add(f"{tag}: pack/unpack round trips", unpack_bytes(packed_t) == treat and
               unpack_bytes(packed_c) == ctrl and len(packed_t) == len(packed_c) == ROW_BYTES)
    checks.add(f"{tag}: control differs from treatment", packed_t != packed_c)


def check_j(j, jc, origin, sigma, checks):
    x = j["treat"]
    allowed = set(range(-8, 0)) | set(range(1, 9))
    steps = [((x[t] - x[t - 1] + 2048) & 4095) - 2048 for t in range(1, ROW_WORDS)]
    checks.add("J: 32768 words, every signed modular step in {-8..-1,1..8}",
               len(x) == ROW_WORDS and all(s in allowed for s in steps))
    restricted_checks(x, jc, pack_words(x), pack_words(jc), origin, sigma, "J", checks)


# --------------------------------------------------------------------------- generate
def generate(out_dir, registration_sha256=None):
    """Build the six rows once under out_dir/inputs. Writes raw bytes and the input manifest.

    Returns the manifest. Raises InvalidRealization after writing the retained evidence if an
    invariant fails. It never redraws.
    """
    out = Path(out_dir)
    target = out / "inputs"
    target.mkdir(parents=False, exist_ok=False)
    checks = Checks()
    failure = None
    rows, consumption, extra = {}, {}, {}
    try:
        p = build_p(FAMILY_SEEDS["P"])
        h = build_h(FAMILY_SEEDS["H"])
        j = build_j(FAMILY_SEEDS["J"])
        hc, h_origin, h_sigma = restricted_shuffle(h["family"], h["treat"])
        jc, j_origin, j_sigma = restricted_shuffle(j["family"], j["treat"])
        rows = {"P_T": p["T"], "P_C": p["C"], "H_T": pack_words(h["treat"]), "H_C": pack_words(hc),
                "J_T": pack_words(j["treat"]), "J_C": pack_words(jc)}
        check_p(p, checks)
        check_h(h, hc, h_origin, h_sigma, checks)
        check_j(j, jc, j_origin, j_sigma, checks)
        checks.add("all six SHA-256 values distinct", len({sha256(v) for v in rows.values()}) == 6)
        checks.add("every row is exactly 49152 bytes", all(len(v) == ROW_BYTES for v in rows.values()))
        consumption = {"P": p["family"].consumption(), "H": h["family"].consumption(),
                       "J": j["family"].consumption()}
        extra = {
            "P": {"pi": p["pi"], "distances": [PAGE * (32 + k - p["pi"][k]) for k in range(32)]},
            "H": {"starts": h["starts"], "intervals": hold_intervals(h["starts"]),
                  "start_parity": {"even": sum(1 for s in h["starts"] if s % 2 == 0),
                                   "odd": sum(1 for s in h["starts"] if s % 2 == 1)},
                  "control_origin_sha256": origin_hash(h_origin), "control_sigma_sha256": origin_hash(h_sigma)},
            "J": {"control_origin_sha256": origin_hash(j_origin), "control_sigma_sha256": origin_hash(j_sigma)},
        }
    except InvalidRealization as error:
        failure = str(error)

    manifest = {"study": STUDY, "registration_sha256": registration_sha256,
                "valid": failure is None and not checks.failed(), "draw_failure": failure,
                "failed_checks": checks.failed(), "pair_checks": checks.items,
                "stream_consumption": consumption, "design": extra, "rows": [], "manipulation": {}}
    for spec in ROWS:
        data = rows.get(spec["id"])
        entry = {k: spec[k] for k in ("order", "id", "family", "name", "seed", "role", "counted", "partner")}
        if data is not None:
            (target / f"{spec['id']}.bin").write_bytes(data)
            entry.update(file=f"inputs/{spec['id']}.bin", bytes=len(data), sha256=sha256(data),
                         descriptors=descriptors(data))
        manifest["rows"].append(entry)
    if manifest["valid"]:
        by = {r["id"]: r for r in manifest["rows"]}
        pi, starts = extra["P"]["pi"], extra["H"]["starts"]
        pt, pc = mapped_prefix_metrics(rows["P_T"], pi), mapped_prefix_metrics(rows["P_C"], pi)
        ht, hc_m = target_metrics(rows["H_T"], starts), target_metrics(rows["H_C"], starts)
        jt_c, jc_c = by["J_T"]["descriptors"], by["J_C"]["descriptors"]
        manifest["manipulation"] = {
            "P": {"treatment": pt, "control": pc,
                  "treatment_exposes_6144": pt["common_prefix_sum"] == 6144,
                  "control_below_10_percent": pc["common_prefix_sum"] * 10 < pt["common_prefix_sum"]},
            "H": {"treatment": ht, "control": hc_m,
                  "treatment_in_6016_6048": 6016 <= ht["equal_lag3_total"] <= 6048,
                  "control_below_10_percent": hc_m["equal_lag3_total"] * 10 < ht["equal_lag3_total"]},
            "J": {"c_repeat_treatment": jt_c["c_repeat_fraction"], "c_repeat_control": jc_c["c_repeat_fraction"],
                  "delta_h0_treatment": jt_c["delta_h0"], "delta_h0_control": jc_c["delta_h0"],
                  "more_c_repeats": jt_c["c_repeat_fraction"] > jc_c["c_repeat_fraction"],
                  "lower_delta_entropy": jt_c["delta_h0"] < jc_c["delta_h0"]},
        }
    (target / "input-manifest.json").write_bytes(canonical_json(manifest))
    sums = "".join(f"{r['sha256']}  {r['file']}\n" for r in manifest["rows"] if "sha256" in r)
    (target / "input-sha256sums").write_text(sums)
    if not manifest["valid"]:
        raise InvalidRealization(failure or f"failed checks: {manifest['failed_checks']}")
    return manifest


if __name__ == "__main__":
    raise SystemExit("recipes.py is a library. The driver calls generate() once, after registration.")
