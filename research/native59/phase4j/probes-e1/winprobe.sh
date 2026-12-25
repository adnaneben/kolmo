#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane E1): new file, not Codex code. ROUND6.md lane E1 step 0, third item: for each INTEGER level of
# the sort, the length distribution of lane K's cursor-bounded windows (K1: left to right, a window [lo, hi) ends at
# lo + kwin(n) or at the lowest bucket cursor above lo; right to left mirrored) and the share of slots that would fall
# in windows of at least K_MINW = 16 Ki slots (the rest would be swept by thread 0 in K_MINW pieces, as pind_job()
# does at the byte level). Simulation only, on one thread: a scratch COPY of sort.c gets, at the top of both loops of
# induce(), a call that (for wide levels only) computes the next window whenever the sweep reaches the end of the
# current one, from the cursors as they are at that moment (the K1 rule), and counts its slots. The bucket cursors
# are monotone in the symbol (cur[x] lies in bucket x), so the lowest cursor above lo is found by binary search.
# Nothing in phase4j is edited; the suffix array is unchanged (the hook only reads).
#   sh probes-e1/winprobe.sh FILE...   (first 64 MiB of each; output: one line per integer level and sweep pair)
set -eu
here=$(cd "$(dirname "$0")/.." && pwd -P)
root=$(cd "$here/../../.." && pwd -P)
TMP=${TMP:-/private/tmp/claude-501/s/022577916842/scratchpad/e1/win}
mkdir -p "$TMP"
python3 -I - "$here/sort.c" "$TMP/sort_win.c" <<'EOF'
import sys
s = open(sys.argv[1]).read()
hook = """
/* CLAUDE 2026-12-24 (lane E1): winprobe hook (scratch copy only) */
typedef struct { long long n, par, seq, wins, short_wins; } WinStat;
WinStat e1_win[2][64]; int e1_nwin[2];
static int e1_first_above(const int32_t *cur,int alpha,int j) { /* smallest x with cur[x] > j, or alpha */
    int lo=0,hi=alpha; while(lo<hi) { int mid=lo+(hi-lo)/2; if(cur[mid]>j) hi=mid; else lo=mid+1; } return lo; }
static int e1_last_below(const int32_t *cur,int alpha,int j) { /* largest x with cur[x] < j, or -1 */
    int lo=-1,hi=alpha-1; while(lo<hi) { int mid=hi-(hi-lo)/2; if(cur[mid]<j) lo=mid; else hi=mid-1; } return lo; }
static int e1_kwin(int n) { int b=n/64; return b<(1<<16)?(1<<16):b>(1<<19)?(1<<19):b; }
"""
s = s.replace("/* Empty slots are -1. Induction reads a suffix only after its final", hook + "/* Empty slots are -1. Induction reads a suffix only after its final", 1)
# left-to-right loop of induce()
old_l = "    for(int j=0;j<n;j++) {\n        int a=j+D<n?j+D:n-1;"
assert s.count(old_l) == 1
new_l = """    WinStat *ws_=NULL; int whi_=0;
    if(wide) { int k_=stage==P_IND_L?0:1; ws_=&e1_win[k_][e1_nwin[k_]<63?e1_nwin[k_]++:63]; ws_->n=n; }
    for(int j=0;j<n;j++) {
        if(ws_ && j==whi_) {
            int x_=e1_first_above(cur,s->alphabet,j),h_=j+e1_kwin(n)<n?j+e1_kwin(n):n;
            if(x_<s->alphabet && cur[x_]<h_) h_=cur[x_];
            ws_->wins++;
            if(h_-j>=(1<<14)) { ws_->par+=h_-j; whi_=h_; }
            else { ws_->short_wins++; whi_=j+(1<<14)<n?j+(1<<14):n; ws_->seq+=whi_-j; }
        }
        int a=j+D<n?j+D:n-1;"""
s = s.replace(old_l, new_l, 1)
old_r = "    for(int j=n-1;j>=0;j--) {\n        int a=j-D>=0?j-D:0;"
assert s.count(old_r) == 1
new_r = """    int wlo_=n;
    for(int j=n-1;j>=0;j--) {
        if(ws_ && j==wlo_-1) {
            int x_=e1_last_below(cur,s->alphabet,j+1),l_=j+1-e1_kwin(n)>0?j+1-e1_kwin(n):0;
            if(x_>=0 && cur[x_]>l_) l_=cur[x_];
            ws_->wins++;
            if(j+1-l_>=(1<<14)) { ws_->par+=j+1-l_; wlo_=l_; }
            else { ws_->short_wins++; wlo_=j+1-(1<<14)>0?j+1-(1<<14):0; ws_->seq+=j+1-wlo_; }
        }
        int a=j-D>=0?j-D:0;"""
s = s.replace(old_r, new_r, 1)
open(sys.argv[2], "w").write(s)
EOF
cat > "$TMP/winmain.c" <<'EOF'
/* CLAUDE 2026-12-24 (lane E1): driver of winprobe.sh (scratch) */
#include "transform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { long long n, par, seq, wins, short_wins; } WinStat;
extern WinStat e1_win[2][64]; extern int e1_nwin[2];
int main(int argc,char **argv) {
    size_t cap=(size_t)64<<20;
    uint8_t *x=malloc(cap); int32_t *a=malloc(cap*4+64),*rows=malloc(64*4);
    for(int f=1;f<argc;f++) {
        FILE *fp=fopen(argv[f],"rb"); if(!fp) return 2;
        int n=(int)fread(x,1,cap,fp); fclose(fp);
        memset(e1_win,0,sizeof e1_win); e1_nwin[0]=e1_nwin[1]=0;
        if(b4_forward_col(x,a,n,(n+15)/16,rows,1)) return 3;
        const char *b=strrchr(argv[f],'/'); b=b?b+1:argv[f];
        long long tp=0,ts=0,tpk=0,tsk=0;
        for(int k=0;k<2;k++) for(int i=0;i<e1_nwin[k];i++) {
            WinStat *w=&e1_win[k][i];
            printf("%-30s %s n=%9lld windows %8lld short %8lld slots in windows >= 16Ki %5.1f%%\n",b,k?"final":"first",
                   w->n,w->wins,w->short_wins,100.0*w->par/(double)(w->par+w->seq));
            tp+=w->par; ts+=w->seq; if(w->n>=(1<<18)) { tpk+=w->par; tsk+=w->seq; }
        }
        printf("%-30s ALL integer levels: %.1f%% of slots in windows >= 16Ki; levels >= K_MIN: %.1f%%\n",b,
               100.0*tp/(double)(tp+ts>0?tp+ts:1),100.0*tpk/(double)(tpk+tsk>0?tpk+tsk:1));
        fflush(stdout);
    }
    return 0;
}
EOF
cc -O2 -std=c11 -I"$here" -I"$root/src" "$TMP/winmain.c" "$TMP/sort_win.c" "$root/src/algo/par.c" -lpthread -o "$TMP/winprobe"
"$TMP/winprobe" "$@"
