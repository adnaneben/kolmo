"""Exposed op-6 diagnostics only. Original generated P5/P6, six paired groups."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i4bc/a/panel.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
KINDS = ('screen','ripple','noise','bands','contour','speckle')
CASES = {f'{kind}-{c}': (kind,c) for kind in KINDS for c in (1,3)}
MULTI = {'bands-1','speckle-3'}
BASE = ('M','R','R0')
OVER = ('Z14','A1','A2')
FORCED = OVER + ('S1','S2')
MODE = dict(Z14=14,A1=1,A2=2,S1=1,S2=2)

def shape(key):
    kind,c=CASES[key]
    j=KINDS.index(kind)
    # Files on opposite sides of KIMG's whole-file threshold have the same
    # geometry. Header length changes only legal PNM comment padding.
    w,h = (389,336) if c==1 else (223,195)
    if j<2:
        w,h = (331,289) if c==1 else (181,159)
    head=(31+j*7+c) if j<2 else 131072+(-1,0,1,41)[j-2]-c*w*h
    return dict(key=key,group=kind,c=c,w=w,h=h,head=head,n=w*h*c+head,
                seed=0x4B430000 + j*4096 + c,phase=11*j+5*c)

def generate(key):
    info=shape(key)
    w,h,c,k,phase=[info[f] for f in ('w','h','c','group','phase')]
    state=info['seed']
    def rnd():
        nonlocal state
        state=(1664525*state+1013904223)&0xffffffff
        return state>>24
    hdr=f'P{5 if c==1 else 6}\n#'.encode()
    end=f'\n{w} {h}\n255\n'.encode()
    image=bytearray(hdr+b'k'*(info['head']-len(hdr)-len(end))+end)
    assert len(image)==info['head']
    for y in range(h):
        for x in range(w):
            u=x+phase
            v=(y+phase//2)
            if k=='screen':   # ordered dither in a ramp, cyclic skew every row
                q=(((u%w)*162)//w + 48*v//h + (((u+v*5)^v)&7))
            elif k=='ripple': # folded quadratic phase about an offset center
                d=(u-w//3)**2+(v-h//3)**2
                q=2*abs(127-(d//23)%255)
            elif k=='noise':
                image.extend(rnd() for _ in range(c))
                continue
            elif k=='bands':  # piecewise variance + sensor rows
                q=68+v//3+u//13+(rnd()*(5 if (v+u//5)%53<31 else 43)//256)
            elif k=='contour':
                q=23*(((u+v*3)//29+(u//17)^((v+u//22)//23))%9)
            else:             # shared component impulses, phase-modulated
                a=rnd()
                q=60+(u*v//131)%90+(0 if a<148 else (a-160)//2)
            image.append(q&255)
            if c==3:
                jitter=(rnd()>>6) if k in ('bands','speckle') else 0
                image.extend(((q-8+u//19+jitter)&255,(q+7-v//14-jitter)&255))
    assert len(image)==info['n']
    return bytes(image)

def conditions(key):
    for role in BASE+OVER:
        for level in (range(7,11) if role in ('M','R') else range(8,11)):
            for team in ((1,4,10) if key in MULTI and level==8 and role in ('M',*OVER) else (1,)):
                yield role,level,team
