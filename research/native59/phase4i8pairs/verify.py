"""Offline verifier for K4I8-PAIR-v1. Works from committed files alone.

It loads no library, generates no input and calls no codec. It rejects duplicate or wrongly keyed cells,
unexplained missing cells, unexpected invocations and changed digests, checks that the prior manifests
(phase4i8store and phase4i8eligibility SHA256SUMS) are unchanged, and recomputes the admission and, when
present, the scoring decision from the receipts, including a stage-A stop. Receipts cannot reproduce
scratch bytes that are absent.

Run through the guard wrapper:
  guarded.py python3 -B research/native59/phase4i8pairs/verify.py
"""
# SPDX-License-Identifier: Apache-2.0
import json
import sys
from pathlib import Path

import audit
from audit import CEILINGS, D, EVIDENCE, NATIVE, canonical_json, load_json, sha_file

KNOWN_EVIDENCE = {"stock.jsonl", "stock-attempts.jsonl", "input-manifest.json", "input-sha256sums",
                  "environment-stock.json", "stock-score.json", "candidate.jsonl", "candidate-attempts.jsonl",
                  "environment-candidate.json", "candidate-score.json"}
PRIOR = ("phase4i8store", "phase4i8eligibility")
ARM_LIBS = {"stock": ("M-clean", "R-clean", "A-stock"), "candidate": ("M-clean", "R-clean", "S-clean", "S-trace")}


def check_prior(problems):
    for name, key in (("phase4i8store", "phase4i8store/SHA256SUMS"), ("phase4i8eligibility", "phase4i8eligibility/SHA256SUMS")):
        folder = NATIVE / name
        manifest = folder / "SHA256SUMS"
        if sha_file(manifest) != audit.INHERITED_FILES[key]:
            problems.append(f"{key} changed")
            continue
        listed = {}
        for text in manifest.read_text().splitlines():
            digest, _, rel = text.partition("  ")
            listed[rel] = digest
        for rel, digest in listed.items():
            if not (folder / rel).is_file() or sha_file(folder / rel) != digest:
                problems.append(f"{name}/{rel} changed or missing")
        actual = {p.relative_to(folder).as_posix() for p in folder.rglob("*")
                  if p.is_file() and p != manifest and "__pycache__" not in p.parts}
        if actual != set(listed):
            problems.append(f"{name} has files outside its manifest: {sorted(actual ^ set(listed))}")
    for rel, digest in audit.INHERITED_FILES.items():
        if sha_file(NATIVE / rel) != digest:
            problems.append(f"inherited asset {rel} changed")


def check_registration(problems):
    path = D / "REGISTRATION.json"
    if not path.is_file():
        problems.append("REGISTRATION.json is missing")
        return None, None
    reg, digest = load_json(path), sha_file(path)
    if canonical_json(reg) != path.read_bytes():
        problems.append("REGISTRATION.json is not canonical")
    for name, expected in reg["files"].items():
        if sha_file(D / name) != expected:
            problems.append(f"{name} differs from its registered digest")
    if set(reg["files"]) != set(audit.CODE_FILES):
        problems.append("registered file set differs from the expected code set")
    if reg["libraries"] != audit.LIBRARIES or reg["design_sha256"] != audit.DESIGN_SHA256 or reg["brief_sha256"] != audit.BRIEF_SHA256:
        problems.append("registered library or source digests differ")
    return reg, digest


def check_manifest(manifest, problems):
    rows = manifest.get("rows", [])
    if not manifest.get("valid") or manifest.get("failed_checks"):
        problems.append("input realization is not valid")
    if [r["id"] for r in rows] != list(audit.ROW_IDS) or any(r.get("bytes") != audit.ROW_N for r in rows):
        problems.append("input manifest does not list the six 49152-byte rows in order")
    if len({r.get("sha256") for r in rows}) != 6:
        problems.append("input digests are not six distinct values")
    if not all(c["ok"] for c in manifest.get("pair_checks", [])):
        problems.append("a recorded pair check failed")
    sums = (EVIDENCE / "input-sha256sums").read_text()
    if sums != "".join(f"{r['sha256']}  {r['file']}\n" for r in rows):
        problems.append("input-sha256sums disagrees with the manifest")


def check_token_rows(score, problems):
    for row, info in score["rows"].items():
        tk = info.get("token")
        if not tk:
            if info.get("selected"):
                problems.append(f"{row} was selected but has no token inspection")
            continue
        if not tk["ok"]:
            continue
        s = tk["summary"]
        if s["z"] != 6 + s["sum_k"] or s["sum_length"] != s["n"] or not s["q_bound_ok"]:
            problems.append(f"{row} token accounting does not recompute")
        if "credit" in s:
            if s["credit"] != s["marked_u"] - s["marked_k"] - s["marked_tokens"] or s["covered_bytes"] != s["marked_u"]:
                problems.append(f"{row} credit does not recompute")
            if s["material"] != (s["coverage"] >= 0.5 and s["credit"] >= 985) or s["coverage"] != round(s["covered_bytes"] / s["target_total"], 10):
                problems.append(f"{row} material witness does not recompute")
        if info.get("selected") and s["z"] != info["coded"]:
            problems.append(f"{row} token body length differs from the coded bytes")


