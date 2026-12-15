# SPDX-License-Identifier: Apache-2.0
"""Produce private translation units in a fresh scratch directory."""
from pathlib import Path
import sys

dest = Path(sys.argv[1])
s = Path('src/algo/krans.c').read_text()
prefix = s[s.index('#define KR_PB'):s.index('size_t kolmo_krans_bound(')]
prefix += s[s.index('static size_t kr_put_uv'):s.index('static int kr_get_uv')]
prefix += s[s.index('static void kr_norm'):s.index('size_t kolmo_krans_compress(')]
prefix += s[s.index('static uint32_t kr_lg16'):s.index('size_t kolmo_krans_compress_lim(')]
(dest/'prefix.inc').write_text(prefix)
model = s[s.index('    uint32_t cnt[256]'):s.index('    /* encode backwards')]
model = model.replace('cnt[in[i]]', 'cnt[sym(in,i,lag)]')
model = model.replace('if (used == 1) return o;', '''if (used == 1) {
        if (o > cap) return SIZE_MAX;
        memcpy(dst,out,o);
        return o;
    }''')
(dest/'model.inc').write_text(model)
# A/B/C switch in two private callers, after the original policy decisions.
d = Path('research/native59/phase4d')
old = Path('research/native59/phase4cdef/krans-pack')
(dest/'old.c').write_text(s[:s.index('    /* encode backwards')] +
                         (old/'tail.inc').read_text() + s[s.index('int kolmo_krans_decompress'):])
decl = '#include "routes.h"\n'
klz = Path('src/algo/klz.c').read_text()
start = klz.index('            uint8_t *t2 = malloc(kolmo_krans_bound')
end = klz.index('            free(t2);', start) + len('            free(t2);')
klz = klz[:start] + '''
            const size_t capacity = kolmo_krans_bound(sn[q]);
            const int reuse = kg_mode == 2 && capacity <= n+16;
            kg_note(capacity, reuse);
            uint8_t *t2 = reuse ? lit : malloc(capacity);
            if (!t2) goto out;
            size_t z2 = kg_route(st[q],sn[q],t2,capacity,(size_t)((uint64_t)z * KZ_RANS_PCT / 100));
            if (z2 && (uint64_t)z2 * 100 < (uint64_t)z * KZ_RANS_PCT) {
                if (reuse) src = lit;
                else memcpy(tmp, t2, z2);
                z = z2;
                mode = 1;
            }
            if (!reuse) free(t2);''' + klz[end:]
(dest/'outer.c').write_text(decl + klz)

frame = (d/'frame.c').read_text()
spot = frame.index('    const uint8_t *stream=b->in;')
frame = frame[:spot] + '''
    kg_note(kolmo_krans_bound(n), kg_mode == 2);
    if (kg_mode == 2) {
        unsigned lag = b->method == DELTA ? 1 : b->method == MEAN ? 3 : 0;
        size_t z = kg_tight(b->in,n,b->out,b->limit,SIZE_MAX,lag);
        if (!z || (z == SIZE_MAX && b->limit < n)) b->failed = 1;
        else if (z < n) b->z = (unsigned)z;
        return;
    }
''' + frame[spot:]
frame = frame.replace('kolmo_krans_compress(stream,n,scratch,bound)',
                      'kg_route(stream,n,scratch,bound,SIZE_MAX)')
(dest/'direct.c').write_text(decl + frame)

# The KLZH2 panel is below the warm-up threshold, one worker only. Refuse
# unmodelled reallocations rather than counting them as ordinary mallocs.
(dest/'probe_more.c').write_text((d/'probe.c').read_text() + '''
size_t kg_live(void) { return live; }
size_t kg_calls(void) { return calls; }
void *kg_unexpected_realloc(void *p, size_t n) { (void)p; (void)n; abort(); }
''')
