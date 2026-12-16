"""Untimed driver for K4I8-PAIR-v1: generate, stock (stage A) and candidate (stage B).

Every invocation runs through phase4i8store/guarded.py. The driver records an attempt before each native
call and its result immediately after (append-only, flushed, fsynced), never retries, and never loads an
S library in stage A. It records no wall-clock time. The scratch directory X is supplied by the caller.

  run.py generate  X --registration SHA
  run.py stock     X --registration SHA
  run.py candidate X --admission SHA
"""
# SPDX-License-Identifier: Apache-2.0
import argparse
import ctypes as ct
import hashlib
import json
import os
import platform
import stat
import sys
from pathlib import Path

import audit
import recipes
import tokens
from audit import (CAND_ARMS, CAND_READERS, CEILINGS, FLOOR_ARMS, FLOOR_MEMORY, MEMORY, NEG_CHECKS, OUTPUT_CAP,
                   ROW_IDS, ROW_N, STAT_FIELDS, STOCK_READERS, STOCK_SCHEDULE, TEAMS, enc_cell, neg_cell,
                   read_cell, token_cell)

D = Path(__file__).resolve().parent
SCRATCH_RESERVE = 2 * OUTPUT_CAP + (1 << 20)


class Halt(Exception):
    def __init__(self, reason, cls):
        super().__init__(reason)
        self.reason, self.cls = reason, cls


class Blocked(SystemExit):
    pass


def sha(data):
    return hashlib.sha256(data).hexdigest()


def line(row):
    return json.dumps(row, sort_keys=True, separators=(",", ":"), ensure_ascii=False) + "\n"


def pub(cell):
    return {k: cell[k] for k in ("stage", "row", "arm", "level", "team", "memory", "sub")}


# --------------------------------------------------------------------------- identity and scratch
def require_guarded():
    if not __debug__:
        raise Blocked("assertions are required")
    if os.environ.get("PYTHONDONTWRITEBYTECODE") != "1" or not sys.flags.dont_write_bytecode:
        raise Blocked("run through phase4i8store/guarded.py with bytecode writes off")


def load_registration(digest):
    path = D / "REGISTRATION.json"
    if audit.sha_file(path) != digest:
        raise Blocked("registration digest does not match REGISTRATION.json")
    reg = audit.load_json(path)
    for name, expected in reg["files"].items():
        if audit.sha_file(D / name) != expected:
            raise Blocked(f"{name} differs from the registered digest")
    return reg


def scratch_used(root):
    total = 0
    for dirpath, _, files in os.walk(root):
        total += 4096
        for name in files:
            st = os.lstat(os.path.join(dirpath, name))
            total += max(st.st_size, getattr(st, "st_blocks", 0) * 512)
    return total


def private_scratch(arg):
    root = Path(arg)
    if not root.is_absolute() or not root.is_dir() or root.is_symlink():
        raise Blocked("scratch must be an existing absolute private directory")
    st = os.lstat(root)
    if st.st_mode & 0o077 or st.st_uid != os.getuid():
        raise Blocked("scratch must be owned by the caller with mode 0700")
    return root.resolve()


def crc32c(data):
    crc = 0xFFFFFFFF
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = (crc >> 1) ^ (0x82F63B78 if crc & 1 else 0)
    return crc ^ 0xFFFFFFFF


def u(frame, start, width):
    return int.from_bytes(frame[start:start + width], "little")


