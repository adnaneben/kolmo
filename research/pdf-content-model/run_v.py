import os, sys, subprocess, json
# usage: run_v.py TOOL OUT.tsv VARIANTS(comma) [file-index-list]
BASE = "/private/tmp/claude-501/s/940141710752/scratchpad/inf2"
KOLMO = "/Users/adnanbenali/Projects/kolmo/.claude/worktrees/agent-a6a236ec167f4ca7f/build/kolmo"
PAQTMP = "/private/tmp/claude-501/s/940141710752/scratchpad/paq.tmp"
tool, out, variants = sys.argv[1], sys.argv[2], sys.argv[3].split(",")
only = set(sys.argv[4].split(",")) if len(sys.argv) > 4 else None
summary = json.load(open(os.path.join(BASE, "summary.json")))
for s in summary:
    d = s["dir"]; idx = os.path.basename(d)
    if only is not None and idx not in only: continue
    for v in variants:
        f = os.path.join(d, v + ".bin")
        if not os.path.exists(f): continue
        n = os.path.getsize(f)
        if n == 0: continue
        if tool == "kolmo9":
            p = subprocess.run(["nice", "-n", "15", KOLMO, "-9", "-T1", "-c", f], stdout=subprocess.PIPE, check=True)
            c = len(p.stdout)
        elif tool == "xz":
            p = subprocess.run(["nice", "-n", "15", "xz", "-9e", "-T1", "-c", f], stdout=subprocess.PIPE, check=True)
            c = len(p.stdout)
        elif tool == "paq8px":
            subprocess.run(["nice", "-n", "15", "paq8px", "-8", f, PAQTMP], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
            c = os.path.getsize(PAQTMP)
        with open(out, "a") as fo:
            fo.write("%s\t%s\t%d\t%d\n" % (idx, v, n, c))
print("done", tool)
