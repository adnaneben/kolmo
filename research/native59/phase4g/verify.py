"""Verify the checked-in research package. Does not run codec workloads."""
import argparse
import csv
import hashlib
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[3]
D = Path(__file__).resolve().parent
BASE = "d9377d62c257d17ee9b3543ee85c5547af50005c"
# Head of #159. Added 2026-12-16 for finding D159-1: later stacked phases (4H, 4I, ...)
# change other research packages, so the package-only rule is applied to the 4G range
# itself, and work after it may only touch research/native59/. Phase 4G's own files stay
# bound to SHA256SUMS. Results in this package were verified before this change.
HEAD4G = "0d80020ebb3f464f3362a2a93b87edede04765db"


def require(ok, message):
    if not ok:
        raise ValueError(message)


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT).decode().splitlines()


def rows(file):
    with (D/file).open(newline="") as f:
        data = list(csv.DictReader(f, delimiter="\t" if file.endswith(".tsv") else ","))
    require(data and all(None not in r and None not in r.values() for r in data), file)
    return data


def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def check_h():
    panel = rows("h/panel.csv")
    index = {(r["case"], r["threads"], r["arm"]): r for r in panel}
    require(len(index) == len(panel), "duplicate H key")
    cases = {k[0] for k in index}
    threads = {k[1] for k in index}
    require(len(cases) == 8 and {"1", "2", "4", "10"} == threads, "H panel dimensions")
    for name in cases:
        for t in threads:
            group = {a:index[name, t, a] for a in
                     ("A", "A2", "H", "compact", "sparse", "no_mix", "main", "c18")}
            require(len({(r["raw_sha256"], r["capacity"]) for r in group.values()}) == 1, name)
            for a, r in group.items():
                if r["status"] == "decline":
                    require(a == "c18" and name in ("tiny","noise"), name)
                    continue
                require(r["status"] == "ok" and r["raw_sha256"] == r["decoded_sha256"]
                        and len(r["wire_sha256"]) == 64, (name,t,a))
                ref = {"A2":"A", "compact":"H", "sparse":"H"}.get(a,a)
                require(r["wire_sha256"] == index[name,"1",ref]["wire_sha256"], (name,t,a))
    t1 = [r for r in panel if r["threads"] == "1"]
    totals = [sum(int(r["bytes"]) for r in t1 if r["arm"] == a and r["status"] == "ok")
              for a in ("A","H","main","c18")]
    require(totals == [298902,299681,298102,268122], totals)
    paired = sum(int(index[c,"1","H"]["bytes"]) for c in cases
                 if index[c,"1","c18"]["status"] == "ok")
    require(paired == 266863, paired)
    print("H",len(panel),"arm rows,",totals,"T1 (bare accepts only)")


def check_pdf():
    totals = []
    for f in ("anchors","public"):
        data = rows("pdf/evidence/"+f+".csv")
        key = {(r["case"],r["policy"]):r for r in data}
        require(len(key) == len(data), f)
        cases = {c for c,p in key}
        require(len(cases) == (4 if f=="anchors" else 6), f)
        for c in cases:
            a, b = key[c,"stockUe"], key[c,"fit"]
            require(a["input_sha256"] == b["input_sha256"] and a["cap"] == b["cap"]
                    and int(b["bytes"]) <= int(a["bytes"]), c)
            if f == "public":
                require(a["output_sha256"] == b["output_sha256"], c)
            else:
                require(int(b["bytes"]) == {"page":708,"AB":401,"BA":402,"AC":482}[c], c)
                if c == "AC":
                    require(int(b["declared"]) > int(a["declared"]), "AC declaration")
        if f == "public":
            totals = [sum(int(key[c,p]["bytes"]) for c in cases) for p in ("stockU","stockUe","fit")]
            require(totals == [472949,286438,286438],totals)
    print("PDF public T1",totals)
    proof = {r["policy"]:r for r in rows("pdf/evidence/proof.csv") if r["case"] == "sync"}
    require(proof["proved"]["output_sha256"] == proof["reserve"]["output_sha256"] and
            int(proof["proved"]["bytes"]) == 437 and
            int(proof["stockUe"]["bytes"]) == int(proof["fit"]["bytes"]) == 16384, "PDF sync flush")