def parse_frame(frame, source):
    f = {"total": len(frame), "magic_ok": frame[:4] == b"CZN1", "version": frame[4] if len(frame) > 4 else None,
         "mode": frame[5] if len(frame) > 5 else None, "orig": u(frame, 12, 8), "nblocks": u(frame, 20, 4)}
    blocks = f["nblocks"]
    f["layout"], f["block_checksums"] = [], []
    if not f["magic_ok"] or blocks < 1 or 32 + 16 * blocks > len(frame):
        f["reconcile"] = False
        return f
    for k in range(32, 32 + 16 * blocks, 16):
        f["layout"].append({"raw": u(frame, k, 4), "comp": u(frame, k + 4, 4), "codec": frame[k + 12], "flag": frame[k + 13]})
        f["block_checksums"].append(u(frame, k + 8, 4))
    f["reconcile"] = 32 + 16 * blocks + sum(e["comp"] for e in f["layout"]) == len(frame)
    f["crc_stored"], f["crc_computed"] = u(frame, 28, 4), crc32c(frame[:28] + frame[32:32 + 16 * blocks])
    start = 32 + 16 * blocks
    f["plan_first_hex"] = frame[start:start + 4].hex()
    if blocks == 1 and f["layout"][0]["codec"] == 0 and f["reconcile"]:
        f["store_body_is_raw"] = frame[start + 4:] == source
    return f


# --------------------------------------------------------------------------- native layer
class Event(ct.Structure):
    _fields_ = [(k, ct.c_uint64) for k in "worker codec raw size cap level".split()]


class Buf:
    """A buffer with eight zero guard bytes on each side."""

    def __init__(self, size, data=None):
        self.size = size
        self.raw = ct.create_string_buffer(size + 16)
        self.addr = ct.addressof(self.raw) + 8
        if data is not None:
            assert len(data) == size
            ct.memmove(self.addr, data, size)

    def guards_ok(self):
        b = self.raw.raw
        return b[:8] == bytes(8) and b[8 + self.size:] == bytes(8)

    def read(self, count=None):
        count = self.size if count is None else count
        return self.raw.raw[8:8 + count]


def load_library(root, build, name):
    path = root / build["library_root"] / name
    st = os.lstat(path)
    if not stat.S_ISREG(st.st_mode):
        raise Blocked(f"{name} is not a regular non-symlink file")
    expected = build["libraries"][name]
    if sha(path.read_bytes()) != expected or expected != audit.LIBRARIES[name]:
        raise Blocked(f"{name} does not match its registered identity")
    lib = ct.CDLL(str(path))
    P, N, I, L = ct.c_void_p, ct.c_size_t, ct.c_int, ct.c_int64

    def setup(fn, ret, *args):
        f = getattr(lib, fn)
        f.argtypes, f.restype = list(args), ret
        return f

    rc = setup("kolmo_set_gpu", I, I)(0)
    setup("i4_encode", L, P, N, P, N, I, I, N, I, I)
    setup("i4_decode", L, P, N, P, N, I, N)
    setup("i4_size", L, P, N)
    setup("i4_decl", L, P, N)
    setup("i4_events", ct.c_uint, ct.POINTER(Event))
    if name == "A-stock":
        setup("l8_eligibility_key", ct.c_char_p, ct.c_uint, ct.c_uint)
        setup("l8_eligibility_value", ct.c_int64, ct.c_uint, ct.c_uint, ct.c_uint)
        setup("l8_eligibility_count", ct.c_uint, ct.c_uint)
    if name.startswith("S-"):
        setup("l8_store_stat", ct.c_uint64, ct.c_uint)
    lib.sha256, lib.gpu_rc = expected, rc
    return lib


def read_trace(lib):
    try:
        def fields(group, ordinal):
            values, index = {}, 0
            while (name := lib.l8_eligibility_key(group, index)) is not None:
                value = lib.l8_eligibility_value(group, ordinal, index)
                if value == -(1 << 63):
                    raise ValueError("observer returned an unavailable value inside a reached stage")
                values[name.decode()] = value
                index += 1
            return values
        count = lib.l8_eligibility_count
        if not (count(0) == 1 and count(1) <= 1 and count(2) == count(3) <= 128):
            raise ValueError("observer counts are inconsistent")
        return {"wrapper": fields(0, 0), "job": fields(1, 0) if count(1) else None,
                "blocks": [{"tests": fields(2, i), "facts": fields(3, i)} for i in range(count(2))]}
    except (ValueError, AssertionError) as error:
        return {"error": str(error)}


