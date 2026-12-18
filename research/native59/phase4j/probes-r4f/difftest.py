# CLAUDE 2026-12-18 (lane R4F): new file, test only. Proof (b) of lanes/R4F.md: the differential test. For every
# input of diffgen.py (IDX in [FIRST, LAST)) and every policy 7-11 it encodes with bench/bin/p4j-r3, bench/bin/p4j-r4
# and NEWBIN at one thread, compares NEWBIN's frame with p4j-r3's (and with p4j-r4's) byte for byte, and decodes
# NEWBIN's frame. One TSV row per input and policy on stdout; a summary on stderr. Inputs are deleted after use.
#   python3 -I difftest.py NEWBIN FIRST LAST JOBS > rows.tsv
import os, subprocess, sys, tempfile, filecmp
from concurrent.futures import ThreadPoolExecutor

NEW, FIRST, LAST, JOBS = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4])
BIN = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin/"
HERE = os.path.dirname(os.path.abspath(__file__))
TMP = os.environ.get("DIFF_TMP", "/private/tmp/claude-501/s/022577916842/scratchpad/r4f/diff")
# CLAUDE 2026-12-18 (lane R4G): POLICIES (default "7 8 9 10 11", as before) and DIFF_TMP may be set in the environment;
# lane R4G runs inputs 330-377 (32-64 MiB, diffgen.py size_big()) with POLICIES="8 9 10".
POLICIES = [int(p) for p in os.environ.get("POLICIES", "7 8 9 10 11").split()]
os.makedirs(TMP, exist_ok=True)


def enc(b, p, i, o):
    subprocess.run([b, "c", i, o], env=dict(os.environ, KW_POLICY=str(p), KW_THREADS="1"), check=True)


def parse(f):
    return subprocess.run([sys.executable, "-I", os.path.join(HERE, "kwparse.py"), f], capture_output=True,
                          text=True).stdout.strip()


def one(idx):
    d = tempfile.mkdtemp(dir=TMP); inp = os.path.join(d, "in")
    desc = subprocess.run([sys.executable, "-I", os.path.join(HERE, "diffgen.py"), str(idx), inp], capture_output=True,
                          text=True, check=True).stdout.strip()
    rows = []
    for p in POLICIES:  # CLAUDE 2026-12-18 (lane R4G): was range(7, 12)
        a3, a4, af, o = (os.path.join(d, s) for s in ("a3", "a4", "af", "o"))
        enc(BIN + "p4j-r3", p, inp, a3); enc(BIN + "p4j-r4", p, inp, a4); enc(NEW, p, inp, af)
        rt = subprocess.run([NEW, "d", af, o]).returncode == 0 and filecmp.cmp(o, inp, shallow=False)
        s3 = filecmp.cmp(a3, af, shallow=False); s4 = filecmp.cmp(a4, af, shallow=False)
        z3, z4, zf = (os.path.getsize(x) for x in (a3, a4, af))
        extra = "" if s3 else f"\tr3: {parse(a3)}\tnew: {parse(af)}"
        r4d = "" if os.path.getsize(a4) == z3 and filecmp.cmp(a3, a4, shallow=False) else f"\tr4: {parse(a4)}"
        rows.append(f"{desc}\tp{p}\tr3={z3}\tr4={z4}\tnew={zf}\tnew_vs_r3={'SAME' if s3 else 'DIFF'}\t"
                    f"new_vs_r4={'SAME' if s4 else 'DIFF'}\trt={'ok' if rt else 'FAIL'}{extra}{r4d}")
        for x in (a3, a4, af, o):
            if os.path.exists(x): os.remove(x)
    os.remove(inp); os.rmdir(d)
    return rows


tot = same3 = diff3 = diff4 = fail = 0
with ThreadPoolExecutor(JOBS) as ex:
    for rows in ex.map(one, range(FIRST, LAST)):
        for r in rows:
            print(r, flush=True)
            tot += 1; same3 += "new_vs_r3=SAME" in r; diff3 += "new_vs_r3=DIFF" in r
            diff4 += "new_vs_r4=DIFF" in r; fail += "rt=FAIL" in r
print(f"difftest: {tot} cases ({LAST - FIRST} inputs x policies {' '.join(map(str, POLICIES))}): new = p4j-r3 in {same3}, different in {diff3}; "
      f"new != p4j-r4 in {diff4}; round-trip failures {fail}", file=sys.stderr)