def check_other():
    require(sha(D/"k/evidence.txt") == "afaf577dff6165c62c98153aa71ee7ba901317d09df9e02eff68034ead6e4dc7",
            "K transcript")
    observed = rows("specialists/evidence/traced.csv")
    subset = [r for r in observed if r["T"] in ("1","2")]
    totals = [sum(int(r[k]) for r in subset) for k in ("baseline_trials","candidate_trials")]
    require(len(subset) == 42 and totals == [144,84], totals)
    controls = {r["case"]: r for r in subset if r["T"] == "1"}
    extended = rows("specialists/evidence/workers.csv")
    require(len(extended) == 8 and len(controls) == 21, "KCOL controls")
    for r in extended + rows("specialists/evidence/checked.csv"):
        require(all(r[k] == controls[r["case"]][k] for k in
                    ("level", "n", "limit", "input_sha256", "frame_or_error", "shared_frame_sha256")),
                r["case"])
    for r in observed + extended:
        if int(r["frame_or_error"]) > 0:
            require(r["input_sha256"] == r["decoded_sha256"] and len(r["shared_frame_sha256"])==64, r["case"])
    frames = rows("memory/frames.csv")
    require(len(frames)==3 and all(r["raw_sha256"] == r["restored_sha256"] for r in frames), "restore")
    races = [r for r in rows("memory/schedules.csv") if r["case"] == "race"]
    require(len(races) == 11, "schedule count")
    for r in races:
        n = int(r["packs"]) + int(r["reads"])
        require(int(r["grants_one_short"]) == n-1 and
                0 < int(r["tracked_peak_or_0"]) <= int(r["live_need"]) <= int(r["rounded"]), r)
    rust = rows("distribution/rust.tsv")
    wheel = rows("distribution/wheel.tsv")
    for table in (rust,wheel):
        require(len(table)==6 and {(r["case"],r["T"]) for r in table} ==
                {(c,t) for c in ("t1","t2") for t in ("1","4","10")}, "fixture coverage")
    require(all(r["archive_equal"] == r["same_cap_equal"] == "true"
                and (r["memory_minus_1_rc"],r["output_minus_1_rc"]) == ("-12","-7")
                for r in rust), "Rust")
    require(all(all(r[k]=="pass" for k in ("full","range","short_memory","short_output"))
                for r in wheel), "wheel")
    require(len(rows("distribution/crate-members.tsv"))==200, "crate")
    print("K transcript, column trials, allocation schedules and package controls verified")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--record", action="store_true", help="write digests of tracked files after checks")
    args = p.parse_args()
    git("merge-base","--is-ancestor",BASE,HEAD4G)
    git("merge-base","--is-ancestor",HEAD4G,"HEAD")
    prefix = D.relative_to(ROOT).as_posix() + "/"
    for path in git("diff","--name-only",BASE,HEAD4G,"--"):
        require(path.startswith(prefix), "unexpected tracked delta in the 4G range: "+path)
    for path in git("diff","--name-only",HEAD4G,"--"):
        require(path.startswith("research/native59/"),
                "unexpected tracked delta outside research/native59 after 4G: "+path)
    files = sorted(ROOT/x for x in git("ls-files","--",prefix) if x != prefix+"SHA256SUMS")
    for file in files:
        require(file.is_file() and not file.is_symlink(),str(file))
        if file.suffix == ".md":
            for link in re.findall(r"\]\(([^)\n]+)\)",file.read_text()):
                if link.startswith(("https://","#")):
                    continue
                dest = (file.parent / link.split("#")[0]).resolve()
                if args.record and dest == D/"SHA256SUMS":
                    continue
                require(ROOT in dest.parents and dest.exists(), (file,link))
    check_h()
    check_pdf()
    check_other()
    lines = "".join(sha(f)+"  "+str(f.relative_to(D))+"\n" for f in files)
    manifest = D/"SHA256SUMS"
    if args.record:
        manifest.write_text(lines)
    else:
        require(lines == manifest.read_text(),"digest or tracked file set differs")
    print(len(files),"tracked files checked")


if __name__ == "__main__":
    main()
