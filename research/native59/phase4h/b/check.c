/* SPDX-License-Identifier: Apache-2.0
 * No dependencies on a Kolmo codec. All oracle comparisons are direct. */
#include <stdio.h>
#include <assert.h>
#include "sort.c"

static int before(const Byte *x, unsigned n, unsigned a, unsigned b, int circle) {
    for (unsigned i = 0; i < n; ++i) {
        if (!circle && (a+i >= n || b+i >= n)) return a > b;
        unsigned u = x[(a+i)%n], v = x[(b+i)%n];
        if (u != v) return u < v;
    }
    return a < b;
}

static void brute(const Byte *x, unsigned n, unsigned *idx, int circle) {
    unsigned m = n + !circle;
    for (unsigned i = 0; i < m; ++i) {
        unsigned j = i;
        while (j && before(x,n,i,idx[j-1],circle)) {
            idx[j] = idx[j-1];
            --j;
        }
        idx[j] = i;
    }
}

static void exhaust(void) {
    unsigned tests = 0, invalid = 0, canonical = 0, sampled = 0, aliases = 0;
    Word work[33], marks[10], link[11];
    unsigned exact[11];
    Byte raw[10], col[10], out[10];
    for (unsigned n = 1; n <= 10; ++n) {
        for (unsigned k = 0; k < (1u<<n); ++k) {
            for (unsigned i = 0; i < n; ++i) raw[i] = (k>>i)&1;
            for (int circle = 0; circle <= 1; ++circle) {
                brute(raw,n,exact,circle);
                Word *a = order(raw,n,circle,work);
                for (unsigned j = 0; j < n+!circle; ++j) assert(a[j] == exact[j]);
                if (circle) {
                    unsigned primary = 0;
                    for (unsigned j = 0; j < n; ++j) {
                        col[j] = raw[(a[j]+n-1)%n];
                        if (!a[j]) primary = j;
                    }
                    unsigned row = primary;
                    for (unsigned j = n; j--;) {
                        out[j] = col[row];
                        unsigned rank = 0;
                        for (unsigned t = 0; t < n; ++t)
                            rank += col[t] < col[row] || (col[t] == col[row] && t < row);
                        row = rank;
                    }
                    assert(memcmp(raw,out,n) == 0);
                }
                ++tests;
            }
            brute(raw,n,exact,0);
            for (unsigned step = 1; step <= 16; step *= 2) {
                column(raw,n,work,col,marks,step);
                unsigned offset = 0;
                for (unsigned j = 0; j <= n; ++j) {
                    unsigned p = exact[j];
                    if (p) assert(raw[p-1] == col[offset++]);
                    if (p < n && p % step == 0) assert(marks[p/step] == j);
                }
                memcpy(out,col,n);
                assert(recover(out,n,link,marks,step));
                assert(!memcmp(out,raw,n));
                ++sampled;
                if (step < n) {
                    marks[1] = marks[0];
                    assert(!recover(col,n,link,marks,step));
                    ++aliases;
                }
            }
            for (unsigned p = 1; p <= n; ++p) {
                marks[0] = p;
                memcpy(out,raw,n);
                if (!recover(out,n,link,marks,n)) {
                    ++invalid;
                    continue;
                }
                brute(out,n,exact,0);
                assert(exact[p] == 0);
                for (unsigned j = 0; j <= n; ++j)
                    if (j != p) assert(out[exact[j]-1] == raw[j-(j>p)]);
                ++canonical;
            }
        }
    }
    assert(canonical == tests/2);
    printf("orders=%u sampled=%u aliases_rejected=%u valid=%u invalid=%u\n",
           tests,sampled,aliases,canonical,invalid);
}

static int clean(const Byte *x, size_t n) {
    for (size_t i = 0; i < n; ++i) if (x[i] != 0xc5) return 0;
    return 1;
}

static void caps(void) {
    Byte in[2048], code[2048], out[2048];
    unsigned n = sizeof in, substitutions = 0, accepted = 0;
    for (unsigned j = 0; j < n; ++j) in[j] = (Byte)((j%37) ^ ((j>>4)&3));
    memset(out,0xc5,n);
    for (unsigned j = 0; j <= 12; ++j) assert(!h4b_enc(in,j,out,n) && clean(out,n));
    size_t z = h4b_enc(in,n,code,n);
    assert(z > 0 && z < n-1);
    assert(!h4b_enc(in,n,out,z-1) && clean(out,n));
    assert(h4b_enc(in,n,out,z) == z && !memcmp(out,code,z) && clean(out+z,n-z));
    memset(out,0xc5,n);
    for (size_t j = 0; j < z; ++j)
        assert(h4b_dec(code,j,out,n) && clean(out,n));
    code[z] = 0;
    assert(h4b_dec(code,z+1,out,n) && clean(out,n));
    for (size_t j = 0; j < z; ++j) {
        for (unsigned mask = 1; mask < 256; mask <<= 1) {
            code[j] ^= (Byte)mask;
            if (!h4b_dec(code,z,out,n)) {
                ++accepted;
                memset(out,0xc5,n);
            } else assert(clean(out,n));
            code[j] ^= (Byte)mask;
            ++substitutions;
        }
    }
    int short_ok = !h4b_dec(code,z,out,n-1);
    assert(short_ok ? out[n-1] == 0xc5 : clean(out,n));
    assert(!h4b_dec(code,z,out,n) && !memcmp(in,out,n));
    printf("caps=ok truncations=%zu flips=%u accepted_flips=%u n_minus_1_accepted=%d\n",
           z,substitutions,accepted,short_ok);
}

static void edge(unsigned n) {
    Byte *in = malloc(n), *out = malloc(n), *code = malloc(n);
    assert(in && out && code);
    for (unsigned j = 0; j < n; ++j)
        in[j] = (Byte)((j*23u ^ (j>>12))%5);
    size_t z = h4b_enc(in,n,code,n);
    assert(z && !h4b_dec(code,z,out,n) && !memcmp(in,out,n));
    printf("boundary=%u bytes=%zu\n",n,z);
    free(in); free(out); free(code);
}

int main(int argc, char **argv) {
    if (argc == 2) edge((unsigned)strtoul(argv[1],NULL,10));
    else {
        printf("model=%zu range=%zu\n",sizeof(Model),sizeof(Range));
        exhaust();
        caps();
        edge(STEP-1);
        edge(STEP);
        edge(STEP+1);
    }
    return 0;
}
