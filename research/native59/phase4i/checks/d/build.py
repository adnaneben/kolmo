"""Temporary tracing and ablation overlays for clean pin inputs."""
# SPDX-License-Identifier: Apache-2.0
from pathlib import Path
import hashlib
import json
import shutil
import sys
HERE = Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parents[2]/'phase4h'))
from a.build import command, PINS, FLAGS

def sha(data):
    return hashlib.sha256(data).hexdigest()

def swap(path,before,after):
    old = path.read_text()
    assert old.count(before)==1,(path,before)
    path.write_text(old.replace(before,after))

def overlay(w,system):
    core=w/'src/core/compress.c'
    bl=w/'src/core/blocks.c'
    plan=w/'src/plan/planner.c'
    swap(plan,'if (textlike && !imghdr)',r'''fprintf(stderr,"window %zu %zu %zu %d %d %d %d %d\n",n,h,pr,strong,textlike,imghdr,logs,effort);
    if (textlike && !imghdr)''')
    swap(plan,'int64_t tn = word_encode(s, mm, o, mm + 64);',r'''int64_t tn = word_encode(s, mm, o, mm + 64);
            fprintf(stderr,"word %zu %lld\n",mm,(long long)tn);''')
    swap(plan,'if (a * 100 < (hi * 20 >= mm ? 85u : CZ_WORD_GAIN_PCT) * b) pl.t = T_WORD;',r'''if (a * 100 < (hi * 20 >= mm ? 85u : CZ_WORD_GAIN_PCT) * b) pl.t = T_WORD;
                fprintf(stderr,"probe %zu %zu %zu %u %d\n",a,b,hi,hi*20>=mm?85u:CZ_WORD_GAIN_PCT,pl.t==T_WORD);''')
    swap(bl,'const plan_t pl = J->plans[J->bplan[i]];',r'''plan_t pl = J->plans[J->bplan[i]];
        fprintf(stderr,"plan %u %d %d %d %d %d %d %d %llu\n",i,pl.t,(int)pl.a,(int)pl.b,(int)pl.c,J->img_on,J->default_level,J->level,(unsigned long long)(uintptr_t)pthread_self());
        if (getenv("D_PLAIN")) pl.t=T_NONE;''')
    swap(bl,'if (J->img_on && J->default_level)',r'''if (J->img_on && J->default_level && !getenv("D_NO_IMG"))''')
    swap(bl,'if (p1 > p0 + (64u << 10))',r'''fprintf(stderr,"overlap %u %u %u %llu %llu %llu\n",i,J->img_w,J->img_ch,(unsigned long long)(p1>p0?p1-p0:0),(unsigned long long)((p0-J->img_off)%J->img_w),(unsigned long long)(p0-s0));
            if (p1 > p0 + (64u << 10))''')
    swap(bl,'if (kz && kz < cur)',r'''fprintf(stderr,"kimg %u %zu %zu %d\n",i,kz,cur,alt!=NULL);
                if (kz && kz < cur)''')
    swap(bl,'if (c2 && c2 < cl) { memcpy(sl, alt, c2); cl = c2; codec = C_CMI;',r'''fprintf(stderr,"cmi %u %zu %zu\n",i,c2,cl);
                if (c2 && c2 < cl) { memcpy(sl, alt, c2); cl = c2; codec = C_CMI;''')
    swap(bl,'if (cl && (pl.b & 32) && !pl.a && (codec == R_LZMA || codec == C_CM))',r'''fprintf(stderr,"graph %u %zu %d %u\n",i,cl,kgc,pl.kgw);
            if (cl && (pl.b & 32) && !pl.a && (codec == R_LZMA || codec == C_CM))''')
    swap(bl,'size_t inlen = (tflag >= 3',r'''fprintf(stderr,"transform %u %d %d %zu\n",i,pl.t==T_WORD,tflag,meta);
        size_t inlen = (tflag >= 3''')
    if system=='M':
        swap(core,'int64_t r = rb ? sql_compress_frame','int64_t r = rb && !getenv("D_NO_SQL") ? sql_compress_frame')
        swap(core,'if (!t) goto done;                                            /* not a database',r'''fprintf(stderr,"layout %zu %zu\n",n,tn);
    if (!t) goto done;                                            /* not a database''')
        swap(core,'size_t zl = sql_probe(t, tn), zr = sql_probe(s, n);',r'''size_t zl = sql_probe(t, tn), zr = sql_probe(s, n);
        fprintf(stderr,"sqlprobe %zu %zu %u\n",zl,zr,(unsigned)KOLMO_SQL_PROBE);''')
        swap(core,'int64_t z = in ? compress_core(t, -1, tn, in, -1, ic, &rq) : -1;   /* the layout is not a database */',r'''int64_t z = in ? compress_core(t, -1, tn, in, -1, ic, &rq) : -1;
        fprintf(stderr,"sqltrial %zu %zu %lld %llu\n",best,ic,(long long)z,(unsigned long long)held);''')
    # Dispatch trace covers calls through the registry, including losing leaves.
    swap(w/'src/codecs/codec.c','return c && c->compress ? c->compress(x, level, in, n, out, cap) : 0;',r'''size_t result = c && c->compress ? c->compress(x, level, in, n, out, cap) : 0;
    fprintf(stderr,"call %d %d %zu %zu %zu\n",codec,level,n,cap,result);
    return result;''')
    with (w/'src/kolmo.c').open('a') as f:
        f.write('''
long d_rans(int enc,const unsigned char *p,size_t z,unsigned char *out,size_t n) {
    if (!p||!out||!z||!n) return -1;
    return enc ? (long)rans_compress_all(p,z,out,n) : (long)rans_decompress_all(p,z,out,n);
}
''')
    swap(w/'driver.c','} else if (codec == 18) {','''} else if (codec == 14) {
        extern long d_rans(int,const unsigned char*,size_t,unsigned char*,size_t);
        rc = d_rans(enc,in,len,out,cap);
    } else if (codec == 18) {''')

