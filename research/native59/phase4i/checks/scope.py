"""Expand planning counts, no benchmarks or schedule. No input names or actual holdout data."""
# SPDX-License-Identifier: Apache-2.0
from itertools import product
from pathlib import Path
from collections import Counter
import json, sys
root=Path(__file__).resolve().parent
spec=json.loads((root/'matrix.json').read_text())
categories=('prose','SQL','structured','database','image','JPEG-embedded','PDF',
            'audio-video','scientific','tensor-columnar','code','mixed','negative')
roles = {0:'raw noise',5:'historical BSC',7:'prose',12:'numeric',14:'entropy leaf',
         15:'plane leaf',16:'FASTQ',17:'image CM',18:'sorting',19:'PCM',20:'Y4M',
         21:'plane leaf',23:'zero runs leaf',24:'strong LZ',25:'parallel CM',26:'structured lines',
         27:'Huffman leaf',28:'fast LZ',29:'historical KLZH',31:'KIMG',32:'KLZH2',
         52:'JPEG restart',53:'DB and WAL',54:'TrueType',56:'MPEG audio',57:'Parquet Arrow',58:'SRB'}
variants=('word','multilingual','JSON','log','shuffle','x86','arm64','table4','image16','columns13',
          'PDF15','embeddedDCT','embeddedLZW','KBZ2','KPackBits-read','segment-merge','nested58-18',
          'nested20','nested57','KReflate','FastQ-quality','tensor-L2','QLFC-off','rANS','seek','stream')
def evidence_requests():
    for pin,tag in product(('M','R','R0'),[*roles,*variants]):
        if pin!='M' and (tag in (52,53,54,56,57,58) or tag in
            ('PDF15','embeddedDCT','embeddedLZW','KBZ2','KPackBits-read',
             'segment-merge','nested58-18','nested57','KReflate','tensor-L2')):
            yield pin,tag,'unsupported','M-only service'
        elif tag in (5,29,'KPackBits-read','nested58-18'):
            for outcome in ['recover','refuse-incompatible']:
                yield pin,tag,outcome,'reader check'
        else:
            for outcome in ['selected','decline-or-lose','threshold-bypass','fallback']:
                yield pin,tag,outcome,roles.get(tag,str(tag))

def cells(population,levels,paths,caps,hosts):
    # anonymous count, never use these keys to identify actual independent data
    for family,level,path,cap,host in product(range(population),levels,paths,caps,hosts):
        for stock,t,phase in product(('M','R'),spec['threads'],spec['independent']['phases']):
            yield family,level,path,cap,host,stock,t,phase

def campaign(n,levels,paths=1,caps=1,hosts=1):
    cells=n*levels*paths*caps*hosts*2*3*3
    count=21*cells
    ceiling=27*cells
    return dict(family_slots=n,levels=levels,paths=paths,caps=caps,hosts=hosts,
                phase_cells=cells,arm_invocations=count,with_replacements=ceiling,
                row_space_GiB_at_2KiB=round(count*2048/(1<<30),3),
                assumption_serial_hours_at_1s_each=round(count/3600,2))

def summary():
    req=list(evidence_requests())
    assert len(set(req))==len(req)
    small=list(cells(1,[9],['buffer'],[1024],['M5']))
    assert len(set(small))==18 and campaign(1,1)['arm_invocations']==378
    return dict(status='unsigned hypothetical only',category=dict(enumerate(categories,1)),
        requests=Counter(r[2] for r in req),unsupported_are_not_scores=True,
        primary_dev=dict(ordinary=39*10*3*3,rebuild_with_no_effect_controls_M=39*10*3),
        development_transfer_max=dict(ordinary=26*10*3*3,M_rebuild=26*10*3),
        size_grid=13*4*10*3,profiles={
        'two_per_category_ordinary_9_one_host':campaign(26,1),
        'two_per_category_ordinary_all_one_host':campaign(26,10),
        'three_per_category_one_per_bucket_four_hosts':campaign(39*4,10,1,1,4),
        'precision_example_78_families_four_hosts':campaign(78,10,1,1,4),
        'precision_example_78_families_extended':campaign(78,10,5,4,4)},
        assumption='Each size recut is a condition. Never an independent observation. No jobs requested.')
if __name__=='__main__':
    if '--requests' in sys.argv:
        for pin,tag,outcome,test in evidence_requests():
            print(json.dumps(dict(system=pin,target=tag,desired=outcome,control=test),sort_keys=True))
    else:
        print(json.dumps(summary(),indent=2,sort_keys=True))
