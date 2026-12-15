"""Offline Phase 4I coverage and matched complete-frame diagnostics.

Run dashboard.py MANIFEST.jsonl OBS.jsonl OUTDIR after the record producer's
independent frame/read checks. This join does not itself decode a frame.
"""
# SPDX-License-Identifier: Apache-2.0
import argparse
import base64
import csv
import gzip
import io
import json
from pathlib import Path
import re
from collections import Counter, defaultdict


DIMENSIONS = "split key category kind system level t mode path cap memory device n source".split()
GROUP = "system split mode path device".split()
EVENTS = ("declined", "rejected", "bypassed", "fallback")
METRICS = ("eligible_files", "attempt_files", "calls", *EVENTS, "selected_files",
           "selected_blocks", "selected_bytes", "graph_leaves", "nested", "compared_files",
           "costly_files", "missed_files")
M_ONLY = {"52", "53", "54", "56", "57", "58"}


def require(value, why):
    if not value:
        raise ValueError(why)


def word(x):
    return isinstance(x, str) and bool(x.strip())


def nat(x):
    return type(x) is int and x >= 0


def digest(x):
    return isinstance(x, str) and re.fullmatch("[0-9a-f]{64}", x)


def records(path):
    by_id = {}
    with path.open(encoding="utf-8") as src:
        for line, text in enumerate(src, 1):
            obj = json.loads(text)
            require(isinstance(obj, dict) and word(obj.get("id")), f"{path.name}:{line} missing id")
            key = obj["id"]
            require(key not in by_id, f"{path.name}:{line} duplicate id {key}")
            by_id[key] = line, obj
    return by_id


def bucket(n):
    return "S0" if n < 4096 else "S1" if n < 1 << 20 else "S2" if n <= 64 << 20 else "S3"


def check_plan(m):
    for k in DIMENSIONS:
        require(k in m, f"missing {k}")
        if k in ("category", "level", "t", "n", "memory", "cap"):
            require(nat(m[k]), k)
        else:
            require(word(m[k]), k)
    require(digest(m["source"]), "source digest")
    require(m["t"] and 1 <= m["level"] <= 10 and m["mode"] in ("plain", "rebuild"), "setting")


def check_frame(m, a):
    require(digest(a.get("wire")) and a.get("restored") == m["source"], "hash mismatch")
    z = a.get("size")
    require(nat(z) and z > 0 and (not m["cap"] or z <= m["cap"]), "archive size or cap")
    for k in DIMENSIONS:
        require(a.get(k, m[k]) == m[k], f"unmatched {k}")


def check_block(m, b):
    c, f = b["codec"], b["flag"]
    require(word(c) and nat(f) and f <= 15 and nat(b["raw"]), "block")
    require(b["raw"] or (not m["n"] and c == "0" and f == 0 and not b["leaves"] and not b["nested"]), "empty STORE")
    require(not b["leaves"] or c == "12", "unexpected graph leaves")
    for k in ("leaves", "nested"):
        require(isinstance(b[k], list) and all(map(word, b[k])), k)
    if m["system"] not in ("M", "R", "R0"):
        return
    level, rb = m["level"], m["mode"] == "rebuild"
    require(c not in ("15", "21", "23", "5"), "leaf or historic reader at top level")
    require(c not in M_ONLY or m["system"] == "M", "main-only codec")
    require(f != 15 or c == "20", "PDF flag")
    if c == "20":
        require(f in (0, 15), "video/PDF")
    if c in M_ONLY | {"0", "12", "17", "31"}:
        require(f == 0, "specialist flag")
    if c == "31":
        require(level in (9, 10) and m["n"] >= 131072 and b["raw"] > 65536, "KIMG gate")
    if c in {"53", "54", "57", "58"} or f == 15:
        require(rb and m["system"] == "M", "rebuild gate")
    if c in M_ONLY or f == 15:
        require(level >= (8 if c == "58" else 10), "specialist level")