def build(stock,tmp,out):
    assert tmp.is_absolute() and not tmp.exists()
    tmp.mkdir()
    record={'sqlite_version':__import__('sqlite3').sqlite_version,'compiler':command('cc','--version').decode().splitlines()[0]}
    for system in ('M','R'):
        p=stock/system
        assert (p/'.commit').read_text().strip()==PINS[system]
        w=tmp/system
        shutil.copytree(p/'src',w/'src')
        shutil.copyfile(p/'driver.c',w/'driver.c')
        swap(w/'driver.c','p.threads = threads;','p.threads = threads; if (getenv("D_BLOCK")) p.block = (unsigned)atoi(getenv("D_BLOCK"));')
        opts=['-Wl,-dead_strip'] if sys.platform=='darwin' else ['-Wl,--gc-sections']
        lib=str(p/'build/libkolmo.a')
        commands=[]
        for name in ('clean','trace'):
            if name=='trace':
                overlay(w,system)
            cmd=['cc',*FLAGS,'-Isrc','driver.c',*(['src/kolmo.c'] if name=='trace' else []),
                 lib,'-o',name,*opts,'-lm','-lpthread']
            command(*cmd,cwd=w)
            commands.append([i.replace(str(stock),'$stock') for i in cmd])
        record[system]=dict(pin=PINS[system],commands=commands,sha={f:sha((w/f).read_bytes()) for f in ('clean','trace','driver.c','src/core/blocks.c','src/core/compress.c','src/plan/planner.c','src/codecs/codec.c','src/kolmo.c')},library=sha(Path(lib).read_bytes()))
    for name,flags in [('dri',['-O3']),('san',['-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all'])]:
        cmd=['cc','-std=c11','-Wall','-Wextra','-Werror',*flags,'dri.c','-o',str(tmp/name)]
        command(*cmd,cwd=HERE)
        record[name]=dict(command=cmd[:-1]+['$tmp/'+name],sha=sha((tmp/name).read_bytes()),source=sha((HERE/'dri.c').read_bytes()))
    (out/'builds.json').write_text(json.dumps(record,indent=2)+'\n')
if __name__=='__main__':
    assert __debug__
    build(*map(Path,sys.argv[1:]))
