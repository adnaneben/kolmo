"""Report the worst cell as well as the sums for each independent panel."""
import csv, sys, collections
panels=collections.defaultdict(list)
for r in csv.DictReader(open(sys.argv[1]),delimiter='\t'):
    panels[r['subset'],r['variant']].append(r)
assert sorted(map(len,panels.values())) in ([9,9,9,12,30],[9,9,12,30])
for panel,rows in panels.items():
    print(*panel, 'raw, C18, N4 capped, N4 frame',*[sum(int(r[k]) for r in rows) for k in ['bytes','c18','price','n4_frame']])
    for col in ['delta_p3','delta_c18']:
        vals=[int(r[col]) for r in rows]
        print(col,sum(vals), 'WLT',sum(v<0 for v in vals),sum(v>0 for v in vals),vals.count(0),
              'worst',max((int(r[col]),r['input']) for r in rows))
    if panel[0]=='model9':
        print('gzip9 bzip9 xz6',*[sum(int(r[k]) for r in rows) for k in ['gzip9','bzip9','xz6']])