def main():
    if not __debug__:
        raise RuntimeError("assertions required")
    problems, notes = [], []
    check_prior(problems)
    reg, reg_sha = check_registration(problems)
    if reg is None:
        return finish(problems, notes)
    notes.append(f"registration {reg_sha}")
    permit_path = D / "ADMISSION.json"
    if not permit_path.is_file():
        notes.append("no admission yet: registration state only, no evidence to verify")
        return finish(problems, notes)

    permit = load_json(permit_path)
    if canonical_json(permit) != permit_path.read_bytes():
        problems.append("ADMISSION.json is not canonical")
    if permit["registration_sha256"] != reg_sha:
        problems.append("ADMISSION.json is bound to another registration")
    present = {p.name for p in EVIDENCE.iterdir()} if EVIDENCE.is_dir() else set()
    if present - KNOWN_EVIDENCE:
        problems.append(f"unexpected evidence files {sorted(present - KNOWN_EVIDENCE)}")
    if sum((EVIDENCE / n).stat().st_size for n in present) > CEILINGS["tracked_bytes"]:
        problems.append("tracked evidence exceeds 16 MiB")
    for name, expected in permit["evidence"].items():
        if sha_file(EVIDENCE / name) != expected:
            problems.append(f"evidence {name} differs from the permit")
    if permit["code"] != {n: sha_file(D / n) for n in audit.CODE_FILES}:
        problems.append("code differs from the permit")
    if permit["libraries"] != reg["libraries"]:
        problems.append("permit libraries differ from the registration")

    manifest = load_json(EVIDENCE / "input-manifest.json")
    check_manifest(manifest, problems)
    stock = audit.Ledger(EVIDENCE, "stock", reg_sha)
    adm = audit.derive_admission(reg_sha, reg["libraries"], stock, manifest)
    if canonical_json(adm) != (EVIDENCE / "stock-score.json").read_bytes():
        problems.append("stock-score.json does not recompute from the receipts")
    for field, key in (("decision", "decision"), ("gate_open", "gate_open"), ("eligible_rows", "eligible_rows"),
                       ("qualifying_primary_families", "qualifying_primary_families"),
                       ("authorized_candidate_encodes", "authorized_candidate_encodes"), ("blockers", "blockers")):
        if permit[field] != adm[key]:
            problems.append(f"permit {field} differs from the recomputed value")
    calls = stock.calls()
    if permit["stage_a_ledger"] != calls or calls["encodes"] > CEILINGS["stage_a_encodes"] or calls["decoders"] > 84:
        problems.append("stage-A ledger differs from the permit or crosses a ceiling")
    if any(r["library_sha256"] not in (audit.LIBRARIES["M-clean"], audit.LIBRARIES["R-clean"], audit.LIBRARIES["A-stock"])
           for r in stock.results.values() if "library_sha256" in r):
        problems.append("stage A used a library other than M-clean, R-clean or A-stock")
    notes.append(f"stage A: decision {adm['decision']}, eligible {adm['eligible_rows']}, calls {calls}")

    cand_files = [EVIDENCE / n for n in ("candidate.jsonl", "candidate-attempts.jsonl")]
    if not adm["gate_open"]:
        if any(p.exists() for p in cand_files) or permit["authorized_candidate_encodes"] != 0:
            problems.append("a closed gate shows candidate evidence or authorized calls")
        notes.append("stop verified: zero S calls")
    elif any(p.exists() for p in cand_files):
        cand = audit.Ledger(EVIDENCE, "candidate", reg_sha)
        score = audit.derive_score(reg_sha, reg["libraries"], adm, stock, cand, manifest)
        if canonical_json(score) != (EVIDENCE / "candidate-score.json").read_bytes():
            problems.append("candidate-score.json does not recompute from the receipts")
        total = {k: calls[k] + cand.calls()[k] for k in calls}
        if total["encodes"] > CEILINGS["encodes"] or total["decoders"] > CEILINGS["decoders"] or \
                total["token_reads"] > CEILINGS["token_reads"] or cand.calls()["encodes"] > permit["authorized_candidate_encodes"]:
            problems.append(f"call ledger crosses a ceiling or the permit: {total}")
        if any(r["library_sha256"] not in [audit.LIBRARIES[n] for n in ARM_LIBS["candidate"]]
               for r in cand.results.values() if "library_sha256" in r):
            problems.append("stage B used an unregistered library")
        check_token_rows(score, problems)
        notes.append(f"stage B: decision {score['decision']}, calls {cand.calls()}")
    else:
        notes.append("gate open, candidate stage not yet run")

    sums = D / "SHA256SUMS"
    if sums.exists():
        listed = "".join(f"{sha_file(p)}  {p.relative_to(D).as_posix()}\n" for p in sorted(
            q for q in D.rglob("*") if q.is_file() and q != sums and "__pycache__" not in q.parts))
        if listed != sums.read_text():
            problems.append("SHA256SUMS does not match the directory")
    return finish(problems, notes)


def finish(problems, notes):
    for n in notes:
        print("ok  ", n)
    for p in problems:
        print("FAIL", p)
    print("VERIFIED" if not problems else f"REJECTED ({len(problems)} problems)")
    return 0 if not problems else 1


if __name__ == "__main__":
    sys.exit(main())
