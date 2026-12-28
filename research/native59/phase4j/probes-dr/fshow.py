import re, sys, difflib
# show the normalised difference of one function between two `otool -tvj` listings
# (addresses, hex immediates and comments normalised; branch targets become offsets from the function start)
def funcs(p):
    d = {}; cur = None; start = 0
    for l in open(p).read().split('\n')[1:]:
        if l.endswith(':') and '\t' not in l:
            cur = l[:-1]; d[cur] = []; start = None; continue
        if cur is None or not l.strip():
            continue
        m = re.match(r'^([0-9a-f]+)\t[0-9a-f]+\t(.*)$', l)
        if not m:
            continue
        addr = int(m.group(1), 16)
        if start is None:
            start = addr
        ins = re.sub(r';.*$', '', m.group(2)).rstrip()
        # branch targets relative to the function start
        def rel(mm):
            v = int(mm.group(0), 16)
            return '+%d' % (v - start) if 0 <= v - start < 1 << 20 else 'X'
        ins = re.sub(r'0x[0-9a-f]+', rel, ins)
        d[cur].append(ins)
    return d
a = funcs(sys.argv[1]); b = funcs(sys.argv[2])
names = sys.argv[3:]
for k in names:
    x = a.get(k, []); y = b.get(k, [])
    print('==', k, len(x), len(y), 'identical' if x == y else 'DIFFER')
    if x != y and '-v' in sys.argv[0:1] + names:
        pass
    if x != y:
        n = 0
        for l in difflib.unified_diff(x, y, lineterm='', n=1):
            print(l); n += 1
            if n > 60:
                print('...'); break