def read_events(lib):
    items = (Event * 1024)()
    count = lib.i4_events(items)
    if count > 1024:
        return {"count": count, "error": "event log overflow"}
    rows = [[int(v.worker), int(v.codec), int(v.raw), int(v.size), int(v.cap), int(v.level)] for v in items[:count]]
    workers = sorted({r[0] for r in rows})
    ordinal = {w: i for i, w in enumerate(workers)}
    shaped = [[ordinal[r[0]]] + r[1:] for r in rows]
    return {"count": count, "workers_observed": len(workers),
            "job_workers": len({r[0] for r in rows if r[1] == 900}), "digest": sha(line(shaped).encode()),
            "items": shaped[:128]}


# --------------------------------------------------------------------------- journal
class Journal:
    def __init__(self, root, stage, reg, context):
        self.root, self.stage, self.reg, self.context = root, stage, reg, context
        self.ledger = audit.Ledger(root, stage, reg)
        if self.ledger.problems:
            raise Blocked("journal is inconsistent: " + "; ".join(self.ledger.problems[:5]))
        if any(a.get("context") != context for a in self.ledger.attempts.values()):
            raise Blocked("an earlier attempt was made under a different code, registration or input context")
        names = audit.Ledger.FILES[stage]
        self.attempts_path, self.results_path = root / names[0], root / names[1]
        self.seq = len(self.ledger.attempts) + len(self.ledger.results) + len(self.ledger.skips)
        self.att = open(self.attempts_path, "a", encoding="utf-8")
        self.res = open(self.results_path, "a", encoding="utf-8")
        os.fsync(self.att.fileno())
        os.fsync(self.res.fileno())

    def done(self, key):
        return key in self.ledger.results or key in self.ledger.skips

    def result_of(self, key):
        return self.ledger.results.get(key)

    def _append(self, handle, row):
        handle.write(line(row))
        handle.flush()
        os.fsync(handle.fileno())
        self.seq += 1

    def attempt(self, cell):
        row = {"kind": "attempt", "key": cell["key"], "seq": self.seq, "cell": pub(cell), "context": self.context}
        self._append(self.att, row)
        self.ledger.attempts[cell["key"]] = row

    def result(self, cell, body):
        row = {"kind": "result", "key": cell["key"], "seq": self.seq, "cell": pub(cell), "context": self.context}
        row.update(body)
        self._append(self.res, row)
        self.ledger.results[cell["key"]] = row
        return row

    def skip(self, cell, reason):
        row = {"kind": "skip", "key": cell["key"], "seq": self.seq, "cell": pub(cell), "reason": reason}
        self._append(self.res, row)
        self.ledger.skips[cell["key"]] = row

    def halt(self, reason, cls):
        self._append(self.res, {"kind": "halt", "seq": self.seq, "reason": reason, "class": cls})
        self.ledger.halts.append({"reason": reason, "class": cls})


