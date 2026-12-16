"""Shared constants, cell plan, journal loading, admission and score derivations for K4I8-PAIR-v1.

Pure Python over receipts. It loads no library, calls no codec and generates no input. The driver,
the admission writer, the scorer and the offline verifier all derive their results through the same
functions here, so a committed receipt set recomputes to the committed decisions.

Commands (each run through the guard wrapper):
  audit.py admit X --registration SHA   stage-A gate from the scratch journals
  audit.py score X --admission SHA      stage-B scoring from the scratch journals
  audit.py selftest                     arithmetic on constants quoted in the brief
"""
# SPDX-License-Identifier: Apache-2.0
import argparse
import hashlib
import json
import math
import shutil
import sys
from pathlib import Path

from recipes import ROW_IDS, ROWS, canonical_json

D = Path(__file__).resolve().parent
NATIVE = D.parent
EVIDENCE = D / "evidence"

STUDY = "K4I8-PAIR-v1"
MIB = 1 << 20
MEMORY = 1 << 30
FLOOR_MEMORY = MEMORY - 1
ERR_MEMORY = -12
ROW_N = 49152
OUTPUT_CAP = 2 * ROW_N + 4096
STOCK_SCHEDULE = (("M-clean", 7), ("M-clean", 8), ("M-clean", 9), ("R-clean", 7), ("R-clean", 8),
                  ("R-clean", 9), ("A-stock", 8))
STOCK_READERS = ("M-clean", "R-clean")
FLOOR_ARMS = ("M-clean", "R-clean", "A-stock")
CAND_ARMS = ("S-clean", "S-trace")
CAND_READERS = ("M-clean", "R-clean", "S-clean")
TEAMS = (1, 4, 10)
NEG_CHECKS = ("truncation", "short_output", "checksum", "short_memory")
PRIMARY = ("P_T", "H_T")
CEILINGS = {"encodes": 81, "decoders": 408, "token_reads": 6, "stage_a_encodes": 45,
            "scratch_bytes": 1 << 30, "tracked_bytes": 16 * MIB}
ROW_BY_ID = {r["id"]: r for r in ROWS}

WRAPPER = "policy_zero no_reentry preset_8 size_min size_max rebuild_off".split()
JOB = ("outer_armed source_is_outer length_is_outer single_segment single_block plain_segment "
       "buffer_input buffer_output initial_lzma internal_level_1 columns_off").split()
BLOCK = ("job_armed body_called body_bwt body_input_raw body_input_full final_bwt no_net_bwt_body "
         "no_metadata no_transform_flag final_input_raw final_input_full plain_or_word_plan no_mp3 "
         "no_image no_audio estimate_under_ceiling estimate_under_reservation allowance_at_least_16 "
         "decode_cap_explicit decode_need_under_cap").split()
FACTS = ("raw plan body_codec body_input body_output final_codec final_input final_body metadata "
         "transform_flag stock_store reservation estimate slot allowance decode_cap decode_need").split()
STAT_FIELDS = "attempted raw bwt_size allowance coded memory selected".split()

# Identity receipts quoted in the brief. Paths are relative to research/native59.
INHERITED_FILES = {
    "phase4i8store/LOCK.json": "c588b9ee8c1001c2a7a85c254c85fcd3baf2f3683cdde875db19d4eef28e4b49",
    "phase4i8store/SHA256SUMS": "a393e8aa553bf46e808a5bd521d2707e5aa22689fcfc297cd9d14791ce3cdbff",
    "phase4i8store/guarded.py": "b850a6fb7a293d0b1f079403f0a10513a78d79b97ee981672de8ae1754689272",
    "phase4cdef/guard.py": "fb60ee9eac4be6d05539e9fcb2f8f047486ff6919e47c6bea61ad2fcbc86d2b7",
    "phase4i8store/build.py": "cf42b711979b1b4f8832faa3b23e8c66d1de581438238518e847849287576211",
    "phase4i8store/fallback.h": "f4e36a3c880c1467dd42c754ece0804ac3b7867f102bb1ed55d043f82fb7ccd8",
    "phase4i8store/evidence/builds.json": "4a3bec6f68ec10c7231016e8a1ec6d87af84767748f6b02e82eb7a116ec4b522",
    "phase4i8eligibility/ADMISSION.json": "ae72bf1da0c55f6417c01d59f7dc6a8e51e0788d60b7c61b8dea08d80f08f339",
    "phase4i8eligibility/SHA256SUMS": "33c2308033a90e1f0f0368733bde712932ad4ef512b0e66b4e9a76cbf27dd417",
    "phase4i8eligibility/PLAN.md": "3095d2b1d04c14c5e046be3fb726f39ebc548a5579a275d69c32f6002e3a8e8f",
    "phase4i8eligibility/build_probe.py": "4d7f65ea3ce6307e4d9dec627899bbdd26751360f6ddfc3468b176c8e86c4b60",
    "phase4i8eligibility/probe.h": "dad77412029f0a3135e980cbea198f5a6621bc726965eb23f2c5e25533bdb2fb",
    "phase4i8eligibility/run.py": "549cd36308e092ebac65610b299bcfe34fd127772167b81696a07125a33e611f",
    "phase4i8eligibility/audit.py": "9600410db76d5123d4ee00d2fcbc483c19fef51443f858a59102e43e9d8d563b",
    "phase4i8eligibility/verify.py": "92d1095a115236ce1353218d76fbbc3aee492845da002a70187fbdbb97b5d02e",
    "phase4i8eligibility/evidence/builds.json": "712febafff515c94a138ecb486f160b187da5a28436c23ca239985439055030c",
    "phase4i8eligibility/evidence/candidate-score.json": "ca26fe21f75687f0d0149f15ea8fc772fba9fdf27fb336091d6a6966bd8ea943",
    "phase4h/a/build.py": "8481d4d6ba0912248b698909e3ef7cc1ca5348b386ebe07ead9a20a4ad7efdfb",
}
INHERITED_BINARIES = {
    "M/build/libkolmo.a": "f4657ac94baf95bd7314c0a28cfb09ac458956d537268b937b336c147d08436c",
    "R/build/libkolmo.a": "a9b7423a9ab4eb9640f8094c89c32845c4d7db8b8a5fb3853eca9c6293c30899",
    "M-clean": "73d7309c1b86117183414b73ae5f2106ce682d348648d0a7a5c3ccc4b66c5204",
    "R-clean": "44999428246ee1fba1cf82efdfd8867ca19fbd08efb4a9f40dd8b69d3ad46a6d",
    "S-clean": "52cdd42ca89e37a37f0a6b12deeb676263dbdefbcfa0a697342d4c9fdf8b7ea6",
    "S-trace": "568c8cdf860a5b60603996d20c7f32905538a9617a3505075198e21ee16912c1",
    "A-stock": "56b17797073be679138015aad20009c06bab280463aee8a1a74fdf48e8ad518a",
}
LIBRARIES = {k: INHERITED_BINARIES[k] for k in ("M-clean", "R-clean", "S-clean", "S-trace", "A-stock")}
BRIEF_SHA256 = "3bf18b56d0b2d1bbd0baf29f6ddfbab4fcc79508affb4ba14a958ac8b2211e3a"
DESIGN_SHA256 = "d7c3543066599ac9f7bc8e9e36fcc77e0f2ef584232616b5630a9375f6b65ff5"
CODE_FILES = ("PLAN.md", "recipes.py", "run.py", "audit.py", "tokens.py", "verify.py", "lock.py", "BUILD.json")


