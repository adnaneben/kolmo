# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane LS): new file, not Codex code. Probe switches for lane LS's step-0 candidate measurements
# (plan/ROUND10.md lane LS: "same suffix array; timing switches only"), applied to a COPY of the base sort.c (claude/p4j-r9
# 895f715b), never to the worktree's sort.c. Every inserted line sits behind a macro whose default reproduces the base,
# so the copy built without LS_* switches has the base's machine code (build.sh checks it with otool -t).
#   LS_DW, LS_PWW   look-ahead of the INTEGER levels' sweeps (induce() at wide = 1, induce_name_ids()): the slot read
#                   ahead (H_DIST at the byte level) and the bucket write prefetch distance (H_PW). Default: H_DIST, H_PW.
#                   Candidate (c). The byte level keeps H_DIST / H_PW (candidate (a) sets those with -D as before).
#   LS_H1B=1        lane H's H1b (lanes/H.md "Tried and dropped"; sort.c H7): in the LAST induction of the byte level
#                   (emit), the column byte of a slot is written into the slot as -2-x wherever the sweeps already know
#                   it, so that the right-to-left emit sweep reads the text only where it induces: (1) the left-to-right
#                   sweep, after inducing p = q-1 from slot j (x = T[q-1], FLAG clear): rows check of q at j, then
#                   order[j] = -2-x; (2) the right-to-left sweep, inserting a small p whose predecessor is large (FLAG
#                   clear, p > 0; y = T[p-1] read by predflag()): rows check of p at its slot k, order[k] = -2-y. The
#                   emit sweeps (induce() and bf_emit_counted()) then take x = -2-v for v <= -2. Same insertions in the same
#                   order, same column and rows (vab checks it); the slots that become -2-x are never read as positions
#                   again (a seed slot written in (1) is filled again by the right-to-left sweep before it reads it, and
#                   its rows entry is rewritten there by (2), since a seed is small with a large predecessor).
#                   Candidate (b). Timing switch only in this lane: the step-1 form would be a new lb_* instantiation.
# usage: python3 -I lspatch.py BASE_SORT_C OUT_C
import sys
src = open(sys.argv[1]).read()

def sub1(t, a, b):
    if t.count(a) != 1:
        sys.exit("lspatch: not exactly one match: " + a[:80])
    return t.replace(a, b)

def within(t, start, end, pairs):
    i = t.index(start)
    j = t.index(end, i) + len(end)
    seg = t[i:j]
    for a, b in pairs:
        if seg.count(a) != 1:
            sys.exit("lspatch: not exactly one match in " + start[:40] + ": " + a[:80])
        seg = seg.replace(a, b)
    return t[:i] + seg + t[j:]

defs = """#ifndef LS_DW
#define LS_DW H_DIST   /* CLAUDE 2026-12-27 (lane LS): probe switch, integer levels' look-ahead (lspatch.py) */
#endif
#ifndef LS_PWW
#define LS_PWW H_PW    /* CLAUDE 2026-12-27 (lane LS): probe switch, integer levels' write prefetch (lspatch.py) */
#endif
#ifndef LS_H1B
#define LS_H1B 0       /* CLAUDE 2026-12-27 (lane LS): probe switch, lane H's H1b in the last byte-level induction */
#endif
"""
src = sub1(src, "#ifndef H_PW\n#define H_PW 32\n#endif\n", "#ifndef H_PW\n#define H_PW 32\n#endif\n" + defs)

