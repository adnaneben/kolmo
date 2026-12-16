"""Deterministic lock and receipt writer for K4I8-PAIR-v1.

Writes BUILD.json (expected build identities and the verification procedure) and then REGISTRATION.json
(canonical JSON: sorted keys, UTF-8, LF, separators "," and ":"). It generates no data, loads no library
and calls no codec. REGISTRATION.json carries no hash of itself or of its containing commit. Those two
values are posted on the coordination issue outside the file.

Run through the guard wrapper from the repository root:
  guarded.py python3 -B research/native59/phase4i8pairs/lock.py
"""
# SPDX-License-Identifier: Apache-2.0
import subprocess
import sys

import audit
import recipes
from audit import D, NATIVE, canonical_json, load_json, sha_file

ROOT = D.parents[2]
PARENT = "67dffbbe302cc1e40e5935a46e4195150a1736f3"
PINS = {"H0_audited_draft_161": PARENT, "draft_160": "65e0ca3e4dc2e60940df617b201f1fa4629c13d2",
        "M_main_locked_stock": "8e2d15029a09eebb9060f473a774c944774304c8",
        "R_release_candidate": "ab747ee3a732ebac64b02edee31eacd9cd9f2f2a",
        "R0_history_only": "a2e430fed2fbc6dc357a78651cadf0e1fed611f2",
        "merge_base_M_R": "a1d39559686a9ec17c8614b9154a64d7b5b98672"}
TREES = {"M_src": "57a5f5d5dac61f07be8fe4ca1d374130b9afa855", "R_src": "8b0c4c922e4860d9b7d840104f9247f7157b1f93"}
FLAGS = "-O3 -mcpu=native -ffp-contract=off"
COMPILER_NEEDLES = ("Apple clang version 21.0.0 (clang-2100.4.1.1)", "arm64-apple-darwin27.2.0")


def git(*args):
    return subprocess.check_output(["git", "-C", str(ROOT), *args], text=True).strip()


def inherited_entries():
    """Every `code` entry of S0/LOCK.json and E0/ADMISSION.json, recomputed from the files."""
    out = {}
    for folder, record in (("phase4i8store", "LOCK.json"), ("phase4i8eligibility", "ADMISSION.json")):
        for rel, expected in load_json(NATIVE / folder / record)["code"].items():
            path = (NATIVE / folder / rel).resolve()
            assert path.is_file() and sha_file(path) == expected, f"{folder}/{record} code entry {rel}"
            out[f"{folder}/{record}::{path.relative_to(NATIVE.resolve()).as_posix()}"] = expected
    return out


def check_inherited():
    for rel, expected in audit.INHERITED_FILES.items():
        assert sha_file(NATIVE / rel) == expected, f"inherited asset {rel} differs from the brief"
    e0 = load_json(NATIVE / "phase4i8eligibility/evidence/builds.json")
    s0 = load_json(NATIVE / "phase4i8store/evidence/builds.json")
    assert e0["libraries"] == audit.LIBRARIES, "E0 build record differs from the brief's library IDs"
    assert s0["baseline"] == {k: audit.LIBRARIES[k + "-clean"] for k in "MR"}
    assert s0["overlay"]["clean"]["sha"] == audit.LIBRARIES["S-clean"] and s0["overlay"]["trace"]["sha"] == audit.LIBRARIES["S-trace"]
    assert e0["main_archive"] == audit.INHERITED_BINARIES["M/build/libkolmo.a"]
    assert s0["archives"]["R"] == audit.INHERITED_BINARIES["R/build/libkolmo.a"]
    assert s0["archives"]["M"] == audit.INHERITED_BINARIES["M/build/libkolmo.a"]
    assert all(needle in e0["compiler"] for needle in COMPILER_NEEDLES) and FLAGS in e0["observer"]["command"]
    assert e0["pins"] == {"M": PINS["M_main_locked_stock"], "R": PINS["R_release_candidate"]}
    return e0, s0


