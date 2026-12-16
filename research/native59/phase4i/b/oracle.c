/* Test bridge only. The E0 call produces a common fitted pilot model.
   E1 and E2 receive that same object, never their own first-pass fit. */
#if I4B_DEPTH == 0
#include "../../phase4h/e/e.c"
#else
#include "b.c"
#endif

size_t b_model_size(void) { return sizeof(Model); }
size_t b_work_size(void) { return sizeof(Work); }

/* out needs 3 * (3 + OP + DIST + LIT + 2*n) u32 slots. */
int b_paths(const byte *p, u32 n, Model *pilot, u32 *out) {
    if (n==0 || n>40) return 0;
    Work *w=calloc(1,sizeof *w);
    if (!w) return 0;
    Model m;
    fixed(&m.op,OP);
    fixed(&m.dist,DIST);
    fixed(&m.lit,LIT);
    m.mode=0;
    find(w,p,0,n);
    for (int test=0; test<3; ++test) {
        Model *frozen=test==1 ? pilot : &m;
        if (test==2) {
            /* Complete sparse code with shorter lengths for classes 4,5. */
            const byte lengths[]={3,4,5,5,1,2};
            memset(&m.dist,0,sizeof m.dist);
            m.dist.kind=SPARSE;
            memcpy(m.dist.len,lengths,sizeof lengths);
            if (!canonical(&m.dist,DIST)) { free(w); return 0; }
        }
        u32 count=parse(w,p,0,n,frozen);
#if I4B_DEPTH == 0
        if (!test) fit(pilot,w->path,count,p,0);
#endif
        *out++=w->node[n].price;
        *out++=frozen->mode;
        for (u32 i=0; i<OP; i++) *out++=price(&frozen->op,i);
        for (u32 i=0; i<DIST; i++) *out++=price(&frozen->dist,i);
        for (u32 i=0; i<LIT; i++) *out++=price(&frozen->lit,i);
        *out++=count;
        while (count) {
            Edge e=w->path[--count];
            *out++=e.d;
            *out++=e.len;
        }
    }
    free(w);
    return 1;
}