# induce(): integer levels take LS_DW / LS_PWW; H1b in both sweeps of the emit instance
src = within(src, "INLINE void induce(Level *s,int32_t *order,const int wide,const int stage,const int emit,const int clean) {",
             "    PROBE(stage+1);\n}", [
    ("    const int n=s->n,D=H_DIST;\n", "    const int n=s->n,D=wide?LS_DW:H_DIST;\n"),
    ("        int p=v-1,x=symbol(s,p,wide);\n        prefetch_w(order,cur[x]+H_PW);\n        order[cur[x]++]=p|predflag(s,p,x,wide,0);\n",
     "        int p=v-1,x=symbol(s,p,wide);\n        prefetch_w(order,cur[x]+(wide?LS_PWW:H_PW));\n        order[cur[x]++]=p|predflag(s,p,x,wide,0);\n"
     "#if LS_H1B\n"
     "        if(emit && !wide) { if(divides(s->col,(uint32_t)v)) s->col->rows[(uint32_t)v/s->col->step]=j+1; order[j]=-2-x; }\n"
     "#endif\n"),
    ("            int q=v&~FLAG,x=symbol(s,clamp0(q-1),wide);\n            if((v&FLAG) && q>0) { prefetch_w(order,cur[x]-H_PW); order[--cur[x]]=(q-1)|predflag(s,q-1,x,wide,1); }\n",
     "#if LS_H1B\n"
     "            if(v<=-2) { cb[j]=(uint8_t)(-2-v); continue; }\n"
     "            int q=v&~FLAG,x=symbol(s,clamp0(q-1),wide);\n"
     "            if((v&FLAG) && q>0) { prefetch_w(order,cur[x]-H_PW); int k=--cur[x],w=(q-1)|predflag(s,q-1,x,wide,1);\n"
     "                if(!(w&FLAG)) { if(divides(col,(uint32_t)(q-1))) col->rows[(uint32_t)(q-1)/col->step]=k+1; w=-2-symbol(s,q-2,wide); }\n"
     "                order[k]=w; }\n"
     "#else\n"
     "            int q=v&~FLAG,x=symbol(s,clamp0(q-1),wide);\n"
     "            if((v&FLAG) && q>0) { prefetch_w(order,cur[x]-H_PW); order[--cur[x]]=(q-1)|predflag(s,q-1,x,wide,1); }\n"
     "#endif\n"),
    ("        int p=q-1,x=symbol(s,p,wide);\n        prefetch_w(order,cur[x]-H_PW);\n        order[--cur[x]]=p|predflag(s,p,x,wide,1);\n",
     "        int p=q-1,x=symbol(s,p,wide);\n        prefetch_w(order,cur[x]-(wide?LS_PWW:H_PW));\n        order[--cur[x]]=p|predflag(s,p,x,wide,1);\n"),
])
# bf_emit_counted(): the counted emit sweep with H1b
src = within(src, "static __attribute__((noinline)) void bf_emit_counted(Level *s,int32_t *order) {", "    col->counted=1;\n}", [
    ("            int q=v&~FLAG,x=s->bytes[clamp0(q-1)];\n            if((v&FLAG) && q>0) { prefetch_w(order,cur[x]-H_PW); order[--cur[x]]=(q-1)|predflag(s,q-1,x,0,1); }\n",
     "#if LS_H1B\n"
     "            int q,x;\n"
     "            if(v<=-2) { q=-1; x=-2-v; }   /* q = -1: no rows entry here (made when the slot was written), not the primary slot */\n"
     "            else {\n"
     "            q=v&~FLAG; x=s->bytes[clamp0(q-1)];\n"
     "            if((v&FLAG) && q>0) { prefetch_w(order,cur[x]-H_PW); int k=--cur[x],w=(q-1)|predflag(s,q-1,x,0,1);\n"
     "                if(!(w&FLAG)) { if(divides(col,(uint32_t)(q-1))) col->rows[(uint32_t)(q-1)/col->step]=k+1; w=-2-s->bytes[q-2]; }\n"
     "                order[k]=w; }\n"
     "            }\n"
     "#else\n"
     "            int q=v&~FLAG,x=s->bytes[clamp0(q-1)];\n"
     "            if((v&FLAG) && q>0) { prefetch_w(order,cur[x]-H_PW); order[--cur[x]]=(q-1)|predflag(s,q-1,x,0,1); }\n"
     "#endif\n"),
])
# induce_name_ids(): integer levels' look-ahead
src = within(src, "INLINE void induce_name_ids(Level *s,int32_t *order) {", "    PROBE(P_IND_S);\n", [
    ("    const int n=s->n,D=H_DIST;\n", "    const int n=s->n,D=LS_DW;\n"),
    ("        prefetch_w(order,k+H_PW);\n", "        prefetch_w(order,k+LS_PWW);\n"),
    ("        prefetch_w(order,k-H_PW);\n", "        prefetch_w(order,k-LS_PWW);\n"),
])
open(sys.argv[2], "w").write(src)
