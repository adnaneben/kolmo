import sys, collections
# agg.py tsv [tsv...]  -> per-variant input bytes and output bytes summed over all files
vs = ["whole", "dicts", "content", "content_text", "content_ops", "fonts", "fonts_eexec", "fonts_t1", "objstm", "xref"]
for path in sys.argv[1:]:
    inn = collections.Counter(); out = collections.Counter()
    for line in open(path):
        idx, v, n, c = line.rstrip("\n").split("\t")
        inn[v] += int(n); out[v] += int(c)
    print(path)
    for v in vs:
        if inn[v]:
            print("  %-14s in=%10d out=%9d" % (v, inn[v], out[v]))
