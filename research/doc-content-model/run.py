# usage: python3 -I run.py TOOL DIR SUFFIX OUT.tsv [KOLMO_BINARY]
# TOOL: k9 | kU | xz | paq   (one thread each, one process at a time, nice 15)
import os, sys, subprocess, glob
tool, d, suf, out = sys.argv[1:5]
K = sys.argv[5] if len(sys.argv) > 5 else "build/kolmo"
tmp = out + ".tmp"
rows = []
only = os.environ.get("ONLY")
for f in sorted(glob.glob(os.path.join(d, "*." + suf))):
    name = os.path.basename(f)[: -len(suf) - 1]
    if only and name not in only.split(","): continue
    n = os.path.getsize(f)
    if tool in ("k9", "kU"):
        p = subprocess.run(["nice", "-n", "15", K, "-9" if tool == "k9" else "-U", "-T1", "-c", f], stdout=subprocess.PIPE, check=True); c = len(p.stdout)
    elif tool == "xz":
        p = subprocess.run(["nice", "-n", "15", "/opt/homebrew/bin/xz", "-9e", "-T1", "-c", f], stdout=subprocess.PIPE, check=True); c = len(p.stdout)
    else:
        if os.path.exists(tmp): os.remove(tmp)
        subprocess.run(["nice", "-n", "15", "/opt/homebrew/bin/paq8px", "-8", f, tmp], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        c = os.path.getsize(tmp); os.remove(tmp)
    rows.append((name, n, c))
with open(out, "w") as fo:
    for r in rows: fo.write("%s\t%d\t%d\n" % r)
print(tool, suf, len(rows), sum(r[1] for r in rows), sum(r[2] for r in rows))
