"""Targeted E witness. Apply checked 32 KiB substitutions only to scratch copies."""
import argparse
import importlib.util
import json
from pathlib import Path
import tempfile

import check


def substitute(src, edits):
    text = (check.HERE / src).read_text()
    for before, after in edits:
        assert text.count(before) == 1, (src, before)
        text = text.replace(before, after)
    return text


def collect(root, tmp):
    # Keep the earlier 8 KiB experiment immutable. All three inputs have 4 jobs
    # here. A request for 10 is therefore admitted as 4. Use a distinct mode byte.
    data = check.generated()
    cases = {k: data[k] for k in ("echo", "ties", "drift")}
    assert all(3*32768 < len(d) <= 4*32768 for d in cases.values())
    driver = substitute("driver.c", [
        ("BLOCK = 8192, MAX_N = 16 * BLOCK", "BLOCK = 32768, MAX_N = 4 * BLOCK"),
        ("split && count >= THREADS", "split && count == 4"),
        ("(n ? t : 0)*(STACK", "(t < count ? t : count)*(STACK"),
        ("if (n > BLOCK) exercise(argv[i],n,0);", "assert(n > 3*BLOCK);"),
        ("exercise(argv[i],n,1);", "exercise(argv[i],n,2);"),
    ])
    harness = substitute("check.py", [
        ("B = 8192\nMAX = 16*B", "B = 32768\nMAX = 4*B"),
        ("ROOT = HERE.parents[3]", "ROOT = HERE"),
        ("for variant in ([0, 1] if n > B else [1]):", "for variant in (2,):"),
        ("len(blocks) >= 10", "len(blocks) == 4"),
    ])
    overlay = tmp / "overlay"
    overlay.mkdir()
    (overlay / "check.py").write_text(harness)
    (overlay / "driver.c").write_text(driver)
    (overlay / "trace.h").write_bytes((check.HERE / "trace.h").read_bytes())
    spec = importlib.util.spec_from_file_location("coarse32", overlay / "check.py")
    exp = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(exp)
    exp.generated = lambda: cases
    result = exp.collect("e", "opt", root, tmp)
    result["parents"] = {f: check.digest((check.HERE / f).read_bytes()) for f in (
        "coarse.py", "check.py", "driver.c")}
    base = json.loads((check.HERE / "evidence" / "e-opt.json").read_text())
    for k, v in result["rows"].items():
        assert v["src"] == base["rows"][k]["src"]
        assert len(v["blocks"]) == 4
    return result


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--root", type=Path, default=check.ROOT)
    p.add_argument("--record", type=Path)
    opt = p.parse_args()
    with tempfile.TemporaryDirectory(prefix="f4jq-") as path:
        result = collect(opt.root.resolve(), Path(path).resolve())
    if opt.record:
        with opt.record.open("x") as f:
            json.dump(result, f, sort_keys=True, separators=(",",":"))
            f.write("\n")
    else:
        ref = json.loads((check.HERE / "evidence" / "e-coarse.json").read_text())
        assert result["parents"] == ref["parents"]
        assert result["manifest"]["sources"] == ref["manifest"]["sources"]
        for k, v in ref["rows"].items():
            for field in ("src","wire","restored"):
                assert result["rows"][k][field] == v[field]
    print("F4JP e 32 KiB PASS", {k:v["z"] for k,v in result["rows"].items()})


if __name__ == "__main__":
    main()
