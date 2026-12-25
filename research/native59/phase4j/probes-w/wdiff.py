# CLAUDE 2026-12-24 (lane W): new file, test only. Lane W's differential proof (lanes/W.md): frames of NEW must be
# byte-identical to REF's (bench/bin/p4j-sf) on the inputs of lane R4F's generator (probes-r4f/diffgen.py, IDX in
# [FIRST, LAST)) or of R4G-verify's generator (vgen.py from claude/p4j-r4g-verify, passed as VGEN=path; all its inputs),
# for every policy in POLICIES, at THREADS (default 1); NEW's frame is then decoded by NEW and must equal the input.
# One TSV row per input and policy on stdout (idx, policy, same, roundtrip, ref bytes, new bytes, description); a
# summary on stderr; exit 1 on any difference. Inputs are written to WDIFF_TMP and deleted after use.
#   python3 -I wdiff.py REF NEW FIRST LAST JOBS            (diffgen inputs)
#   VGEN=/path/vgen.py python3 -I wdiff.py REF NEW vgen - JOBS
import os, subprocess, sys, tempfile, filecmp, shutil
from concurrent.futures import ThreadPoolExecutor

REF, NEW, FIRST, LAST, JOBS = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4], int(sys.argv[5])
HERE = os.path.dirname(os.path.abspath(__file__))
TMP = os.environ.get("WDIFF_TMP", "/private/tmp/claude-501/s/022577916842/scratchpad/laneW/diff")
POLICIES = [int(p) for p in os.environ.get("POLICIES", "7 8 9 10 11").split()]
THREADS = os.environ.get("THREADS", "1")
VGEN = os.environ.get("VGEN", "")
os.makedirs(TMP, exist_ok=True)


def run(b, mode, i, o, p=None):
    env = dict(os.environ, KW_THREADS=THREADS)
    if p is not None:
        env["KW_POLICY"] = str(p)
    return subprocess.run(["nice", "-n", "10", b, mode, i, o], env=env).returncode


def gen(idx, out):
    if FIRST == "vgen":
        subprocess.run([sys.executable, "-I", VGEN, idx, out], check=True, capture_output=True)
        return "vgen " + idx
    return subprocess.run([sys.executable, "-I", os.path.join(HERE, "..", "probes-r4f", "diffgen.py"), str(idx), out],
                          capture_output=True, text=True, check=True).stdout.strip()


def one(idx):
    d = tempfile.mkdtemp(dir=TMP)
    inp = os.path.join(d, "in")
    desc = gen(idx, inp)
    rows = []
    for p in POLICIES:
        a, b, o = (os.path.join(d, s) for s in ("ref", "new", "out"))
        rr = run(REF, "c", inp, a, p); rn = run(NEW, "c", inp, b, p)
        same = rr == 0 and rn == 0 and filecmp.cmp(a, b, shallow=False)
        rt = rn == 0 and run(NEW, "d", b, o) == 0 and filecmp.cmp(o, inp, shallow=False)
        rows.append(f"{idx}\t{p}\t{int(same)}\t{int(rt)}\t{os.path.getsize(a) if rr == 0 else -1}\t"
                    f"{os.path.getsize(b) if rn == 0 else -1}\t{desc}")
        for f in (a, b, o):
            if os.path.exists(f):
                os.remove(f)
    shutil.rmtree(d)
    return rows


if FIRST == "vgen":
    names = [l.split()[0] for l in subprocess.run([sys.executable, "-I", VGEN, "list"], capture_output=True, text=True,
                                                   check=True).stdout.split("\n") if l.strip()]
else:
    names = list(range(int(FIRST), int(LAST)))
bad = total = 0
with ThreadPoolExecutor(JOBS) as ex:
    for rows in ex.map(one, names):
        for r in rows:
            print(r, flush=True)
            f = r.split("\t")
            total += 1
            if f[2] != "1" or f[3] != "1":
                bad += 1
print(f"wdiff: {total} cases, {total - bad} identical to REF and decoded exactly, {bad} different or failed",
      file=sys.stderr)
sys.exit(1 if bad else 0)