# --------------------------------------------------------------------------- the driver
class Driver:
    def __init__(self, root, stage, reg_sha, reg, build, library_names, manifest):
        self.root, self.stage, self.reg_sha, self.reg, self.build = root, stage, reg_sha, reg, build
        self.manifest = manifest
        self.entries = {r["id"]: r for r in manifest["rows"]}
        manifest_sha = audit.sha_file(root / "inputs" / "input-manifest.json")
        self.context = sha(audit.canonical_json({"registration": reg_sha, "files": reg["files"], "manifest": manifest_sha}))
        self.libs = {name: load_library(root, build, name) for name in library_names}
        self.journal = Journal(root, stage, reg_sha, self.context)
        (root / "frames").mkdir(exist_ok=True)
        (root / "tokens").mkdir(exist_ok=True)
        self.sources = {}
        env = {"stage": stage, "python": sys.version, "executable": sys.executable, "machine": platform.machine(),
               "system": platform.system(), "release": platform.release(), "assertions": __debug__,
               "dont_write_bytecode": bool(sys.flags.dont_write_bytecode), "compiler_on_record": reg["toolchain"]["compiler"],
               "flags_on_record": reg["toolchain"]["flags"],
               "libraries": {n: {"sha256": lib.sha256, "gpu_disable_rc": lib.gpu_rc} for n, lib in self.libs.items()}}
        (root / f"environment-{stage}.json").write_bytes(audit.canonical_json(env))

    # -- bookkeeping
    def counts(self):
        total = {"encodes": 0, "decoders": 0, "token_reads": 0}
        for stage in ("stock", "candidate"):
            ledger = self.journal.ledger if stage == self.stage else audit.Ledger(self.root, stage, self.reg_sha)
            for k, v in ledger.calls().items():
                total[k] += v
        return total

    def source(self, row):
        if row not in self.sources:
            data = (self.root / "inputs" / f"{row}.bin").read_bytes()
            if sha(data) != self.entries[row]["sha256"] or len(data) != ROW_N:
                raise Blocked(f"input {row} differs from the committed manifest")
            self.sources[row] = data
        return self.sources[row]

    def begin(self, cell, kind):
        """True if the cell must run now. Enforces the call and scratch ceilings before the attempt."""
        if self.journal.done(cell["key"]):
            return False
        if cell["key"] in self.journal.ledger.attempts:
            raise Blocked(f"unresolved attempt {cell['key']}")
        c = self.counts()
        limits = {"enc": ("encodes", CEILINGS["encodes"]), "dec": ("decoders", CEILINGS["decoders"]),
                  "token": ("token_reads", CEILINGS["token_reads"])}[kind]
        if c[limits[0]] + 1 > limits[1]:
            raise Halt(f"{limits[0]} ceiling {limits[1]} would be crossed", "ledger")
        if kind == "enc" and self.stage == "stock" and c["encodes"] + 1 > CEILINGS["stage_a_encodes"]:
            raise Halt("stage A encode ceiling 45 would be crossed", "ledger")
        if scratch_used(self.root) + SCRATCH_RESERVE > CEILINGS["scratch_bytes"]:
            raise Halt("scratch ceiling would be crossed", "ledger")
        self.journal.attempt(cell)
        return True

    def frame_of(self, enc_result):
        data = (self.root / enc_result["frame_file"]).read_bytes()
        if sha(data) != enc_result["wire"]:
            raise Halt("a retained frame no longer matches its digest", "guard")
        return data

    # -- one encode
    def encode(self, cell):
        if not self.begin(cell, "enc"):
            return self.journal.result_of(cell["key"])
        row, arm, level, team, memory = cell["row"], cell["arm"], cell["level"], cell["team"], cell["memory"]
        source, lib = self.source(row), self.libs[arm]
        src, out = Buf(ROW_N, source), Buf(OUTPUT_CAP)
        status = lib.i4_encode(src.addr, ROW_N, out.addr, OUTPUT_CAP, level, team, memory, 0, 0)
        body = {"n": ROW_N, "input_sha256": self.entries[row]["sha256"], "library_sha256": lib.sha256,
                "output_cap": OUTPUT_CAP, "status": int(status), "source_intact": src.read() == source}
        if arm == "A-stock":
            body["trace"] = read_trace(lib)
        if arm.startswith("S-"):
            body["stats"] = {k: int(lib.l8_store_stat(i)) for i, k in enumerate(STAT_FIELDS + [])}
        if arm == "S-trace":
            body["events"] = read_events(lib)
        if 0 < status <= OUTPUT_CAP:
            frame = out.read(status)
            fbuf = Buf(status, frame)
            body["size_query"] = int(lib.i4_size(fbuf.addr, status))
            body["declared"] = int(lib.i4_decl(fbuf.addr, status))
            body["guards_ok"] = out.guards_ok() and src.guards_ok() and fbuf.guards_ok()
            body["bytes"], body["wire"] = status, sha(frame)
            body["frame"] = parse_frame(frame, source)
            name = f"frames/{sha(cell['key'].encode())[:24]}.bin"
            with open(self.root / name, "wb") as handle:
                handle.write(frame)
                handle.flush()
                os.fsync(handle.fileno())
            body["frame_file"] = name
        else:
            body["guards_ok"] = out.guards_ok() and src.guards_ok()
        result = self.journal.result(cell, body)
        if not result["guards_ok"] or not result["source_intact"]:
            raise Halt(f"buffer guard or source integrity failed in {cell['key']}", "guard")
        return result

    # -- one decode (positive readback or negative check)
    def decode(self, cell, frame, out_cap, team, memory, extra=None):
        if not self.begin(cell, "dec"):
            return self.journal.result_of(cell["key"])
        reader = cell["sub"].split("/")[1]
        lib = self.libs[reader]
        fbuf, out = Buf(len(frame), frame), Buf(out_cap)
        rc = int(lib.i4_decode(fbuf.addr, len(frame), out.addr, out_cap, team, memory))
        body = {"library_sha256": lib.sha256, "frame_wire": sha(frame), "decoder_team": team, "decode_memory": memory,
                "out_cap": out_cap, "status": rc, "output_sha256": sha(out.read()) if rc == out_cap else None,
                "guards_ok": fbuf.guards_ok() and out.guards_ok(), "frame_intact": fbuf.read() == frame}
        if extra:
            body.update(extra)
        if cell["sub"].startswith("neg/"):
            body["code_class"] = "adapter_refusal" if rc == -102 else "library_refusal" if rc < 0 else "accepted"
        if rc >= 0 and rc != out_cap:
            body["guards_ok"] = False
        result = self.journal.result(cell, body)
        if not result["guards_ok"] or not result["frame_intact"]:
            raise Halt(f"buffer guard failed in {cell['key']}", "guard")
        return result

    def read(self, cell, enc_result):
        return self.decode(cell, self.frame_of(enc_result), ROW_N, cell["team"], MEMORY)

    def negative(self, cell, enc_result, check):
        frame, declared = self.frame_of(enc_result), enc_result["declared"]
        tampered = bytearray(frame)
        tampered[40] ^= 1
        wire, cap, memory = {"truncation": (frame[:-1], ROW_N, declared), "short_output": (frame, ROW_N - 1, declared),
                             "checksum": (bytes(tampered), ROW_N, declared),
                             "short_memory": (frame, ROW_N, declared - 1)}[check]
        return self.decode(cell, wire, cap, 1, memory, {"check": check})

    # -- halting
    def stop(self, cells, reason, cls):
        self.journal.halt(reason, cls)
        for c in audit.missing_required(self.journal.ledger, cells):
            self.journal.skip(c, f"unrun: halted ({cls}): {reason}")


