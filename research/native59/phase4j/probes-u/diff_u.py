# CLAUDE 2026-12-24 (lane U): new file, test only. Lane U's same-frames proof on the generated sets of round 4
# (plan/ROUND5.md section 3, "Lesson of round 4"): for every input of probes-r4f/diffgen.py (IDX in [FIRST, LAST))
# or of R4G-verify's vgen.py (names), every policy in $POLICIES (default 7-12): encode with REF and NEW at $ETHREADS
# (default "1"), compare the frames byte for byte, then decode NEW's frame with NEW at every count in $DTHREADS
# (default "1 4") and with REF at one thread; every output must equal the input. One TSV row per input, policy and
# encode thread count on stdout; a summary line on stderr. Inputs and frames are deleted after use.
#   python3 -I diff_u.py REF NEW r4f FIRST LAST JOBS > rows.tsv
#   python3 -I diff_u.py REF NEW r4g VGEN_PY JOBS > rows.tsv        (VGEN_PY: a copy of verify-r4g/vgen.py)
import os, subprocess, sys, tempfile, filecmp, shutil
from concurrent.futures import ThreadPoolExecutor

REF, NEW, KIND = sys.argv[1], sys.argv[2], sys.argv[3]
HERE = os.path.dirname(os.path.abspath(__file__))
TMP = os.environ.get("DIFF_TMP", "/private/tmp/claude-501/s/022577916842/scratchpad/u/diff")
POL = [int(p) for p in os.environ.get("POLICIES", "7 8 9 10 11 12").split()]
ETH = [int(t) for t in os.environ.get("ETHREADS", "1").split()]
DTH = [int(t) for t in os.environ.get("DTHREADS", "1 4").split()]
os.makedirs(TMP, exist_ok=True)


def run(b, mode, i, o, p, t):
    subprocess.run(["nice", "-n", "10", b, mode, i, o], env=dict(os.environ, KW_POLICY=str(p), KW_THREADS=str(t)),
                   check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def gen(item, inp):
    if KIND == "r4f":
        return subprocess.run([sys.executable, "-I", os.path.join(HERE, "..", "probes-r4f", "diffgen.py"), str(item), inp],
                              capture_output=True, text=True, check=True).stdout.strip()
    subprocess.run([sys.executable, "-I", VGEN, item, inp], check=True, capture_output=True)
    return item


def one(item):
    d = tempfile.mkdtemp(dir=TMP)
    inp = os.path.join(d, "in")
    rows = []
    try:
        desc = gen(item, inp)
        n = os.path.getsize(inp)
        for p in POL:
            for et in ETH:
                fr, fn, o = os.path.join(d, "r.kw"), os.path.join(d, "n.kw"), os.path.join(d, "o")
                run(REF, "c", inp, fr, p, et)
                run(NEW, "c", inp, fn, p, et)
                same = filecmp.cmp(fr, fn, shallow=False)
                dec = []
                for dt in DTH:
                    run(NEW, "d", fn, o, p, dt)
                    dec.append(filecmp.cmp(o, inp, shallow=False))
                run(REF, "d", fn, o, p, 1)
                dec.append(filecmp.cmp(o, inp, shallow=False))
                rows.append(f"{item}\t{p}\t{et}\t{n}\t{os.path.getsize(fn)}\t{'same' if same else 'DIFFERENT'}\t"
                            f"{'exact' if all(dec) else 'WRONG'}\t{desc}")
    except subprocess.CalledProcessError as e:
        rows.append(f"{item}\t-\t-\t-\t-\tERROR\tERROR\t{e}")
    finally:
        shutil.rmtree(d, ignore_errors=True)
    return rows


if KIND == "r4f":
    items = list(range(int(sys.argv[4]), int(sys.argv[5])))
    jobs = int(sys.argv[6])
else:
    VGEN = sys.argv[4]
    items = subprocess.run([sys.executable, "-I", VGEN, "list"], capture_output=True, text=True,
                           check=True).stdout.split()
    items = [x for x in items if not x.isdigit()]
    jobs = int(sys.argv[5])
bad = total = 0
with ThreadPoolExecutor(jobs) as ex:
    for rows in ex.map(one, items):
        for r in rows:
            print(r, flush=True)
            total += 1
            bad += "\tsame\texact\t" not in r
print(f"diff_u {KIND}: {total} cases, {bad} not (same frame and exact decodes)", file=sys.stderr)
sys.exit(1 if bad else 0)
