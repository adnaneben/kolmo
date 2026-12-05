import sys, collections
# restrict every tool's rows to the (file, variant) pairs that paq8px produced
paq = set()
for line in open("/private/tmp/claude-501/s/940141710752/scratchpad/paqs2.tsv"):
    f = line.split("\t"); paq.add((f[0], f[1]))
for path in ["paqs2.tsv", "k9.tsv", "xz.tsv"]:
    p = "/private/tmp/claude-501/s/940141710752/scratchpad/" + path
    i = collections.Counter(); o = collections.Counter()
    for line in open(p):
        f = line.rstrip("\n").split("\t")
        if (f[0], f[1]) in paq:
            i[f[1]] += int(f[2]); o[f[1]] += int(f[3])
    tot_o = sum(o.values())
    print(path, "total_out=%d" % tot_o)
    for v in sorted(o):
        print("   %-13s in=%9d out=%8d" % (v, i[v], o[v]))
