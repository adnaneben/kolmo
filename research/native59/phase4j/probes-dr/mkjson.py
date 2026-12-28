# CLAUDE 2026-12-25 (lane DR): codec definitions for bench.py: NAME-{runs,lite,mix,fast,strong,auto} for each binary
#   mkjson.py OUT.json NAME=BINARY ...
import json, sys
B = '/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin/'
d = {}
for a in sys.argv[2:]:
    name, binary = a.split('=')
    for pol, pr in ((7, 'runs'), (8, 'lite'), (9, 'mix'), (10, 'fast'), (11, 'strong'), (12, 'auto')):
        d['%s-%s' % (name, pr)] = ['KW_POLICY=%d %s%s c {i} {o}' % (pol, B, binary), '%s%s d {i} {o}' % (B, binary)]
json.dump(d, open(sys.argv[1], 'w'), indent=2)
print(len(d), 'codecs')