# --------------------------------------------------------------------------- stage A
def run_stock(root, reg_sha, reg, build, manifest):
    drv = Driver(root, "stock", reg_sha, reg, build, ["M-clean", "R-clean", "A-stock"], manifest)
    plan = audit.stock_cells(reg_sha)
    try:
        for row in ROW_IDS:
            for arm, level in STOCK_SCHEDULE:
                enc = drv.encode(enc_cell(reg_sha, "stock", row, arm, level, 1, MEMORY))
                if enc["status"] > 0:
                    for reader in STOCK_READERS:
                        drv.read(read_cell(reg_sha, enc_cell(reg_sha, "stock", row, arm, level, 1, MEMORY), reader), enc)
            if row == "P_T":
                for arm in FLOOR_ARMS:
                    drv.encode(enc_cell(reg_sha, "stock", row, arm, 8, 1, FLOOR_MEMORY))
    except Halt as halt:
        drv.stop(plan, halt.reason, halt.cls)
        print(f"HALT {halt.cls}: {halt.reason}")
        return 3
    left = audit.missing_required(drv.journal.ledger, plan)
    print(f"stock stage complete: {len(drv.journal.ledger.results)} results, {len(left)} cells without a result")
    return 0 if not left else 3


# --------------------------------------------------------------------------- stage B
def verify_permit(root, admission_sha, reg_sha, reg):
    path = D / "ADMISSION.json"
    if audit.sha_file(path) != admission_sha:
        raise Blocked("the candidate pass requires the committed admission digest")
    permit = audit.load_json(path)
    if permit["registration_sha256"] != reg_sha or permit["libraries"] != reg["libraries"]:
        raise Blocked("permit is bound to a different registration or library set")
    if permit["code"] != {n: audit.sha_file(D / n) for n in audit.CODE_FILES}:
        raise Blocked("code differs from the permit")
    for name, expected in permit["evidence"].items():
        if audit.sha_file(D / "evidence" / name) != expected:
            raise Blocked(f"committed evidence {name} differs from the permit")
    for name in ("stock.jsonl", "stock-attempts.jsonl"):
        if audit.sha_file(root / name) != permit["evidence"][name]:
            raise Blocked(f"scratch {name} differs from the committed evidence")
    manifest = audit.load_json(root / "inputs" / "input-manifest.json")
    adm = audit.derive_admission(reg_sha, reg["libraries"], audit.Ledger(root, "stock", reg_sha), manifest)
    if not adm["gate_open"] or adm["eligible_rows"] != permit["eligible_rows"] or not permit["gate_open"]:
        raise Blocked("independent rederivation does not reproduce an open gate")
    if permit["authorized_candidate_encodes"] != 6 * len(adm["eligible_rows"]):
        raise Blocked("authorized call count disagrees with the admitted rows")
    return permit, adm, manifest