def write_build(e0, s0):
    build = {
        "study": audit.STUDY, "status": "expected identities only. No library has been built or loaded by this commit.",
        "library_root": "a/lib",
        "library_root_note": "relative to the scratch directory X. The E0 build step writes all five libraries to $X/a/lib.",
        "libraries": audit.LIBRARIES,
        "stage_a_loads": ["M-clean", "R-clean", "A-stock"], "stage_b_loads": ["M-clean", "R-clean", "S-clean", "S-trace"],
        "archives": {"M": audit.INHERITED_BINARIES["M/build/libkolmo.a"], "R": audit.INHERITED_BINARIES["R/build/libkolmo.a"]},
        "pins": e0["pins"], "src_trees": TREES, "compiler": e0["compiler"], "flags": FLAGS,
        "link_commands": {"S-clean": s0["overlay"]["clean"]["command"], "S-trace": s0["overlay"]["trace"]["command"],
                          "A-stock": e0["observer"]["command"]},
        "recovery_commands_only_if_a_verified_artifact_is_missing": [
            "guarded_python $N/phase4h/a/build.py $X/stock library M",
            "guarded_python $N/phase4h/a/build.py $X/stock library R",
            "guarded_python $N/phase4i8store/build.py $X/s/lib $X/stock",
            "guarded_python $N/phase4i8eligibility/build_probe.py $X/a/lib $X/stock/M $X/s/lib"],
        "build_limits": "at most two stock library build stages, one S0 build, one E0 build, each once, before data",
        "verification_procedure": [
            "1. Every library is an exact regular non-symlink file under $X/a/lib. Its SHA-256 equals libraries[name] here and the brief's identity receipts.",
            "2. The stock exports match .commit and every Git blob of src, Makefile and experimental.mk (hash 'blob <length>' NUL bytes).",
            "3. The archives' SHA-256 equal archives[M] and archives[R]. The archive with prefix c05d9ee0 is ineligible.",
            "4. A mismatch, missing source, irreproducible hash or unavailable guard blocks exposure: keep the failed receipt, close as blocked, report. No current build, relock, alternative binary or weaker identity check.",
            "5. run.py rehashes each library immediately before loading it and logs the loaded arm's digest with every receipt.",
            "6. The compiler on record is the 'compiler' string above with the flags above. Python is /opt/homebrew/bin/python3 with assertions on and bytecode writes off. CPU only. The GPU is disabled on each library load."]}
    (D / "BUILD.json").write_bytes(canonical_json(build))


