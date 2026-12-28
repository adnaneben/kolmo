import re, sys
# backward-branch targets (loop heads) of one function in an `otool -tvj` listing: offset from the function start and
# the absolute address mod 64
p, fn = sys.argv[1], sys.argv[2]
cur = None; ins = []
for l in open(p).read().split('\n'):
    if l.endswith(':') and '\t' not in l:
        if cur == fn: break
        cur = l[:-1]; continue
    if cur != fn: continue
    m = re.match(r'^([0-9a-f]+)\t[0-9a-f]+\t(\S+)\s*(.*)$', l)
    if m: ins.append((int(m.group(1), 16), m.group(2), m.group(3)))
start = ins[0][0]
heads = {}
for a, op, arg in ins:
    if op.startswith('b') and op not in ('bl', 'blr', 'br'):
        t = re.findall(r'0x([0-9a-f]+)', arg)
        if t:
            t = int(t[-1], 16)
            if start <= t <= a: heads[t] = max(heads.get(t, 0), a - t)
print(fn, 'start %#x mod64 %d, %d instructions' % (start, start % 64, len(ins)))
for t in sorted(heads, key=lambda t: -heads[t])[:12]:
    print('  head +%d (mod64 %d) span %d bytes' % (t - start, t % 64, heads[t]))