def check_candidate(drv, row, enc, result, adm_obs, state):
    """Immediate stage-B checks. Raise Halt on any correctness defect."""
    key = enc["key"]
    facts = adm_obs["facts"]
    if result["status"] <= 0 or not audit.frame_sound(result, ROW_N):
        raise Halt(f"{key}: no sound frame", "correctness")
    stats = result["stats"]
    expected = {"attempted": 1, "raw": facts["raw"], "bwt_size": facts["final_body"], "allowance": facts["allowance"],
                "memory": facts["estimate"]}
    if any(stats[k] != v for k, v in expected.items()):
        raise Halt(f"{key}: l8_store_stat disagrees with the observer", "correctness")
    layout = [{k: e[k] for k in ("raw", "comp", "codec", "flag")} for e in result["frame"]["layout"]]
    if stats["selected"]:
        ok = (0 < stats["coded"] <= stats["allowance"] and layout == [{"raw": ROW_N, "comp": stats["coded"] + 4, "codec": 24, "flag": 0}]
              and result["bytes"] == 52 + stats["coded"] and result["frame"].get("plan_first_hex") == "00000000")
    else:
        base = drv.counts_base[row]
        ok = stats["coded"] == 0 and result["wire"] == base
    if not ok:
        raise Halt(f"{key}: selection shape or exact M8 decline violated", "correctness")
    sig = (result["wire"], tuple(sorted(stats.items())))
    if state.setdefault(row, sig) != sig:
        raise Halt(f"{key}: frame or stats differ across clean/trace or teams", "correctness")