def registration(e0):
    files = {name: sha_file(D / name) for name in audit.CODE_FILES if name != "BUILD.json"}
    files["BUILD.json"] = sha_file(D / "BUILD.json")
    plan = (D / "PLAN.md").read_text(encoding="utf-8")
    assert audit.BRIEF_SHA256 in plan and audit.DESIGN_SHA256 in plan
    assert not git("status", "--porcelain", "--", "research/native59/phase4i8pairs/PLAN.md",
                   "research/native59/phase4i8pairs/recipes.py"), "plan and generator must be committed unmodified"
    subprocess.check_call(["git", "-C", str(ROOT), "merge-base", "--is-ancestor", PARENT, "HEAD"])
    assert git("rev-parse", f"{PINS['M_main_locked_stock']}:src") == TREES["M_src"]
    assert git("rev-parse", f"{PINS['R_release_candidate']}:src") == TREES["R_src"]
    rows = []
    for spec in recipes.ROWS:
        rows.append({**spec, "bytes": audit.ROW_N, "labels": recipes.FAMILY_LABELS[spec["family"]],
                     "counted_roles": "only P_T and H_T count; controls and J never count"})
    return {
        "study": audit.STUDY, "kind": "preregistration", "status": "registered before any generated word, byte, fixture hash or codec call",
        "plan_note": "PLAN.md is an equivalent written from the specification embedded in the owner's brief. It is not a copy of the design file.",
        "brief_sha256": audit.BRIEF_SHA256, "design_sha256": audit.DESIGN_SHA256,
        "parent_commit": PARENT, "plan_and_generator_commit": git("log", "-1", "--format=%H", "--", "research/native59/phase4i8pairs/PLAN.md", "research/native59/phase4i8pairs/recipes.py"),
        "pins": PINS, "src_trees": TREES,
        "files": files,
        "inherited_files": audit.INHERITED_FILES, "inherited_binaries": audit.INHERITED_BINARIES,
        "inherited_code_entries": inherited_entries(),
        "toolchain": {"compiler": e0["compiler"], "flags": FLAGS, "python_executable": "/opt/homebrew/bin/python3",
                      "python_observed_at_lock": sys.version, "assertions": "on", "bytecode_writes": "off",
                      "device": "CPU only, GPU disabled on each library load", "arch": "arm64-apple-darwin27.2.0"},
        "libraries": audit.LIBRARIES, "library_root": "a/lib",
        "rows": rows, "family_seeds": recipes.FAMILY_SEEDS, "stream_prefix": recipes.PREFIX.decode("ascii"),
        "settings": {"encode": "i4_encode(source, n, out, 2*n+4096, level, team, 1073741824, 0, 0)", "n": audit.ROW_N,
                     "output_cap": audit.OUTPUT_CAP, "memory": audit.MEMORY, "floor_memory": audit.FLOOR_MEMORY,
                     "floor_error": audit.ERR_MEMORY,
                     "stage_a": {"per_row": [list(x) for x in audit.STOCK_SCHEDULE], "team": 1, "readers": list(audit.STOCK_READERS),
                                 "floor_refusals_on": "P_T only, level 8, T1, memory 1 GiB minus one byte, arms M-clean R-clean A-stock"},
                     "stage_b": {"arms": list(audit.CAND_ARMS), "level": 8, "teams": list(audit.TEAMS),
                                 "readers": list(audit.CAND_READERS), "negative_checks": list(audit.NEG_CHECKS),
                                 "negative_decoder_team": 1},
                     "cell_key": "registration digest|stage|row|arm|level|team|memory|sub, sub in enc, read/<reader>, neg/<reader>/<check>, token",
                     "journal": "append-only attempt then result rows, flush and fsync, no timestamps, no retry",
                     "i4_direct": "never called", "gpu": "kolmo_set_gpu(0) on every library load"},
        "predictions": {
            "P": "raw 18 then STORE on both rows. If admitted, P_T paid and P_C declines. Only P_T counts.",
            "H": "18 then STORE on the high-entropy background. H_T paid if reached, H_C declines. Stock capture of H_T is a credible rival. Only H_T counts.",
            "J": "J_T stock-coded or bypassed, otherwise a capped decline. J_C STORE then decline. Neither counts.",
            "treatment_vs_control": "on P_T or H_T, conditional on raw eligibility, selection and a larger saving than the control",
            "sensitivity_P_illustrative_kB": [3.52, 6.03]},
        "thresholds": {"payment_percent_of_stock": 98, "material_coverage_min": 0.5, "material_credit_min_bytes": 985,
                       "control_count_below_fraction_of_treatment": 0.10, "p_treatment_exposed_bytes": 6144,
                       "h_treatment_target_range": [6016, 6048], "j_low_long_match_fraction": 0.02,
                       "ambition_reduction": 0.10, "allowance_min": 16, "size_window": [4096, 65535],
                       "predicted_n_49152": audit.resource_arithmetic(audit.ROW_N)},
        "budgets": {**audit.CEILINGS, "stage_a_decoders": 84, "stage_a_floor_refusals": 3,
                    "stage_b_encodes": "6 per admitted row (3 S-clean teams then 3 S-trace teams)",
                    "stage_b_decoders_max": "9 per stage-B encode plus 36 per selected row",
                    "frame_size_and_declaration_queries": "one of each per ordinary positive frame, at most 78 of each, metadata reads outside the call ledger",
                    "builds": "at most two stock build stages, one S0 build, one E0 build, once each",
                    "generation_passes": 1},
        "guard": {"wrapper": "research/native59/phase4i8store/guarded.py", "guard": "research/native59/phase4cdef/guard.py",
                  "slot": "/private/tmp/kolmo4i-7729329661/dev.slot", "qos": "background",
                  "taskpolicy": "/usr/sbin/taskpolicy present, /usr/bin/taskpolicy absent on the review host (per the brief)",
                  "rules": "every experimental invocation runs through the wrapper, one command at a time. Occupied, unavailable, ambiguous or interrupted means stop host work and preserve started attempts. Never create, clear, replace or bypass a guard or slot, and never inspect the protected queue."},
        "stop_rules": [
            "identity, authority or ownership uncertainty before exposure", "a moved main or RC stock: retain M and R, name the successor, mark it untested",
            "an invalid realization: retain it, never redraw", "P_T or H_T ineligible, any blocker, parity failure or missing essential check: zero S calls",
            "a ceiling that would be crossed", "an unmatched attempt, lost bytes, invalid digest, inconsistent journal or unexplained gap: inconclusive, never replay",
            "a guard, integrity, bounds, reader or determinism failure in stage B halts native work, retains evidence, marks the rest unrun"],
        "decision_rules": {"classes": ["activation_shortfall", "blocked_or_inconclusive", "rejected", "size_pass_only", "positive_diagnostic_for_owner_review"],
                           "payment": "P_T and H_T select codec 24 and each satisfies 100Z <= 98 B_p8 against both pins, positive sum of savings against each pin over all admitted rows, zero tested growth, all safety and parity checks",
                           "level_order": "no component of the M-based inversion pair increases against either pin's stock triple",
                           "positive": "payment and safety screen, both primary pairs observed, P and H control counts below 10% of treatment, strictly positive paired effects against both pins, both material treatment witnesses",
                           "adoption": "never automatic. 4I.5 and Phase 5 stay closed in every outcome"},
        "token_inspection": "tokens.py, written from klzma.c at M lines 823-903 and the state functions, per selected S-clean T1 body",
        "tracked_evidence_cap_bytes": audit.CEILINGS["tracked_bytes"],
        "interval_formula": {"lower": "max_p(M9 - b_p)", "upper": "min(52 + min(slot, n - m), min_p(M7 + a_p), min_p floor(98 B_p8 / 100))",
                             "a_p": "max(0, B_p8 - B_p7)", "b_p": "max(0, B_p9 - B_p8)", "m": "(n + 101) // 50"},
    }


def main():
    if not __debug__:
        raise RuntimeError("assertions required")
    e0, s0 = check_inherited()
    write_build(e0, s0)
    reg = registration(e0)
    (D / "REGISTRATION.json").write_bytes(canonical_json(reg))
    print("PLAN.md        ", sha_file(D / "PLAN.md"))
    print("recipes.py     ", sha_file(D / "recipes.py"))
    print("BUILD.json     ", sha_file(D / "BUILD.json"))
    print("REGISTRATION   ", sha_file(D / "REGISTRATION.json"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