# --------------------------------------------------------------------------- basics
def sha_bytes(data):
    return hashlib.sha256(data).hexdigest()


def sha_file(path):
    return sha_bytes(Path(path).read_bytes())


def load_json(path):
    return json.loads(Path(path).read_bytes())


def write_canonical(path, value):
    Path(path).write_bytes(canonical_json(value))


def pow2(x):
    p = 4096
    while p < x:
        p <<= 1
    return p


def resource_arithmetic(n):
    m = (n + 101) // 50
    slack = n // 8 + 16384
    return {"m": m, "body_ceiling": n - m, "work": 12 * pow2(n) + 4 * MIB, "slack": slack,
            "decode_need": 2 * n + slack + MIB + pow2(n + slack) + 2 * MIB,
            "store_frame": n + 52, "selected_frame_ceiling": 52 + n - m}


def inversions(triple):
    x, y, z = triple
    return [max(0, y - x), max(0, z - y)]


def interval(m7, m9, b7, b8, b9, slot, n):
    """Payment and level-order interval for one row. b7,b8,b9 are {'M':..,'R':..} stock sizes."""
    m = (n + 101) // 50
    a = {p: max(0, b8[p] - b7[p]) for p in "MR"}
    b = {p: max(0, b9[p] - b8[p]) for p in "MR"}
    lower = max(m9 - b[p] for p in "MR")
    upper = min([52 + min(slot, n - m)] + [m7 + a[p] for p in "MR"] + [98 * b8[p] // 100 for p in "MR"])
    return {"lower": lower, "upper": upper, "empty": lower > upper}


# --------------------------------------------------------------------------- cells and keys
def make_cell(stage, row, arm, level, team, memory, sub, parent=None, need=None):
    return {"stage": stage, "row": row, "arm": arm, "level": level, "team": team, "memory": memory,
            "sub": sub, "parent": parent, "need": need}


def key_of(reg, c):
    return "|".join([reg, c["stage"], c["row"], c["arm"], str(c["level"]), str(c["team"]),
                     str(c["memory"]), c["sub"]])


def with_key(reg, c):
    c["key"] = key_of(reg, c)
    return c


def enc_cell(reg, stage, row, arm, level, team, memory):
    return with_key(reg, make_cell(stage, row, arm, level, team, memory, "enc"))


def read_cell(reg, enc, reader):
    return with_key(reg, make_cell(enc["stage"], enc["row"], enc["arm"], enc["level"], enc["team"],
                                   MEMORY, f"read/{reader}", enc["key"], "frame"))


def neg_cell(reg, enc, reader, check, declared):
    memory = declared - 1 if check == "short_memory" else declared
    return with_key(reg, make_cell(enc["stage"], enc["row"], enc["arm"], enc["level"], enc["team"],
                                   memory, f"neg/{reader}/{check}", enc["key"], "selected"))


def token_cell(reg, enc):
    return with_key(reg, make_cell("candidate", enc["row"], "S-clean", 8, 1, MEMORY, "token", enc["key"], "selected"))


def stock_cells(reg):
    cells = []
    for row in ROW_IDS:
        for arm, level in STOCK_SCHEDULE:
            enc = enc_cell(reg, "stock", row, arm, level, 1, MEMORY)
            cells.append(enc)
            cells += [read_cell(reg, enc, r) for r in STOCK_READERS]
        if row == "P_T":
            cells += [enc_cell(reg, "stock", row, arm, 8, 1, FLOOR_MEMORY) for arm in FLOOR_ARMS]
    return cells


def candidate_encodes(reg, row):
    return [enc_cell(reg, "candidate", row, arm, 8, team, MEMORY) for arm in CAND_ARMS for team in TEAMS]


def candidate_cells(reg, admitted, results):
    """Cells of stage B for the admitted rows. Negative and token cells exist only for selected frames."""
    cells = []
    for row in admitted:
        for enc in candidate_encodes(reg, row):
            cells.append(enc)
            cells += [read_cell(reg, enc, r) for r in CAND_READERS]
        for team in TEAMS:
            enc = enc_cell(reg, "candidate", row, "S-clean", 8, team, MEMORY)
            result = results.get(enc["key"])
            if parent_ok(result, "selected"):
                for reader in CAND_READERS:
                    for check in NEG_CHECKS:
                        cells.append(neg_cell(reg, enc, reader, check, result["declared"]))
        t1 = enc_cell(reg, "candidate", row, "S-clean", 8, 1, MEMORY)
        cells.append(token_cell(reg, t1))
    return cells


def parent_ok(result, need):
    if not result or result.get("kind") != "result" or result["cell"]["sub"] != "enc":
        return False
    if not (result.get("status", 0) > 0 and "wire" in result):
        return False
    if need == "selected":
        return result["cell"]["arm"] == "S-clean" and result.get("stats", {}).get("selected") == 1
    return True


# --------------------------------------------------------------------------- ledger
def safe_key(reg, cell):
    try:
        return key_of(reg, cell)
    except (KeyError, TypeError):
        return None


def read_jsonl(path):
    rows = []
    if Path(path).exists():
        for number, line in enumerate(Path(path).read_text(encoding="utf-8").splitlines(), 1):
            if line.strip():
                rows.append((number, json.loads(line)))
    return rows


class Ledger:
    """Attempts and results of one stage. Problems are collected, never raised."""

    FILES = {"stock": ("stock-attempts.jsonl", "stock.jsonl"), "candidate": ("candidate-attempts.jsonl", "candidate.jsonl")}

    def __init__(self, directory, stage, reg):
        self.stage, self.reg = stage, reg
        self.attempts, self.results, self.skips, self.halts, self.problems = {}, {}, {}, [], []
        attempts_name, results_name = self.FILES[stage]
        try:
            attempts = read_jsonl(Path(directory) / attempts_name)
            results = read_jsonl(Path(directory) / results_name)
        except (ValueError, OSError) as error:
            self.problems.append(f"{stage}: unreadable journal ({error})")
            return
        for number, row in attempts:
            key = row.get("key")
            if row.get("kind") != "attempt" or not isinstance(key, str):
                self.problems.append(f"{attempts_name}:{number} malformed attempt")
            elif key in self.attempts:
                self.problems.append(f"duplicate attempt {key}")
            elif not key.startswith(reg + "|") or key != safe_key(reg, row.get("cell", {})):
                self.problems.append(f"wrong key {key}")
            else:
                self.attempts[key] = row
        for number, row in results:
            kind, key = row.get("kind"), row.get("key")
            if kind == "halt":
                self.halts.append(row)
            elif kind not in ("result", "skip") or not isinstance(key, str):
                self.problems.append(f"{results_name}:{number} malformed row")
            elif key in self.results or key in self.skips:
                self.problems.append(f"duplicate result {key}")
            elif not key.startswith(reg + "|") or ("cell" in row and key != safe_key(reg, row["cell"])):
                self.problems.append(f"wrong key {key}")
            elif kind == "result":
                self.results[key] = row
            else:
                self.skips[key] = row
        for key in self.attempts:
            if key not in self.results:
                self.problems.append(f"unresolved attempt {key}")
        for key in self.results:
            if key not in self.attempts:
                self.problems.append(f"result without attempt {key}")
        for key in self.skips:
            if key in self.attempts:
                self.problems.append(f"skipped cell was also attempted {key}")
            if not self.skips[key].get("reason"):
                self.problems.append(f"skip without reason {key}")

    def calls(self):
        subs = [a["cell"]["sub"] for a in self.attempts.values()]
        return {"encodes": sum(1 for s in subs if s == "enc"),
                "decoders": sum(1 for s in subs if s.startswith(("read/", "neg/"))),
                "token_reads": sum(1 for s in subs if s == "token")}


def missing_required(ledger, cells):
    """Cells that must carry a result or an explained skip but carry neither."""
    out = []
    for c in cells:
        if c["key"] in ledger.results or c["key"] in ledger.skips:
            continue
        if c["parent"] and not parent_ok(ledger.results.get(c["parent"]), c["need"]):
            continue
        out.append(c)
    return out


def completeness(ledger, cells):
    problems = list(ledger.problems)
    expected = {c["key"] for c in cells}
    for key in list(ledger.attempts) + list(ledger.skips):
        if key not in expected:
            problems.append(f"unexpected invocation {key}")
    for c in cells:
        key = c["key"]
        if c["parent"] and not parent_ok(ledger.results.get(c["parent"]), c["need"]):
            if key in ledger.attempts:
                problems.append(f"attempt although its parent condition fails {key}")
    for c in missing_required(ledger, cells):
        problems.append(f"missing cell without explanation {c['key']}")
    return problems


# --------------------------------------------------------------------------- stage A derivations
def frame_sound(r, n):
    f = r.get("frame", {})
    layout = f.get("layout", [])
    return bool(f.get("magic_ok") and f.get("version") == 12 and f.get("orig") == n and f.get("nblocks") == len(layout)
                and layout and sum(e["raw"] for e in layout) == n and f.get("reconcile") is True
                and r.get("bytes") == f.get("total") == r.get("status") <= r.get("output_cap", 0)
                and r.get("size_query") == r.get("status") and 0 < r.get("declared", 0) <= MEMORY)


def check_enc(reg_libs, entry, r, arm, level, memory=MEMORY):
    """Reasons an encode result is not a sound observation (empty list: sound)."""
    bad = []
    if r["input_sha256"] != entry["sha256"] or r["n"] != ROW_N:
        bad.append("input digest or length differs from the manifest")
    if r["library_sha256"] != reg_libs[arm]:
        bad.append("loaded library digest differs from the registered identity")
    if r["output_cap"] != OUTPUT_CAP:
        bad.append("output capacity is not 2n+4096")
    if not (r["guards_ok"] and r["source_intact"]):
        bad.append("buffer guard or source integrity failed")
    if r["cell"]["arm"] != arm or r["cell"]["level"] != level:
        bad.append("cell fields differ from the plan")
    if r["status"] <= 0:
        bad.append("encode returned no frame")
    elif not frame_sound(r, ROW_N):
        bad.append("frame header, layout, size or declaration inconsistent")
    return bad


def check_reads(reg_libs, r, results, reg, readers, entry):
    bad = []
    for reader in readers:
        rd = results.get(read_cell(reg, r["cell"] | {"key": r["key"]}, reader)["key"])
        if rd is None:
            bad.append(f"missing {reader} readback")
            continue
        if not (rd["status"] == ROW_N and rd["output_sha256"] == entry["sha256"] and rd["frame_wire"] == r["wire"]
                and rd["library_sha256"] == reg_libs[reader] and rd["guards_ok"] and rd["frame_intact"]):
            bad.append(f"{reader} readback is not exact")
    return bad


def derive_admission(reg, reg_libs, ledger, manifest):
    """Stage-A gate from the journals. Returns a JSON-able record (never raises on bad data)."""
    results = ledger.results
    rows_manifest = {r["id"]: r for r in manifest.get("rows", [])}
    blockers = [["ledger", p] for p in completeness(ledger, stock_cells(reg))]
    if not manifest.get("valid"):
        blockers.append(["manifest", "invalid realization"])
    predicted = resource_arithmetic(ROW_N)
    observations, intervals, sizes = [], {}, {}
    for spec in ROWS:
        row = spec["id"]
        entry = rows_manifest.get(row)
        own = []
        obs = {"row": row, "family": spec["family"], "role": spec["role"], "counted": spec["counted"],
               "n": ROW_N, "input_sha256": entry.get("sha256") if entry else None}
        got = {}
        if entry is None or "sha256" not in entry:
            own.append("no manifest entry")
        else:
            for arm, level in STOCK_SCHEDULE:
                enc = enc_cell(reg, "stock", row, arm, level, 1, MEMORY)
                r = results.get(enc["key"])
                if r is None:
                    own.append(f"missing {arm} {level}")
                    continue
                got[arm, level] = r
                reasons = check_enc(reg_libs, entry, r, arm, level)
                reasons += check_reads(reg_libs, r, results, reg, STOCK_READERS, entry) if r["status"] > 0 else []
                own += [f"{arm} {level}: {x}" for x in reasons]
        stock = {}
        for (arm, level), r in got.items():
            if r["status"] > 0:
                stock[f"{arm[0]}{level}"] = r["bytes"]
        obs["stock_sizes"] = stock
        obs["routes"] = {f"{arm[0]}{level}": [e["codec"] for e in r["frame"]["layout"]]
                         for (arm, level), r in got.items() if r["status"] > 0 and "frame" in r}
        obs["layouts"] = {f"{arm[0]}{level}": r["frame"]["layout"] for (arm, level), r in got.items()
                          if r["status"] > 0 and "frame" in r}
        sizes[row] = stock
        base, a = got.get(("M-clean", 8)), got.get(("A-stock", 8))
        wrapper_fail, job_fail, gates, stage, facts, reason = [], [], [], "no observer record", None, None
        stored, calls = [], []
        if base and a and base["status"] > 0 and a["status"] > 0:
            if a["wire"] != base["wire"] or a["bytes"] != base["bytes"]:
                own.append("observer changed the stock output")
            trace = a.get("trace", {})
            wrapper_expected = dict(zip(WRAPPER, (1, 1, 1, int(ROW_N >= 4096), int(ROW_N < 65536), 1)))
            if "error" in trace or trace.get("wrapper") != wrapper_expected:
                own.append("wrapper record absent or disagrees with the expected values")
            else:
                wrapper_fail = [k for k in WRAPPER if not trace["wrapper"][k]]
                job, calls = trace.get("job"), trace.get("blocks", [])
                layout = base["frame"]["layout"]
                stored = [i for i, e in enumerate(layout) if e["codec"] == 0]
                if job is None:
                    stage = "wrapper only"
                    reason = "early stock exit before the job hook" if not calls else None
                    if calls:
                        own.append("block records without a job record")
                else:
                    stage = "job"
                    if set(job) != set(JOB) or any(v not in (0, 1) for v in job.values()):
                        own.append("job record has the wrong key set or values")
                    else:
                        job_fail = [k for k in JOB if not job[k]]
                        if not (job["outer_armed"] == job["source_is_outer"] == job["length_is_outer"]
                                == int(not wrapper_fail)):
                            own.append("job arming disagrees with the wrapper")
                    if len(calls) != len(layout):
                        own.append("observer incomplete: block records differ from the frame's blocks")
                    for index, call in enumerate(calls[:len(layout)]):
                        stage = "block"
                        tests, fact = call.get("tests", {}), call.get("facts", {})
                        if set(tests) != set(BLOCK) or set(fact) != set(FACTS) or any(v not in (0, 1) for v in tests.values()):
                            own.append(f"block {index} record has the wrong key set or values")
                            continue
                        raw = layout[index]["raw"]
                        stock_store = fact["final_body"] == 0 or fact["final_body"] + fact["metadata"] >= fact["raw"]
                        derived = {"body_called": fact["body_codec"] >= 0, "body_bwt": fact["body_codec"] == 18,
                                   "body_input_full": fact["body_input"] == fact["raw"], "final_bwt": fact["final_codec"] == 18,
                                   "no_net_bwt_body": fact["final_body"] == 0 or fact["final_body"] >= fact["raw"],
                                   "no_metadata": fact["metadata"] == 0, "no_transform_flag": fact["transform_flag"] == 0,
                                   "final_input_full": fact["final_input"] == fact["raw"],
                                   "plain_or_word_plan": fact["plan"] in (0, 8),
                                   "estimate_under_ceiling": fact["estimate"] <= 5 * MIB,
                                   "estimate_under_reservation": fact["estimate"] <= fact["reservation"],
                                   "allowance_at_least_16": fact["allowance"] >= 16,
                                   "decode_cap_explicit": fact["decode_cap"] != 0,
                                   "decode_need_under_cap": fact["decode_need"] <= fact["decode_cap"]}
                        if any(tests[k] != int(v) for k, v in derived.items()):
                            own.append(f"block {index} predicates disagree with their facts")
                        if tests["job_armed"] != int(not job_fail) or fact["raw"] != raw or \
                                bool(fact["stock_store"]) != (index in stored) or bool(fact["stock_store"]) != stock_store:
                            own.append(f"block {index} job arming, raw length or STORE fact inconsistent")
                        if fact["allowance"] != min(fact["slot"], max(0, raw - (raw + 101) // 50)):
                            own.append(f"block {index} allowance disagrees with min(slot, n-m)")
                        if raw == ROW_N and (fact["estimate"] != predicted["work"] or fact["decode_need"] != predicted["decode_need"]):
                            own.append(f"block {index} resource arithmetic differs from the predicted 4,980,736 / 3,397,632")
                        gates.append([k for k in BLOCK if not tests[k]])
                        facts = fact
        obs.update(stage_reached=stage, wrapper_failed=wrapper_fail, job_failed=job_fail,
                   failed_block_predicates=gates, observed_blocks=len(calls), stock_store_blocks=stored,
                   early_exit=reason, facts=facts)
        m8 = got.get(("M-clean", 8))
        store_exact = bool(m8 and m8["status"] > 0 and [
            {k: e[k] for k in ("raw", "comp", "codec", "flag")} for e in m8["frame"]["layout"]] ==
            [{"raw": ROW_N, "comp": ROW_N + 4, "codec": 0, "flag": 0}] and m8["bytes"] == ROW_N + 52 and
            m8["frame"].get("plan_first_hex") == "00000000" and m8["frame"].get("store_body_is_raw") is True)
        obs["m8_is_exact_store"] = store_exact
        obs["row_blockers"] = own
        qualified = (not own and not wrapper_fail and obs["stage_reached"] == "block" and not job_fail and
                     stored == [0] and len(calls) == 1 and gates == [[]] and store_exact)
        obs["eligible"] = bool(qualified)
        if not qualified and not own:
            obs["why_not"] = ("m8 not STORE" if not stored and obs["stage_reached"] != "wrapper only" else
                              reason or ", ".join(wrapper_fail + job_fail + [x for g in gates for x in g]) or "not a single STORE block")
        blockers += [[row, x] for x in own]
        if qualified and all(k in stock for k in ("M7", "M8", "M9", "R7", "R8", "R9")):
            intervals[row] = interval(stock["M7"], stock["M9"], {"M": stock["M7"], "R": stock["R7"]},
                                      {"M": stock["M8"], "R": stock["R8"]}, {"M": stock["M9"], "R": stock["R9"]},
                                      facts["slot"], ROW_N)
        observations.append(obs)

    floor = []
    for arm in FLOOR_ARMS:
        r = results.get(enc_cell(reg, "stock", "P_T", arm, 8, 1, FLOOR_MEMORY)["key"])
        ok = bool(r and r["status"] == ERR_MEMORY and "wire" not in r and r["guards_ok"] and r["source_intact"]
                  and r["library_sha256"] == reg_libs[arm]
                  and (arm != "A-stock" or (r["trace"].get("job") is None and r["trace"].get("blocks") == [])))
        floor.append({"arm": arm, "status": r["status"] if r else None, "refused_as_required": ok})
        if not ok:
            blockers.append(["P_T", f"floor refusal of {arm} is not the required -12 with job and blocks unreached"])
    eligible = [o["row"] for o in observations if o["eligible"]]
    primary_ok = all(r in eligible for r in PRIMARY)
    if blockers:
        decision = "blocked_or_inconclusive"
    elif not primary_ok:
        decision = "activation_shortfall"
    else:
        decision = "gate_open"
    gate_open = decision == "gate_open"
    return {"study": STUDY, "decision": decision, "gate_open": gate_open,
            "eligible_rows": eligible, "qualifying_primary_families": sorted(
                {ROW_BY_ID[r]["family"] for r in PRIMARY if r in eligible}),
            "authorized_candidate_encodes": 6 * len(eligible) if gate_open else 0,
            "blockers": blockers, "floor_refusals": floor, "observations": observations,
            "interval_before_stage_b": intervals, "predicted_resources": predicted,
            "stock_calls": ledger.calls(), "sizes": sizes}


# --------------------------------------------------------------------------- stage B derivations
def percent(g, b):
    return round(100.0 * g / b, 10)


def derive_score(reg, reg_libs, adm, stock, cand, manifest):
    """Stage-B result from the journals. Returns defects (candidate correctness), harness problems and decision."""
    admitted = adm["eligible_rows"]
    obs = {o["row"]: o for o in adm["observations"]}
    rows_manifest = {r["id"]: r for r in manifest["rows"]}
    cells = candidate_cells(reg, admitted, cand.results)
    harness = [f"ledger: {p}" for p in completeness(cand, cells)]
    defects, per_row, halts = [], {}, [dict(h) for h in cand.halts]
    for h in halts:
        (defects if h.get("class") == "correctness" else harness).append(f"halt: {h.get('reason')}")
    if cand.calls()["encodes"] > adm["authorized_candidate_encodes"]:
        harness.append("candidate encodes exceed the authorized count")
    for row in admitted:
        entry, o = rows_manifest[row], obs[row]
        a8 = o["facts"]
        m8 = adm["sizes"][row]
        info = {"row": row, "family": ROW_BY_ID[row]["family"], "role": ROW_BY_ID[row]["role"], "teams": {}}
        z_wire = None
        for arm in CAND_ARMS:
            for team in TEAMS:
                enc = enc_cell(reg, "candidate", row, arm, 8, team, MEMORY)
                r = cand.results.get(enc["key"])
                if r is None:
                    continue
                tag = f"{row} {arm} T{team}"
                for x in check_enc(reg_libs, entry, r, arm, 8):
                    (harness if "guard" in x or "library digest" in x or "input digest" in x else defects).append(f"{tag}: {x}")
                if r["status"] <= 0:
                    continue
                for x in check_reads(reg_libs, r, cand.results, reg, CAND_READERS, entry):
                    defects.append(f"{tag}: {x}")
                stats = r.get("stats", {})
                expected = {"attempted": 1, "raw": a8["raw"], "bwt_size": a8["final_body"],
                            "allowance": a8["allowance"], "memory": a8["estimate"]}
                if set(stats) != set(STAT_FIELDS) or any(stats[k] != v for k, v in expected.items()):
                    defects.append(f"{tag}: l8_store_stat disagrees with the observer {stats} vs {expected}")
                    continue
                lay = [{k: e[k] for k in ("raw", "comp", "codec", "flag")} for e in r["frame"]["layout"]]
                if stats["selected"]:
                    if not (0 < stats["coded"] <= stats["allowance"] and lay == [{"raw": ROW_N, "comp": stats["coded"] + 4, "codec": 24, "flag": 0}]
                            and r["bytes"] == 52 + stats["coded"] and r["frame"].get("plan_first_hex") == "00000000"):
                        defects.append(f"{tag}: selected frame is not one flag-zero codec-24 block of 52+coded")
                else:
                    if stats["coded"] != 0 or r["wire"] != stock.results[enc_cell(reg, "stock", row, "M-clean", 8, 1, MEMORY)["key"]]["wire"]:
                        defects.append(f"{tag}: a decline is not the exact original M8 STORE frame")
                info["teams"][f"{arm}/{team}"] = {"bytes": r["bytes"], "wire": r["wire"], "stats": stats}
                if z_wire is None:
                    z_wire = (r["wire"], stats)
                elif (r["wire"], stats) != z_wire:
                    defects.append(f"{tag}: frame or stats differ from the first call of this row (clean/trace or team parity)")
        t1 = cand.results.get(enc_cell(reg, "candidate", row, "S-clean", 8, 1, MEMORY)["key"])
        if t1 is None or t1["status"] <= 0:
            info["z"] = None
            per_row[row] = info
            continue
        info["z"], info["selected"] = t1["bytes"], bool(t1["stats"]["selected"])
        info["coded"] = t1["stats"]["coded"]
        info["negatives"] = {}
        for team in TEAMS:
            enc = enc_cell(reg, "candidate", row, "S-clean", 8, team, MEMORY)
            r = cand.results.get(enc["key"])
            if not parent_ok(r, "selected"):
                continue
            for reader in CAND_READERS:
                for check in NEG_CHECKS:
                    n = cand.results.get(neg_cell(reg, enc, reader, check, r["declared"])["key"])
                    if n is None:
                        continue
                    info["negatives"][f"{team}/{reader}/{check}"] = [n["status"], n["code_class"]]
                    if n["status"] >= 0 or not (n["guards_ok"] and n["frame_intact"]):
                        defects.append(f"{row} negative {team}/{reader}/{check}: status {n['status']}")
        tk = cand.results.get(token_cell(reg, enc_cell(reg, "candidate", row, "S-clean", 8, 1, MEMORY))["key"])
        info["token"] = tk
        per_row[row] = info

    # ---- per-pin scoring
    pins = {"M": "M", "R": "R"}
    effects, level_order = {}, {}
    scored = [r for r in admitted if per_row.get(r, {}).get("z") is not None]
    for row in scored:
        z, s = per_row[row]["z"], adm["sizes"][row]
        effects[row] = {}
        level_order[row] = {}
        for p in pins:
            b8 = s[f"{p}8"]
            delta = z - b8
            effects[row][p] = {"b8": b8, "delta": delta, "saving": -delta, "percent": percent(-delta, b8),
                               "outcome": "win" if delta < 0 else "tie" if delta == 0 else "loss",
                               "clears_98": 100 * z <= 98 * b8}
            before = (s[f"{p}7"], s[f"{p}8"], s[f"{p}9"])
            after = (s["M7"], z, s["M9"])
            iso = (s[f"{p}7"], z, s[f"{p}9"])
            old, new, new_iso = inversions(before), inversions(after), inversions(iso)
            level_order[row][p] = {"stock": list(before), "m_based": list(after), "isolated": list(iso),
                                   "inversions_stock": old, "inversions_m_based": new, "inversions_isolated": new_iso,
                                   "worsened_m_based": any(x > y for y, x in zip(old, new)),
                                   "worsened_isolated": any(x > y for y, x in zip(old, new_iso)),
                                   "new_8_9_inversion": new[1] > 0 and old[1] == 0,
                                   "new_7_8_inversion": new[0] > 0 and old[0] == 0}
            level_order[row][p]["pin_local_discrepancy"] = (level_order[row][p]["worsened_m_based"] !=
                                                            level_order[row][p]["worsened_isolated"])
    totals = {}
    for p in pins:
        zs = {r: per_row[r]["z"] for r in scored}
        bs = {r: effects[r][p]["b8"] for r in scored}

        def block(subset):
            if not subset:
                return None
            sb, sz = sum(bs[r] for r in subset), sum(zs[r] for r in subset)
            return {"stock": sb, "candidate": sz, "saving": sb - sz, "ratio": round(sz / sb, 10),
                    "reduction": round(1 - sz / sb, 10)}
        worst = max(scored, key=lambda r: effects[r][p]["delta"]) if scored else None
        worst_pct = min(scored, key=lambda r: effects[r][p]["percent"]) if scored else None
        families = sorted({ROW_BY_ID[r]["family"] for r in scored})
        totals[p] = {
            "all_admitted": block(scored),
            "primaries": block([r for r in scored if r in PRIMARY]),
            "controls_and_j": block([r for r in scored if r not in PRIMARY]),
            "worst_byte_change": None if worst is None else [worst, effects[worst][p]["delta"]],
            "worst_percent_change": None if worst_pct is None else [worst_pct, effects[worst_pct][p]["percent"]],
            "leave_one_family_out": {f: block([r for r in scored if ROW_BY_ID[r]["family"] != f]) for f in families},
            "wins_ties_losses": [sum(1 for r in scored if effects[r][p]["outcome"] == o) for o in ("win", "tie", "loss")],
            "ambition_10_percent": bool(scored and block(scored)["reduction"] >= 0.10)}
    complete = bool(scored) and len(scored) == len(admitted) and not cand.halts
    gates = {
        "primary_selected": {r: bool(per_row.get(r, {}).get("selected")) for r in PRIMARY},
        "primary_clears_98_vs_both_pins": {r: bool(r in effects and all(effects[r][p]["clears_98"] for p in pins)) for r in PRIMARY},
        "sum_saving_positive": {p: bool(totals[p]["all_admitted"] and totals[p]["all_admitted"]["saving"] > 0) for p in pins},
        "zero_tested_growth": {p: bool(scored) and all(effects[r][p]["delta"] <= 0 for r in scored) for p in pins},
        "safety_and_parity": not defects and not harness}
    payment_pass = complete and all(gates["primary_selected"].values()) and all(gates["primary_clears_98_vs_both_pins"].values()) \
        and all(gates["sum_saving_positive"].values()) and all(gates["zero_tested_growth"].values()) and gates["safety_and_parity"]
    order_pass = complete and not any(level_order[r][p]["worsened_m_based"] for r in scored for p in pins)

    # ---- causal readout
    pairs = {}
    manip = manifest.get("manipulation", {})
    for fam in ("P", "H", "J"):
        t, c = f"{fam}_T", f"{fam}_C"
        if t not in effects or c not in effects:
            pairs[fam] = {"observed": False, "censored_at": "a partner was not admitted or not scored"}
            continue
        witness = per_row[t].get("token") or {}
        summary = (witness.get("summary") or {}) if witness.get("ok") else {}
        pairs[fam] = {
            "observed": True,
            "effect_difference": {p: effects[t][p]["saving"] - effects[c][p]["saving"] for p in pins},
            "positive_vs_both_pins": all(effects[t][p]["saving"] - effects[c][p]["saving"] > 0 for p in pins),
            "stock_size_contrast": {p: [adm["sizes"][t][f"{p}8"], adm["sizes"][c][f"{p}8"]] for p in pins},
            "route_contrast": [obs[t]["routes"].get("M8"), obs[c]["routes"].get("M8")],
            "z_control_minus_treatment": per_row[c]["z"] - per_row[t]["z"],
            "treatment_selected": per_row[t]["selected"], "control_selected": per_row[c]["selected"],
            "control_paid_failed_decline_prediction": bool(per_row[c]["selected"]),
            "control_below_10_percent": bool(manip.get(fam, {}).get("control_below_10_percent")) if fam != "J" else None,
            "opportunity": manip.get(fam),
            "treatment_token_inspection_ok": bool(witness.get("ok")),
            "treatment_material_witness": bool(summary.get("material")),
            "token_summary": summary or None}
    causal_positive = bool(payment_pass and order_pass and all(
        pairs[f].get("observed") and pairs[f]["positive_vs_both_pins"] and pairs[f]["control_below_10_percent"]
        and pairs[f]["treatment_material_witness"] for f in ("P", "H")))

    if harness:
        decision = "blocked_or_inconclusive"
    elif defects or not complete:
        decision = "rejected" if defects else "blocked_or_inconclusive"
    elif not payment_pass or not order_pass:
        decision = "rejected"
    elif causal_positive:
        decision = "positive_diagnostic_for_owner_review"
    else:
        decision = "size_pass_only"
    return {"study": STUDY, "decision": decision, "complete": complete, "payment_pass": payment_pass,
            "order_pass": order_pass, "causal_positive": causal_positive, "gates": gates, "defects": defects,
            "harness": harness, "halts": halts, "rows": per_row, "effects": effects, "level_order": level_order,
            "totals": totals, "pairs": pairs, "candidate_calls": cand.calls(),
            "forecasts": forecasts(adm, per_row, effects, pairs)}


def forecasts(adm, per_row, effects, pairs):
    elig = set(adm["eligible_rows"])
    sel = {r: bool(per_row.get(r, {}).get("selected")) for r in per_row}
    out = {
        "P rows both reach STORE and are eligible": "held" if {"P_T", "P_C"} <= elig else "falsified",
        "H_T eligible (not captured by stock)": "held" if "H_T" in elig else "falsified",
        "H_C eligible": "held" if "H_C" in elig else "falsified",
        "J_T is stock-coded or bypassed": "held" if "J_T" not in elig else "falsified",
        "J_C reaches STORE then declines": ("held" if "J_C" in elig and not sel.get("J_C") else "untested" if "J_C" not in elig else "falsified")}
    for fam in ("P", "H"):
        t, c = f"{fam}_T", f"{fam}_C"
        out[f"{t} paid"] = "untested" if t not in per_row else ("held" if sel.get(t) else "falsified")
        out[f"{c} declines"] = "untested" if c not in per_row else ("held" if not sel.get(c) else "falsified")
        out[f"{fam}: treatment saves more than control"] = (
            "untested" if not pairs.get(fam, {}).get("observed") else
            "held" if pairs[fam]["positive_vs_both_pins"] else "falsified")
    if "J_T" in per_row:
        out["J_T declines when reached"] = "held" if not sel.get("J_T") else "falsified"
    return out


# --------------------------------------------------------------------------- commands
def run_admit(scratch, registration):
    reg_path = D / "REGISTRATION.json"
    if sha_file(reg_path) != registration:
        raise SystemExit("registration digest does not match REGISTRATION.json")
    reg = load_json(reg_path)
    manifest = load_json(scratch / "inputs" / "input-manifest.json")
    ledger = Ledger(scratch, "stock", registration)
    adm = derive_admission(registration, reg["libraries"], ledger, manifest)
    EVIDENCE.mkdir(exist_ok=True)
    copies = {"stock.jsonl": scratch / "stock.jsonl", "stock-attempts.jsonl": scratch / "stock-attempts.jsonl",
              "input-manifest.json": scratch / "inputs" / "input-manifest.json",
              "input-sha256sums": scratch / "inputs" / "input-sha256sums",
              "environment-stock.json": scratch / "environment-stock.json"}
    for name, src in copies.items():
        shutil.copyfile(src, EVIDENCE / name)
    write_canonical(EVIDENCE / "stock-score.json", adm)
    bound = {name: sha_file(EVIDENCE / name) for name in sorted(copies) + ["stock-score.json"]}
    permit = {"study": STUDY, "registration_sha256": registration, "decision": adm["decision"],
              "gate_open": adm["gate_open"], "eligible_rows": adm["eligible_rows"],
              "qualifying_primary_families": adm["qualifying_primary_families"],
              "authorized_candidate_encodes": adm["authorized_candidate_encodes"],
              "authorized_candidate_decoders_max": 9 * adm["authorized_candidate_encodes"] if adm["gate_open"] else 0,
              "authorized_token_reads_max": len(adm["eligible_rows"]) if adm["gate_open"] else 0,
              "libraries": reg["libraries"], "evidence": bound,
              "code": {name: sha_file(D / name) for name in CODE_FILES},
              "stage_a_ledger": ledger.calls(), "blockers": adm["blockers"],
              "status": "stage-B permit" if adm["gate_open"] else "stop: zero S calls"}
    write_canonical(D / "ADMISSION.json", permit)
    total = sum(p.stat().st_size for p in EVIDENCE.rglob("*") if p.is_file())
    if total > CEILINGS["tracked_bytes"]:
        raise SystemExit("tracked evidence exceeds 16 MiB")
    print(json.dumps({"admission_sha256": sha_file(D / "ADMISSION.json"), "decision": adm["decision"],
                      "eligible_rows": adm["eligible_rows"], "blockers": len(adm["blockers"])}))
    return 0 if adm["decision"] != "blocked_or_inconclusive" else 2


def run_score(scratch, admission_sha):
    permit_path = D / "ADMISSION.json"
    if sha_file(permit_path) != admission_sha:
        raise SystemExit("admission digest does not match ADMISSION.json")
    permit = load_json(permit_path)
    reg_path = D / "REGISTRATION.json"
    if sha_file(reg_path) != permit["registration_sha256"]:
        raise SystemExit("registration changed since admission")
    reg_sha, reg = permit["registration_sha256"], load_json(reg_path)
    manifest = load_json(EVIDENCE / "input-manifest.json")
    adm = derive_admission(reg_sha, reg["libraries"], Ledger(EVIDENCE, "stock", reg_sha), manifest)
    if not adm["gate_open"] or adm["eligible_rows"] != permit["eligible_rows"]:
        raise SystemExit("independent rederivation does not reproduce the permit")
    stock = Ledger(EVIDENCE, "stock", reg_sha)
    cand = Ledger(scratch, "candidate", reg_sha)
    score = derive_score(reg_sha, reg["libraries"], adm, stock, cand, manifest)
    for name in ("candidate.jsonl", "candidate-attempts.jsonl", "environment-candidate.json"):
        shutil.copyfile(scratch / name, EVIDENCE / name)
    write_canonical(EVIDENCE / "candidate-score.json", score)
    print(json.dumps({"decision": score["decision"], "payment_pass": score["payment_pass"],
                      "order_pass": score["order_pass"], "candidate_calls": score["candidate_calls"]}))
    return 0


def selftest():
    """Arithmetic on constants quoted in the brief. No data, no codec."""
    r = resource_arithmetic(49152)
    assert r["work"] == 4_980_736 and r["decode_need"] == 3_397_632 and r["m"] == 985
    assert r["body_ceiling"] == 48_167 and r["store_frame"] == 49_204 and r["selected_frame_ceiling"] == 48_219
    historical = interval(49722, 50322, {"M": 49722, "R": 49722}, {"M": 57396, "R": 57396},
                          {"M": 50322, "R": 50322}, 10 ** 9, 57344)
    assert (historical["lower"], historical["upper"]) == (50322, 56248), historical
    packed = interval(41332, 41332, {"M": 41332, "R": 41332}, {"M": 41332, "R": 41332},
                      {"M": 41332, "R": 41332}, 10 ** 9, 41280)
    assert packed["lower"] == 41332 and packed["upper"] == 40505 and packed["empty"]
    assert 45 + 36 == CEILINGS["encodes"] and 42 * 2 + 36 * 3 == 192 and 3 * 3 * 4 * 6 == 216 and 192 + 216 == 408
    assert 81 + 408 + 6 == 495 and 45 + 84 == 129 and 6 * 7 + 3 == 45 and OUTPUT_CAP == 102400
    assert 32768 * 0.2405 // 1 == 7880
    print("selftest ok: resource arithmetic, historical intervals and call ceilings")
    return 0


def main(argv):
    if not __debug__:
        raise RuntimeError("assertions required")
    cli = argparse.ArgumentParser()
    sub = cli.add_subparsers(dest="command", required=True)
    for name in ("admit", "score"):
        p = sub.add_parser(name)
        p.add_argument("scratch", type=Path)
        p.add_argument("--registration" if name == "admit" else "--admission", required=True)
    sub.add_parser("selftest")
    cfg = cli.parse_args(argv)
    if cfg.command == "selftest":
        return selftest()
    if cfg.command == "admit":
        return run_admit(cfg.scratch.resolve(), cfg.registration)
    return run_score(cfg.scratch.resolve(), cfg.admission)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