def check_observation(m, o):
    require(o["status"] in ("ok", "unsupported", "failed", "contaminated"), "status")
    for k in ("eligible", "blocks", "calls", "alternatives"):
        require(isinstance(o.get(k), list), k)
    require(all(map(word, o["eligible"])), "eligibility")
    require(isinstance(o.get("bypassed", []), list) and all(map(word, o.get("bypassed", []))),
            "bypassed routes")
    require(o.get("workers") is None or nat(o["workers"]), "workers")
    if o["status"] != "ok":
        require(word(o.get("reason")) and not o["alternatives"], "unscorable record")
        return
    require(m["system"] not in ("R", "R0") or m["mode"] == "plain", "ignored RC switch")
    check_frame(m, o)
    if not m["n"] and o["blocks"]:
        require(len(o["blocks"]) == 1 and o["size"] == 52 and m["system"] in ("R", "R0", "IR", "IR0", "PR", "PR0"), "RC empty framing")
    for b in o["blocks"]:
        check_block(m, b)
    require(sum(b["raw"] for b in o["blocks"]) == m["n"], "block byte sum")
    for c in o["calls"]:
        action = c.get("outcome")
        require(word(c["codec"]) and nat(c["size"]) and nat(c["raw"]), "call")
        require(action in (*EVENTS, None, "selected"), "trial outcome")
        if action == "declined":
            require(c["size"] == 0, "false decline")
        if action in ("selected", "rejected"):
            require(c["size"] > 0, "zero-size trial")
    seen = set()
    for a in o["alternatives"]:
        check_frame(m, a)
        arm = a["arm"]
        require(word(arm) and arm not in seen and arm != "auto", "alternative identity")
        require(a.get("eligible", True) is True and a.get("status", "ok") == "ok", "invalid arm")
        require(isinstance(a.get("cause", ""), str), "alternative cause")
        seen.add(arm)


def compare(o):
    # Alternatives are validated, eligible, matched full archives by input contract.
    # A direct payload size, rejected trial or missing reader cannot be substituted.
    alts = o["alternatives"]
    if not alts:
        return {"comparison": "unknown"}
    best = min([o["size"]] + [a["size"] for a in alts])
    regret = o["size"] - best
    winners = [a for a in alts if a["size"] == best]
    names = [a["arm"] for a in winners]
    label = "costly" if regret else "tied" if names else "smaller"
    return dict(comparison=label, best_B=best,
                best_arms=" | ".join(([] if regret else ["auto"]) + names),
                regret_B=regret, regret_pct_best=round(100 * regret / best, 6),
                cause=" | ".join(a.get("cause") or "unknown" for a in winners) if regret else "")


def describe(m, o, plan_line, raw_line):
    """Return one cell and sparse observed counts. Route rows are a second
    breakdown of the same top-level blocks, never an additional source of bytes.
    """
    status = o["status"] if o else "pending"
    row = {k: m[k] for k in ["id"] + DIMENSIONS[:-1]}
    row.update(size_class=bucket(m["n"]), workers=o.get("workers") if o else None,
               status=status, reason=o.get("reason", "") if o else "No observation",
               plan_line=plan_line, raw_line=raw_line, comparison="unknown")
    metrics = defaultdict(Counter)
    if status != "ok":
        return row, {}
    row.update(auto_B=o["size"], blocks=len(o["blocks"]), **compare(o))
    valid = bool(o["alternatives"])
    row["eligible"] = int(bool(o["eligible"]) or valid) or None
    for codec in o["eligible"]:
        metrics[codec]["eligible_files"] = 1
    for name in o.get("bypassed", []):
        metrics[name]["bypassed"] += 1
    for c in o["calls"]:
        event = c.get("outcome")
        v = metrics[c["codec"]]
        if event != "bypassed":
            v["calls"] += 1
            v["attempt_files"] = 1
        if event in EVENTS:
            v[event] += 1
        elif c["size"] == 0:
            v["declined"] += 1
    chosen = []
    for b in o["blocks"]:
        codec = b["codec"]
        route = f'{codec}/t{b["flag"]}'
        chosen.append(route)
        for label in (codec, route):
            v = metrics[label]
            v["selected_files"] = 1
            v["selected_blocks"] += 1
            v["selected_bytes"] += b["raw"]
            if valid:
                v["compared_files"] = 1
                v["costly_files"] = int(row["regret_B"] > 0)
        for child in b["leaves"]:
            metrics[child]["graph_leaves"] += 1
        for child in b["nested"]:
            metrics[child]["nested"] += 1
    if row["comparison"] == "costly":
        for a in o["alternatives"]:
            if a["size"] == row["best_B"]:
                metrics[a["arm"]]["missed_files"] = 1
    row["routes"] = " ".join(dict.fromkeys(chosen)) or "empty"
    for name in ("calls", *EVENTS, "graph_leaves", "nested"):
        row[name] = sum(v[name] for v in metrics.values()) or None
    return row, {k: dict(v) for k, v in metrics.items()}


