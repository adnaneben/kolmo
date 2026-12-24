#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane D1): probe only. Writes inverse_prof.c = ../inverse.c with prof_d1.h timers around the
# inverse's build passes (histogram()/links() or hist_c()/fill_c()), the start-table prefix, the one-thread walk
# (mask_walk(): the walk itself, the ranking, the n-byte copy into the dead links, the placement copy) and the chains.
# The code between the timers is unchanged. Usage: python3 mkprof.py SRC_INVERSE_C OUT_C
import sys
src = open(sys.argv[1]).read()
def rep(old, new, count=1):
    global src
    n = src.count(old)
    if n != count:
        sys.exit(f"pattern found {n} times, expected {count}: {old[:70]!r}")
    src = src.replace(old, new)
rep('#include "transform.h"\n', '#include "transform.h"\n#include "prof_d1.h"\nstatic uint64_t D1T3;\n')
# mask_walk(): walk, ranking, save copy, placement
rep("    for(int i=0;i<z.nsub;i++) W.len[i]=UINT32_MAX;\n    if(good) {\n",
    "    for(int i=0;i<z.nsub;i++) W.len[i]=UINT32_MAX;\n    uint64_t T0=d1_now();\n    if(good) {\n")
rep("    /* rank the pieces from piece 0 (position n) along their ends: one path through every ruler to position 0 */\n",
    "    uint64_t T1=d1_now(); d1_ns[D1_WALKRUN]+=T1-T0;\n"
    "    /* rank the pieces from piece 0 (position n) along their ends: one path through every ruler to position 0 */\n")
rep("        uint8_t *scr=(uint8_t *)j->map; /* the links are dead now; they hold at least n bytes */\n        memcpy(scr,W.out,W.n);\n",
    "        uint64_t T2=d1_now(); d1_ns[D1_RANK]+=T2-T1;\n"
    "        uint8_t *scr=(uint8_t *)j->map; /* the links are dead now; they hold at least n bytes */\n        memcpy(scr,W.out,W.n);\n"
    "        D1T3=d1_now(); d1_ns[D1_SAVE]+=D1T3-T2;\n")
rep("    free(mem);\n    return good;\n}\n/* CLAUDE 2026-12-18 (lane M) M2: the walk, after",
    "    if(good) d1_ns[D1_PLACE]+=d1_now()-D1T3;\n    free(mem);\n    return good;\n}\n/* CLAUDE 2026-12-18 (lane M) M2: the walk, after")
# chains
rep("    kolmo_par_for(threads,j->tasks,walk,j);\n",
    "    uint64_t TC=d1_now();\n    kolmo_par_for(threads,j->tasks,walk,j);\n    d1_ns[D1_CHAINS]+=d1_now()-TC;\n")
# compact build passes
rep("        kolmo_par_for(threads,j.ptiles,hist_c,&j);\n",
    "        uint64_t B0=d1_now();\n        kolmo_par_for(threads,j.ptiles,hist_c,&j);\n        uint64_t B1=d1_now(); d1_ns[D1_HIST]+=B1-B0;\n")
rep("        kolmo_par_for(threads,j.ptiles,fill_c,&j);\n",
    "        uint64_t B2=d1_now(); d1_ns[D1_PREFIX]+=B2-B1;\n        kolmo_par_for(threads,j.ptiles,fill_c,&j);\n"
    "        d1_ns[D1_LINKS]+=d1_now()-B2;\n        fprintf(stderr,\"D1MODE n %d mode 3\\n\",n);\n")
# narrow / mode 1 / wide build passes
rep("    kolmo_par_for(threads,threads,histogram,&j);",
    "    uint64_t B0=d1_now();\n    kolmo_par_for(threads,threads,histogram,&j);\n    uint64_t B1=d1_now(); d1_ns[D1_HIST]+=B1-B0;")
rep("    kolmo_par_for(threads,threads,links,&j);",
    "    uint64_t B2=d1_now(); d1_ns[D1_PREFIX]+=B2-B1;\n    kolmo_par_for(threads,threads,links,&j);\n"
    "    uint64_t B3=d1_now(); d1_ns[D1_LINKS]+=B3-B2;")
rep("then -1 if any j.bad[] */\n    return run_walk(&j,threads);\n}\n",
    "then -1 if any j.bad[] */\n    d1_ns[D1_PREFIX]+=d1_now()-B3;\n"
    "    fprintf(stderr,\"D1MODE n %d mode %d\\n\",n,j.wide?2:n>MOD?1:0);\n"
    "    return run_walk(&j,threads);\n}\n")
# whole call, with a per-call line
rep("int b4_inverse(const uint8_t *src,uint8_t *out,int32_t *a,int n,int step,const int32_t *rows,int threads) {\n",
    "static int b4_inverse_body(const uint8_t *src,uint8_t *out,int32_t *a,int n,int step,const int32_t *rows,int threads);\n"
    "int b4_inverse(const uint8_t *src,uint8_t *out,int32_t *a,int n,int step,const int32_t *rows,int threads) {\n"
    "    uint64_t before[D1_N];\n    for(int s=0;s<D1_N;s++) before[s]=d1_ns[s];\n"
    "    uint64_t t=d1_now();\n    int r=b4_inverse_body(src,out,a,n,step,rows,threads);\n"
    "    d1_ns[D1_TOTAL]+=d1_now()-t;\n"
    "    fprintf(stderr,\"D1INV n %d threads %d\",n,threads);\n"
    "    for(int s=1;s<D1_N;s++) fprintf(stderr,\" %s %llu\",d1_name[s],(unsigned long long)(d1_ns[s]-before[s]));\n"
    "    fprintf(stderr,\"\\n\");\n    return r;\n}\n"
    "static int b4_inverse_body(const uint8_t *src,uint8_t *out,int32_t *a,int n,int step,const int32_t *rows,int threads) {\n")
# CLAUDE 2026-12-24 (lane D1): b4_inverse_links(): its start pass (plain) or chk pass (compact) is charged to "prefix"
if "int b4_inverse_links(" in src:
    rep("    uint32_t p=(uint32_t)rows[0];\n    if(n>INV_COMPACT_MIN) {\n#if INV_KBITS==16\n",
        "    uint32_t p=(uint32_t)rows[0];\n    uint64_t L0=d1_now();\n    if(n>INV_COMPACT_MIN) {\n#if INV_KBITS==16\n")
    rep("            for(int c=0;c<256;c++) h[c]+=first[c];\n        }\n        return run_walk(&j,threads);",
        "            for(int c=0;c<256;c++) h[c]+=first[c];\n        }\n        d1_ns[D1_PREFIX]+=d1_now()-L0;\n"
        "        fprintf(stderr,\"D1MODE n %d mode 3\\n\",n);\n        return run_walk(&j,threads);")
    rep("    map[p]=map[0];\n    return run_walk(&j,threads);\n}\n",
        "    map[p]=map[0];\n    d1_ns[D1_PREFIX]+=d1_now()-L0;\n"
        "    fprintf(stderr,\"D1MODE n %d mode %d\\n\",n,n>MOD?1:0);\n    return run_walk(&j,threads);\n}\n")
open(sys.argv[2], "w").write("/* GENERATED by probes-d1/mkprof.py from inverse.c (lane D1 probe only) */\n" + src)
