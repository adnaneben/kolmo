import collections
# per-file kolmo -9: whole vs split-4 (dicts+content+fonts+objstm+xref); also xz
def load(p):
    d = collections.defaultdict(dict)
    for line in open(p):
        f = line.rstrip("\n").split("\t")
        d[f[0]][f[1]] = (int(f[2]), int(f[3]))
    return d
K = load("/private/tmp/claude-501/s/940141710752/scratchpad/k9.tsv")
X = load("/private/tmp/claude-501/s/940141710752/scratchpad/xz.tsv")
rows = []
for idx in sorted(K):
    k = K[idx]
    if "whole" not in k: continue
    split_parts = [k[v][1] for v in ("dicts", "content", "fonts", "objstm", "xref") if v in k]
    split = sum(split_parts)
    whole = k["whole"][1]
    rows.append((idx, k["whole"][0], whole, split, X[idx]["whole"][1]))
gain_all = sum(r[2] for r in rows) - sum(r[3] for r in rows)
print("files", len(rows), "whole total", sum(r[2] for r in rows), "split total", sum(r[3] for r in rows), "delta", gain_all)
small = [r for r in rows if r[1] < 500000]; big = [r for r in rows if r[1] >= 500000]
for name, grp in (("<500KB", small), (">=500KB", big)):
    w = sum(r[2] for r in grp); s = sum(r[3] for r in grp)
    print(name, "n=%d whole=%d split=%d split_vs_whole=%.2f%%" % (len(grp), w, s, 100.0 * (s - w) / w if w else 0))
best = sum(min(r[2], r[3]) for r in rows)
print("per-file min(whole,split) total", best, "vs whole %.2f%%" % (100.0 * (best - sum(r[2] for r in rows)) / sum(r[2] for r in rows)))
print("xz whole total", sum(r[4] for r in rows))
