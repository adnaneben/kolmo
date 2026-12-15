"""Reconstruct the integration from pinned Git objects. Read-only unless --record."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
MAIN = "8e2d15029a09eebb9060f473a774c944774304c8"
BASE = "d9377d62c257d17ee9b3543ee85c5547af50005c"
# PR -> original tip, #151 commit (if applicable), landed commit, focal file.
ROUTES = {
    138: ("0c7e0ffa", None, "1efd7097", "kolmo.h"),
    129: ("87cc6c71", None, "798b6ade", "codecs/kjpg.c"),
    134: ("5422f956", "3b59f105", "204f6d2f", "transforms/font.c"),
    128: ("5aac2ab3", "a630646c", "48ae28eb", "algo/srb.c"),
    131: ("0cc09e9b", "ad271289", "5085a760", "codecs/kcol.c"),
    133: ("f16c3e00", "b9087f53", "b934f6c1", "plan/meta.c"),
    132: ("45466937", "d1b3b5fd", "bc1c9290", "algo/kreflate.c"),
    125: ("92c2f890", "d1b3b5fd", "bc1c9290", "algo/pdfflate.c"),
}


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT)


def oid(ref):
    return git("rev-parse", "--verify", ref + "^{commit}").decode().strip()


def delta(a, b, *paths):
    return git("diff", "--no-ext-diff", "--no-textconv", "--no-renames",
               "--name-only", a, b, "--", *paths).decode().splitlines()


def blobs(ref):
    return {line.split("\t")[1]: line.split("\t")[0].split()[2]
            for line in git("ls-tree", "-r", ref, "src", "tests", "bindings/python/native/src",
                            "bindings/rust/native/src").decode().splitlines()}


def digest(ref, path):
    return hashlib.sha256(git("show", ref + ":" + path)).hexdigest()


def ledger(ref):
    rows = {}
    for line in git("show", ref + ":benchmark/ledger/sizes.tsv").decode().splitlines():
        if not line or line.startswith("#"):
            continue
        kind, name, setting, size, sha = line.split("\t")
        key = " ".join((kind, name, setting))
        if key in rows:
            raise ValueError(key)
        rows[key] = [int(size), sha]
    return rows


def credits(stock):
    """Record earliest visible additions under current paths, including directory splits."""
    files = {p for p in stock if p.startswith(("src/algo/", "src/codecs/", "src/transforms/"))}
    history = git("log", "--format=%x1e%H%x1f%an%x1f%(trailers:key=Co-Authored-By,valueonly,separator=%x2c)%x1f%s",
                  "--name-only", "--full-history", "--diff-merges=first-parent",
                  "--diff-filter=A", "--no-renames", "--topo-order",
                  MAIN, "--", "src/algo", "src/codecs", "src/transforms").decode()
    out = {}
    for addition in history.split("\x1e")[1:]:
        header, *paths = addition.split("\n")
        commit, author, coauthors, title = header.split("\x1f", 3)
        coauthors = [s.split("<")[0].strip() for s in coauthors.split(",") if s.strip()]
        for path in sorted(files.intersection(paths)):
            out[path] = dict(added=commit, author=author, coauthors=coauthors,
                             title=title, main_blob=stock[path])
    if files != out.keys():
        raise ValueError(sorted(files-out.keys()))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--record", action="store_true")
    args = ap.parse_args()
    pins = [MAIN, "78866c3d", "f8e1b614", "06e1cefe", BASE]
    for a, b in zip(pins, pins[1:]):
        git("merge-base", "--is-ancestor", a, b)
    result = {"chain": [oid(c) for c in pins],
              "preserved": [oid(c) for c in ("189f6373", "26f05d49")],
              "main_to_research_source_delta": delta(MAIN, BASE, "src"),
              "routes": {}, "snapshots": {}}
    stock = blobs(MAIN)
    old, new = ledger("1e779916"), ledger(MAIN)
    result["ledger_comparison"] = {
        "base": oid("1e779916"), "before":len(old), "after":len(new),
        "added": len(new.keys()-old.keys()), "removed":sorted(old.keys()-new.keys()),
        "changed": {k:[old[k],new[k]] for k in old.keys() & new.keys() if old[k] != new[k]}}
    result["file_history"] = credits(stock)
    for number, (old, integrated, landed, name) in ROUTES.items():
        git("merge-base", "--is-ancestor", landed, MAIN)
        original = blobs(old)
        current = blobs(landed)
        parent = git("merge-base", old, landed+"^").decode().strip()
        changed = delta(parent, old, "src", "tests")
        row = dict(original=oid(old), fork=parent, landed=oid(landed), focal="src/"+name,
                   original_paths=len(changed),
                   unchanged_in_landing=[p for p in changed if original.get(p) == current.get(p)],
                   changed_in_landing=[p for p in changed if original.get(p) != current.get(p)],
                   changed_after_landing=delta(landed, MAIN, "src/"+name),
                   focal_blobs=[b["src/"+name] for b in (original, current, stock)])
        if integrated:
            # #149 adds independent Make targets. Require identical blob deltas
            # elsewhere and identical Makefile edits with line offsets removed.
            def patch(commit):
                raw = git("diff-tree", "-r", "--no-renames", "--no-commit-id",
                          "--raw", "--no-abbrev", commit+"^", commit, "--", ":(exclude)Makefile")
                make = git("diff", "--no-ext-diff", "--no-textconv", "-U0",
                           commit+"^", commit, "--", "Makefile")
                return raw + b"\n".join(line for line in make.splitlines()
                                        if line.startswith((b"+", b"-")))
            if patch(integrated) != patch(landed):
                raise ValueError("rebase changed route delta: " + str(number))
            row.update(integration=oid(integrated),
                       normalized_delta_sha256=hashlib.sha256(patch(landed)).hexdigest())
        result["routes"][str(number)] = row
    result["integration_tree_exceptions"] = delta("d1b3b5fd", "bc1c9290")
    if (result["integration_tree_exceptions"] != delta("1e779916", "ea9aeaf7")
            or delta("ea9aeaf7", "bc1c9290", "tests/independence", "docs/independence")):
        raise ValueError("unexpected #151 rebase differences")
    for ref in (MAIN, BASE):
        tree = blobs(ref)
        core = {p:v for p,v in tree.items() if p.startswith("src/")}
        entry = {"core_count":len(core), "mirrors":{}, "ledger":digest(ref,"benchmark/ledger/sizes.tsv")}
        for lang in ("python", "rust"):
            prefix = "bindings/" + lang + "/native/"
            mirror = {p[len(prefix):]:v for p,v in tree.items() if p.startswith(prefix+"src/")}
            if not mirror or any(core.get(p) != v for p,v in mirror.items()):
                raise ValueError("mirrored file mismatch in "+lang)
            entry["mirrors"][lang] = {"count":len(mirror), "excluded":sorted(core.keys()-mirror.keys())}
        result["snapshots"][ref] = entry
    out = HERE/"lineage.json"
    data = json.dumps(result, indent=2, sort_keys=True)+"\n"
    if args.record:
        out.write_text(data)
    elif out.read_text() != data:
        raise ValueError("lineage evidence differs")
    print("Verified 8 PR paths, 5 #151 deltas, 2 mirror pairs and branch ancestry")


if __name__ == "__main__":
    main()