def join(manifest, observations):
    plan, actual = records(manifest), records(observations)
    require(plan, "empty manifest")
    require(not (actual.keys() - plan.keys()), "observation outside manifest")
    seen = set()
    for key, (pl, m) in plan.items():
        rl, o = actual.get(key, (None, None))
        try:
            check_plan(m)
            signature = tuple(m[k] for k in DIMENSIONS)
            require(signature not in seen, "duplicate condition")
            seen.add(signature)
            if o:
                check_observation(m, o)
            row, metrics = describe(m, o, pl, rl)
        except (KeyError, TypeError, ValueError) as err:
            raise ValueError(f"{key}, plan {pl}, observation {rl}: {err}") from err
        yield row, metrics, m, o


def aggregate(data):
    totals = defaultdict(Counter)
    grouped = defaultdict(Counter)
    for row, metrics, _, _ in data:
        k = tuple(row[c] for c in GROUP)
        t = totals[k]
        t["planned"] += 1
        t[row["status"]] += 1
        if row["status"] == "ok":
            t["valid_B"] += row["n"]
            t["valid_blocks"] += row["blocks"]
        for route, values in metrics.items():
            grouped[k, route].update(values)
    for (k, route), values in sorted(grouped.items()):
        t = totals[k]
        out = dict(zip(GROUP, k))
        out.update(route=route, valid_files=t["ok"], valid_B=t["valid_B"], valid_blocks=t["valid_blocks"])
        out.update({field: values.get(field) for field in METRICS})
        if t["valid_B"] and values["selected_files"]:
            out["selected_pct"] = round(100 * values["selected_bytes"] / t["valid_B"], 6)
        yield out


def write_csv(path, fields, rows):
    with path.open("w", encoding="utf-8", newline="") as fd:
        table = csv.DictWriter(fd, fieldnames=fields, lineterminator="\n")
        table.writeheader()
        table.writerows(rows)


def render(manifest, observations, outdir):
    data = list(join(manifest, observations))
    outdir.mkdir(parents=True, exist_ok=True)
    fields = ["id", *DIMENSIONS[:-1], "size_class", "workers", "status", "reason",
              "plan_line", "raw_line", "eligible", "blocks", "routes", "calls", *EVENTS,
              "graph_leaves", "nested", "auto_B", "comparison", "best_B",
              "best_arms", "regret_B", "regret_pct_best", "cause"]
    write_csv(outdir / "cells.csv", fields, (d[0] for d in data))
    write_csv(outdir / "routes.csv", [*GROUP, "route", "valid_files", "valid_B", "valid_blocks",
                                      *METRICS, "selected_pct"], aggregate(data))
    raw = json.dumps([METRICS, data], sort_keys=True, separators=(",", ":"), allow_nan=False).encode()
    if len(raw) < 750000:
        payload = raw.decode().replace("<", "\\u003c")
    else:
        buf = io.BytesIO()
        with gzip.GzipFile(filename="", fileobj=buf, mode="wb", mtime=0, compresslevel=6) as fd:
            fd.write(raw)
        payload = base64.b64encode(buf.getvalue()).decode()
    template = Path(__file__).with_name("dashboard.html").read_text(encoding="utf-8")
    (outdir / "index.html").write_text(template.replace("@@DATA@@", payload), encoding="utf-8")
    print(f"Dashboard: {len(data)} planned cells, {dict(Counter(d[0]['status'] for d in data))}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("manifest", "observations", "outdir"):
        parser.add_argument(key, type=Path)
    render(**vars(parser.parse_args()))
