# CLAUDE 2026-12-24 (lane V): new file, test only. Same frames as p4j-sf on lane R4F's differential inputs
# (probes-r4f/diffgen.py, IDX 0-399; 330-399 are R4G's 32-64 MiB inputs) and on lane R4G-verify's 32-64 MiB inputs
# (vgen.py from claude/p4j-r4g-verify, extracted to VGEN): for every input, every policy in POLICIES (default 7-12)
# and every thread count in THREADS (default "1 4"), NEWBIN's frame must equal REFBIN's byte for byte, and NEWBIN must
# decode it to the input. One TSV row per input, policy and thread count on stdout; a summary on stderr; exit 1 on any
# difference. Inputs are deleted after use.
#   python3 -I diff_sf.py REFBIN NEWBIN JOBS diff FIRST LAST
#   python3 -I diff_sf.py REFBIN NEWBIN JOBS vgen VGEN_PY NAME...
import os, subprocess, sys, tempfile, filecmp, shutil
from concurrent.futures import ThreadPoolExecutor

REF, NEW, JOBS, MODE = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
HERE = os.path.dirname(os.path.abspath(__file__))
TMP = os.environ.get("DIFF_TMP", "/private/tmp/claude-501/s/022577916842/scratchpad/vdiff")
POLICIES = [int(p) for p in os.environ.get("POLICIES", "7 8 9 10 11 12").split()]
THREADS = [int(t) for t in os.environ.get("THREADS", "1 4").split()]
os.makedirs(TMP, exist_ok=True)


def enc(b, p, t, i, o):
    subprocess.run(["nice", "-n", "10", b, "c", i, o], env=dict(os.environ, KW_POLICY=str(p), KW_THREADS=str(t)),
                   check=True)


def one(job):
    d = tempfile.mkdtemp(dir=TMP); inp = os.path.join(d, "in")
    if MODE == "diff":
        desc = subprocess.run([sys.executable, "-I", os.path.join(HERE, "..", "probes-r4f", "diffgen.py"), str(job),
                               inp], capture_output=True, text=True, check=True).stdout.strip()
    else:
        subprocess.run([sys.executable, "-I", sys.argv[5], job, inp], check=True, capture_output=True)
        desc = job
    rows = []
    n = os.path.getsize(inp)
    for p in POLICIES:
        for t in THREADS:
            a, b, o = (os.path.join(d, s) for s in ("a", "b", "o"))
            enc(REF, p, t, inp, a); enc(NEW, p, t, inp, b)
            same = filecmp.cmp(a, b, shallow=False)
            rt = subprocess.run([NEW, "d", b, o], env=dict(os.environ, KW_THREADS=str(t))).returncode == 0 \
                and filecmp.cmp(o, inp, shallow=False)
            rows.append(f"{job}\t{n}\t{p}\t{t}\t{'same' if same else 'DIFFERENT'}\t{'ok' if rt else 'DECODE WRONG'}"
                        f"\t{os.path.getsize(b)}\t{desc}")
            for f in (a, b, o):
                if os.path.exists(f): os.remove(f)
    shutil.rmtree(d)
    return rows


jobs = list(range(int(sys.argv[5]), int(sys.argv[6]))) if MODE == "diff" else sys.argv[6:]
bad = 0; total = 0
with ThreadPoolExecutor(JOBS) as ex:
    for rows in ex.map(one, jobs):
        for r in rows:
            total += 1
            if "\tsame\tok\t" not in r: bad += 1
            print(r, flush=True)
print(f"diff_sf {MODE}: {total} cases, {bad} different or wrong", file=sys.stderr)
sys.exit(1 if bad else 0)