def run_candidate(root, admission_sha, reg_sha, reg, build):
    permit, adm, manifest = verify_permit(root, admission_sha, reg_sha, reg)
    drv = Driver(root, "candidate", reg_sha, reg, build, ["M-clean", "R-clean", "S-clean", "S-trace"], manifest)
    stock = audit.Ledger(root, "stock", reg_sha)
    admitted = adm["eligible_rows"]
    obs = {o["row"]: o for o in adm["observations"]}
    drv.counts_base = {r: stock.results[enc_cell(reg_sha, "stock", r, "M-clean", 8, 1, MEMORY)["key"]]["wire"] for r in admitted}
    state = {}
    try:
        for row in admitted:
            for enc in audit.candidate_encodes(reg_sha, row):
                result = drv.encode(enc)
                check_candidate(drv, row, enc, result, obs[row], state)
                for reader in CAND_READERS:
                    rd = drv.read(read_cell(reg_sha, enc, reader), result)
                    if not (rd["status"] == ROW_N and rd["output_sha256"] == drv.entries[row]["sha256"]):
                        raise Halt(f"{rd['key']}: readback is not exact", "correctness")
            for team in TEAMS:
                enc = enc_cell(reg_sha, "candidate", row, "S-clean", 8, team, MEMORY)
                result = drv.journal.result_of(enc["key"])
                if not audit.parent_ok(result, "selected"):
                    continue
                for reader in CAND_READERS:
                    for check in NEG_CHECKS:
                        n = drv.negative(neg_cell(reg_sha, enc, reader, check, result["declared"]), result, check)
                        if n["status"] >= 0:
                            raise Halt(f"{n['key']}: a tampered or shortened input was accepted", "correctness")
            t1 = enc_cell(reg_sha, "candidate", row, "S-clean", 8, 1, MEMORY)
            result = drv.journal.result_of(t1["key"])
            if audit.parent_ok(result, "selected"):
                inspect_row(drv, row, result, manifest, reg_sha)
    except Halt as halt:
        plan = audit.candidate_cells(reg_sha, admitted, drv.journal.ledger.results)
        drv.stop(plan, halt.reason, halt.cls)
        print(f"HALT {halt.cls}: {halt.reason}")
        return 3
    left = audit.missing_required(drv.journal.ledger, audit.candidate_cells(reg_sha, admitted, drv.journal.ledger.results))
    print(f"candidate stage complete: {len(drv.journal.ledger.results)} results, {len(left)} cells without a result")
    return 0 if not left else 3


def inspect_row(drv, row, enc_result, manifest, reg_sha):
    cell = token_cell(reg_sha, enc_result["cell"] | {"key": enc_result["key"]})
    if not drv.begin(cell, "token"):
        return
    frame = drv.frame_of(enc_result)
    marks = tokens.build_marks(audit.ROW_BY_ID[row]["family"], manifest["design"], ROW_N)
    try:
        report = tokens.inspect(frame, ROW_N, drv.source(row), marks)
        detail_path = drv.root / "tokens" / f"{row}.jsonl"
        text = "".join(line(t) for t in report["details"])
        detail_path.write_text(text, encoding="utf-8")
        body = {"ok": True, "summary": report["summary"], "detail_sha256": sha(text.encode()),
                "detail_rows": len(report["details"]), "error": None}
    except tokens.TokenError as error:
        body = {"ok": False, "summary": None, "detail_sha256": None, "detail_rows": 0, "error": str(error)}
    drv.journal.result(cell, body)


# --------------------------------------------------------------------------- generate and CLI
def cmd_generate(root, reg_sha, reg):
    manifest = recipes.generate(root, reg_sha)
    print(json.dumps({"valid": manifest["valid"], "rows": {r["id"]: r["sha256"] for r in manifest["rows"]},
                      "manifest_sha256": audit.sha_file(root / "inputs" / "input-manifest.json")}))
    return 0


def main(argv):
    require_guarded()
    cli = argparse.ArgumentParser()
    cli.add_argument("command", choices=("generate", "stock", "candidate"))
    cli.add_argument("scratch")
    cli.add_argument("--registration")
    cli.add_argument("--admission")
    cfg = cli.parse_args(argv)
    root = private_scratch(cfg.scratch)
    if cfg.command == "candidate":
        if not cfg.admission:
            raise Blocked("candidate requires --admission")
        permit = audit.load_json(D / "ADMISSION.json")
        reg_sha = permit["registration_sha256"]
    else:
        if not cfg.registration:
            raise Blocked(f"{cfg.command} requires --registration")
        reg_sha = cfg.registration
    reg = load_registration(reg_sha)
    if scratch_used(root) + SCRATCH_RESERVE > CEILINGS["scratch_bytes"]:
        raise Blocked("scratch ceiling would be crossed")
    if cfg.command == "generate":
        return cmd_generate(root, reg_sha, reg)
    manifest = audit.load_json(root / "inputs" / "input-manifest.json")
    if not manifest.get("valid"):
        raise Blocked("input realization is invalid")
    build = audit.load_json(D / "BUILD.json")
    if cfg.command == "stock":
        return run_stock(root, reg_sha, reg, build, manifest)
    return run_candidate(root, cfg.admission, reg_sha, reg, build)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
