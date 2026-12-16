"""Experimental factorial. Never pass alternative prices to i4_pick."""
# SPDX-License-Identifier: Apache-2.0
from lab import *

def diagnose(d,r,x,o):
    role=r['system']
    lib=load(d/(role+'-clean'))
    lib.i4_pick.argtypes=[P,N]
    pick=lib.i4_pick(x,len(x))
    o['gate']=chr(pick) if pick else 'pass'
    if r['t']!=1 or len(x)<3:return
    def alternative(label,policy,cause):
        obs,_=system(d,r,x,role,policy,True,True)
        o['alternatives'].append(dict(arm=label,cause=cause,
            **{k:obs[k] for k in ('size','wire','restored','blocks','readers','declared','calls')}))
    if pick:alternative('fixed',0,'cost of exiting the ordinary planner')
    for label in 'BEC':
        if ord(label)!=pick:
            alternative(label,ord(label),'foregone direct '+label+' and single-block framing')


def images(d):
    from d.edge import generate
    for recipe in ('pgm-at','pixels-large','ppm-colour','ppm-flat'):
        item,x,_=generate(recipe)
        for role in ('IM','NM'):
            r=cell(item,x,role,9,1)
            o,f=system(d,r,x,policy=0,private=True,scalar=True)
            print(encode(dict(plan=r,obs=o)),end='',flush=True)

if __name__=='__main__':
    assert __debug__
    images(Path(sys.argv[1]))
