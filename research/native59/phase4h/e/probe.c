/* Test bridge only. Fetch the actual pruned path and its objective. */
#include "e.c"

size_t work_bytes(void) { return sizeof(Work); }

int h4e_probe(const byte *p, u32 n, int pilot, u32 *result) {
    if (n==0 || n>16) return 0;
    Work *w=calloc(1,sizeof *w);
    if (!w) return 0;
    Model m;
    fixed(&m.op, OP);
    fixed(&m.dist, DIST);
    fixed(&m.lit, LIT);
    m.mode=0;
    find(w,p,0,n);
    u32 count=parse(w,p,0,n,&m);
    if (pilot) {
        fit(&m,w->path,count,p,0);
        count=parse(w,p,0,n,&m);
    }
    *result++=w->node[n].price;
    *result++=m.mode;
    for (u32 i=0; i<OP; i++) *result++=price(&m.op,i);
    for (u32 i=0; i<DIST; i++) *result++=price(&m.dist,i);
    for (u32 i=0; i<LIT; i++) *result++=price(&m.lit,i);
    *result++=count;
    while (count) {
        Edge step=w->path[--count];
        *result++=step.d;
        *result++=step.len;
    }
    free(w);
    return 1;
}
