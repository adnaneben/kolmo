/* The font table transform (src/transforms/font.c, codec 54): every file named on the command line must round-trip
 * through kfont_fwd / kfont_inv exactly; damaged layouts (truncated, bytes flipped) must fail or decode without a
 * read or write out of bounds (run under ASan/UBSan). -v prints the stream sizes; -o DIR writes each layout.
 * With no file arguments a built-in synthetic TrueType font and a bare CFF are used. */
#include "../src/kolmo.c"

static const char *kfn_names[KFN_NS] = {"struct", "gap", "tab", "gkind", "gnc", "gnpt", "gflag", "gxy", "gilen", "ginstr",
    "gcomp", "gbbox", "gpad", "graw", "hadv", "hlsb", "cstr", "ckind", "cops", "cargs", "cmask", "craw", "patch"};

static uint8_t *readall(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long L = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(L > 0 ? (size_t)L : 1);
    if (b && fread(b, 1, (size_t)L, f) != (size_t)L) { free(b); b = NULL; }
    fclose(f); *n = (size_t)L; return b;
}

/* a tiny TrueType font: head, maxp, hhea, hmtx, loca, glyf (one simple, one empty, one composite glyph), post */
static uint8_t *synth_ttf(size_t *n) {
    static uint8_t glyf[] = {
        0, 1, 0, 10, 0, 20, 0, 100, 0, 200,                  /* nc 1, bbox 10 20 100 200 */
        0, 2, 0, 0,                                         /* endPts[0] = 2, no instructions */
        0x37, 0x37, 0x37,                                  /* flags: on, short x+, short y+ ... */
        10, 45, 45, 20, 90, 90,                            /* x then y */
        0,                                                 /* pad to 2 */
        0xFF, 0xFF, 0, 10, 0, 20, 0, 100, 0, 200,           /* composite */
        0, 0x02, 0, 0, 5, 5,                               /* ARGS_ARE_XY, glyph 0, args 5 5 */
    };
    static const uint8_t tags[7][4] = {{'g','l','y','f'}, {'h','e','a','d'}, {'h','h','e','a'}, {'h','m','t','x'}, {'l','o','c','a'}, {'m','a','x','p'}, {'p','o','s','t'}};
    uint8_t head[54] = {0, 1, 0, 0}, maxp[6] = {0, 0, 0x50, 0, 0, 3}, hhea[36] = {0, 1}, hmtx[12] = {1, 0, 0, 10, 0, 0, 0, 0, 1, 0, 0, 10};
    uint8_t loca[8] = {0, 0, 0, 12, 0, 12, 0, 20}, post[32] = {0, 3};
    head[51] = 0; hhea[35] = 2;                              /* short loca, two long metrics */
    const uint8_t *body[7] = {glyf, head, hhea, hmtx, loca, maxp, post}; size_t bl[7] = {sizeof glyf, 54, 36, 12, 8, 6, 32};
    size_t tot = 12 + 16 * 7; for (int t = 0; t < 7; t++) tot += (bl[t] + 3) & ~(size_t)3;
    uint8_t *f = calloc(tot, 1); size_t at = 12 + 16 * 7;
    kfn_wbe32(f, 0x00010000); kfn_wbe16(f + 4, 7); kfn_wbe16(f + 6, 64); kfn_wbe16(f + 8, 2); kfn_wbe16(f + 10, 48);
    for (int t = 0; t < 7; t++) {
        uint8_t *r = f + 12 + 16 * t; memcpy(r, tags[t], 4); memcpy(f + at, body[t], bl[t]);
        kfn_wbe32(r + 4, kfn_sum(f + at, bl[t])); kfn_wbe32(r + 8, (uint32_t)at); kfn_wbe32(r + 12, (uint32_t)bl[t]);
        at += (bl[t] + 3) & ~(size_t)3;
    }
    *n = tot; return f;
}
/* a TrueType font of g simple glyphs with smooth pseudo-random outlines (long loca, one metric per glyph, side
 * bearings equal to xMin): the kind of input where the route's frame is smaller than the normal one at ultra */
static uint8_t *synth_ttf_big(int g, size_t *n) {
    uint32_t r = 12345; uint8_t *glyf = malloc((size_t)g * 600), *loca = malloc(4 * ((size_t)g + 1)), *hmtx = malloc(4 * (size_t)g);
    size_t gl = 0;
    for (int i = 0; i < g; i++) {
        kfn_wbe32(loca + 4 * i, (uint32_t)gl);
        r = r * 1103515245u + 12345u;
        int np = 8 + (int)((r >> 16) % 33), x = 0, y = 0, xs[48], ys[48];
        int x0 = 32767, y0 = 32767, x1 = -32768, y1 = -32768;
        for (int k = 0; k < np; k++) {
            r = r * 1103515245u + 12345u; x += (int)((r >> 16) % 121) - 60;
            r = r * 1103515245u + 12345u; y += (int)((r >> 16) % 121) - 60;
            xs[k] = x; ys[k] = y;
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
        }
        uint8_t *q = glyf + gl;
        kfn_wbe16(q, 1); kfn_wbe16(q + 2, (uint16_t)x0); kfn_wbe16(q + 4, (uint16_t)y0); kfn_wbe16(q + 6, (uint16_t)x1); kfn_wbe16(q + 8, (uint16_t)y1);
        kfn_wbe16(q + 10, (uint16_t)(np - 1)); kfn_wbe16(q + 12, 0); q += 14;
        for (int k = 0; k < np; k++) *q++ = 1;               /* on curve, 16-bit deltas */
        for (int k = 0; k < np; k++) { kfn_wbe16(q, (uint16_t)(xs[k] - (k ? xs[k - 1] : 0))); q += 2; }
        for (int k = 0; k < np; k++) { kfn_wbe16(q, (uint16_t)(ys[k] - (k ? ys[k - 1] : 0))); q += 2; }
        while ((q - glyf) & 3) *q++ = 0;
        gl = (size_t)(q - glyf);
        kfn_wbe16(hmtx + 4 * i, (uint16_t)(x1 - x0 + 100)); kfn_wbe16(hmtx + 4 * i + 2, (uint16_t)x0);
    }
    kfn_wbe32(loca + 4 * g, (uint32_t)gl);
    static const uint8_t tg[7][4] = {{'g','l','y','f'}, {'h','e','a','d'}, {'h','h','e','a'}, {'h','m','t','x'}, {'l','o','c','a'}, {'m','a','x','p'}, {'p','o','s','t'}};
    uint8_t head[54] = {0, 1, 0, 0}, maxp[6] = {0, 0, 0x50, 0}, hhea[36] = {0, 1}, post[32] = {0, 3};
    head[51] = 1; kfn_wbe16(maxp + 4, (uint16_t)g); kfn_wbe16(hhea + 34, (uint16_t)g);
    const uint8_t *body[7] = {glyf, head, hhea, hmtx, loca, maxp, post};
    size_t bl[7] = {gl, 54, 36, 4 * (size_t)g, 4 * ((size_t)g + 1), 6, 32};
    size_t tot = 12 + 16 * 7; for (int k = 0; k < 7; k++) tot += (bl[k] + 3) & ~(size_t)3;
    uint8_t *f = calloc(tot, 1); size_t at = 12 + 16 * 7;
    kfn_wbe32(f, 0x00010000); kfn_wbe16(f + 4, 7); kfn_wbe16(f + 6, 64); kfn_wbe16(f + 8, 2); kfn_wbe16(f + 10, 48);
    for (int k = 0; k < 7; k++) {
        uint8_t *rr = f + 12 + 16 * k; memcpy(rr, tg[k], 4); memcpy(f + at, body[k], bl[k]);
        kfn_wbe32(rr + 4, kfn_sum(f + at, bl[k])); kfn_wbe32(rr + 8, (uint32_t)at); kfn_wbe32(rr + 12, (uint32_t)bl[k]);
        at += (bl[k] + 3) & ~(size_t)3;
    }
    free(glyf); free(loca); free(hmtx);
    *n = tot; return f;
}
/* a bare CFF with two charstrings (one with hstem + hintmask) and one local subroutine */
static uint8_t *synth_cff(size_t *n) {
    static const uint8_t c[] = {
        1, 0, 4, 1,                                          /* header */
        0, 1, 1, 1, 2, 'A',                                  /* Name INDEX */
        0, 1, 1, 1, 13, 139, 18, 1, 3, 17, 0, 0, 0, 0, 0, 0, 0, /* Top DICT INDEX placeholder (patched below) */
        0, 0,                                                /* String INDEX */
        0, 0,                                                /* Global Subr INDEX */
    };
    uint8_t *f = calloc(256, 1); size_t w = sizeof c; memcpy(f, c, w);
    /* CharStrings at w */
    size_t cso = w;
    static const uint8_t cs0[] = {139, 189, 1, 19, 0x80, 239, 239, 5, 14};   /* 0 50 hstem hintmask 0x80 100 100 rlineto endchar */
    static const uint8_t cs1[] = {32, 10, 14};                                /* -107 callsubr endchar */
    f[w++] = 0; f[w++] = 2; f[w++] = 1; f[w++] = 1; f[w++] = (uint8_t)(1 + sizeof cs0); f[w++] = (uint8_t)(1 + sizeof cs0 + sizeof cs1);
    memcpy(f + w, cs0, sizeof cs0); w += sizeof cs0; memcpy(f + w, cs1, sizeof cs1); w += sizeof cs1;
    size_t pvo = w;                                          /* Private DICT: Subrs at offset 2 (after itself) */
    f[w++] = 141; f[w++] = 19;                               /* 2 Subrs */
    static const uint8_t s0[] = {139, 139, 5, 11};
    f[w++] = 0; f[w++] = 1; f[w++] = 1; f[w++] = 1; f[w++] = (uint8_t)(1 + sizeof s0); memcpy(f + w, s0, sizeof s0); w += sizeof s0;
    /* Top DICT: 28 cso 17 (CharStrings), 2 pvo 18 (Private) -- 3+1+1+3+1 = 9 bytes fit in the 12 reserved */
    uint8_t *td = f + 15; memset(td, 0, 12);
    td[0] = 28; kfn_wbe16(td + 1, (uint32_t)cso); td[3] = 17; td[4] = 141; td[5] = 28; kfn_wbe16(td + 6, (uint32_t)pvo); td[8] = 18;
    for (int k = 9; k < 12; k++) td[k] = 139;                /* trailing operands, ignored */
    *n = w; return f;
}

static int one(const char *name, const uint8_t *s, size_t n, int verbose, const char *odir, uint64_t *tin, uint64_t *tout) {
    size_t tn = 0; uint8_t *t = kfont_fwd(s, n, &tn);
    if (!t) { if (verbose) printf("%-60s %10zu  not a font this transform reads\n", name, n); return 0; }
    uint8_t *o = malloc(n ? n : 1); int bad = !o || kfont_inv(t, tn, o, n) || memcmp(o, s, n);
    if (bad) { printf("FAIL round trip: %s\n", name); free(o); free(t); return 1; }
    *tin += n; *tout += tn;
    if (verbose) {
        kfn_rd H = {t, tn, 0, 0}; kfn_get(&H, 4); kfn_guv(&H); kfn_guv(&H);
        printf("%-60s %10zu -> %10zu ", name, n, tn);
        for (int k = 0; k < KFN_NS; k++) { uint64_t l = kfn_guv(&H); if (l) printf(" %s=%llu", kfn_names[k], (unsigned long long)l); }
        printf("\n");
    }
    if (odir) {
        const char *b = strrchr(name, '/'); b = b ? b + 1 : name;
        char p[4096]; snprintf(p, sizeof p, "%s/%s.kft", odir, b);
        FILE *f = fopen(p, "wb"); if (f) { fwrite(t, 1, tn, f); fclose(f); }
    }
    /* damage: truncations and flipped bytes must not crash (the result may be anything) */
    uint8_t *d = malloc(tn); size_t steps = tn < 64 ? tn : 64;
    for (size_t k = 0; d && k < steps; k++) {
        size_t at = (size_t)((k * 2654435761u) % tn);
        memcpy(d, t, tn); d[at] ^= (uint8_t)(1 + k % 255);
        kfont_inv(d, tn, o, n);
        kfont_inv(t, at, o, n);
    }
    free(d); free(o); free(t);
    return 0;
}

/* the whole route: a font frame (codec 54) is written when smaller, only at ultra with the opt-in bit KOLMO_T_REBUILD
 * and only for TrueType (without the bit, below ultra and for CFF the output is the normal frame), and every level
 * decodes back exactly, with and without the bit */
static int frames(const char *name, const uint8_t *s, size_t n, int *used) {
    static const kolmo_mode modes[] = {KOLMO_RT, KOLMO_FAST, KOLMO_ECO, KOLMO_HC, KOLMO_MAX, KOLMO_ULTRA};
    int fails = 0;
    for (size_t mr = 0; mr < 2 * sizeof modes / sizeof modes[0]; mr++) {
        const size_t m = mr / 2; const int rb = mr % 2 ? KOLMO_T_REBUILD : 0;
        kolmo_params p = {modes[m], 0, 1, 0, 1 | rb}; size_t cap = kolmo_bound(n, &p);
        uint8_t *z = malloc(cap), *o = malloc(n ? n : 1);
        int64_t zn = z ? kolmo_compress(s, n, z, cap, &p) : -1;
        int64_t on = zn > 0 && o ? kolmo_decompress(z, (size_t)zn, o, n, 2) : -1;
        if (zn <= 0 || on != (int64_t)n || memcmp(o, s, n)) { printf("FAIL frame round trip: %s mode %d\n", name, (int)modes[m]); fails++; }
        else if (get32(z + 20) == 1 && z[HDR + 12] == C_FONT) {
            (*used)++;
            if (modes[m] != KOLMO_ULTRA || !rb || !kfont_route_sniff(s, n)) { printf("FAIL font frame outside the gate: %s mode %d bit %d\n", name, (int)modes[m], rb); fails++; }
            kolmo_decode_cost c; if (kolmo_frame_cost(z, (size_t)zn, &c)) { printf("FAIL frame cost: %s\n", name); fails++; }
            for (size_t k = 0; k < 64 && zn > HDR + IDX + 8; k++) {   /* damaged nested frames: refused or decoded, never a crash */
                size_t at = HDR + IDX + 4 + (size_t)((k * 2654435761u) % (uint64_t)(zn - HDR - IDX - 4));
                z[at] ^= 0x5A; kolmo_decompress(z, (size_t)zn, o, n, 1); z[at] ^= 0x5A;
            }
        }
        free(z); free(o);
    }
    return fails;
}

/* The route drops the calling thread's retained state between its two codings (core/pool.c tls_drop) and maps its
 * models (kmem_tls_cmmap): two font-route codings back to back on one thread, then a normal ultra coding of other data
 * on the same thread, then a decode of each, at 1 and 4 threads; every result exact (ASan: no use after free). */
static int back_to_back(const uint8_t *font, size_t fn) {
    int fails = 0; size_t tn = 50000; uint8_t *txt = malloc(tn);
    for (size_t i = 0; i < tn; i++) txt[i] = (uint8_t)("the quick brown fox jumps over the lazy dog "[i % 44] ^ (i % 997 == 0));
    for (int th = 1; th <= 4; th += 3) {
        kolmo_params p = {KOLMO_ULTRA, 0, th, 0, 1 | KOLMO_T_REBUILD};
        const uint8_t *in[3] = {font, font, txt}; size_t n[3] = {fn, fn, tn}; uint8_t *z[3] = {0}; int64_t zn[3];
        for (int k = 0; k < 3; k++) {
            size_t cap = kolmo_bound(n[k], &p); z[k] = malloc(cap);
            zn[k] = z[k] ? kolmo_compress(in[k], n[k], z[k], cap, &p) : -1;
        }
        if (zn[0] <= 0 || zn[0] != zn[1] || memcmp(z[0], z[1], (size_t)zn[0])) { printf("FAIL back-to-back font codings differ (T%d)\n", th); fails++; }
        if (zn[0] > 0 && !(get32(z[0] + 20) == 1 && z[0][HDR + 12] == C_FONT)) { printf("FAIL back-to-back: no font frame (T%d)\n", th); fails++; }
        for (int k = 0; k < 3; k++) {
            uint8_t *o = malloc(n[k]);
            if (zn[k] <= 0 || !o || kolmo_decompress(z[k], (size_t)zn[k], o, n[k], th) != (int64_t)n[k] || memcmp(o, in[k], n[k])) {
                printf("FAIL back-to-back round trip %d (T%d)\n", k, th); fails++;
            }
            free(o); free(z[k]);
        }
    }
    free(txt);
    return fails;
}

/* Codec 54 is a whole frame, never a graph leaf: its table entry has no coder (codecs/codec.c) and decode.c decodes it
 * directly, so a graph leaf naming it cannot run the font decoder outside the frame's mode, memory figure or deny_cm.
 * A one-leaf graph program that decodes with a stored leaf (the control) must fail cleanly once the leaf says 54. */
static int graph_leaf_54(void) {
    int fails = 0; uint8_t raw[100], out[100], g[8 + sizeof raw]; size_t k = 0;
    for (size_t i = 0; i < sizeof raw; i++) raw[i] = (uint8_t)(i * 7);
    g[k++] = 'G'; g[k++] = 1; g[k++] = 0;                     /* version 1, no nodes */
    g[k++] = 1; g[k++] = 0; g[k++] = C_STORE;                 /* one leaf: stream 0, its codec */
    g[k++] = sizeof raw; g[k++] = sizeof raw; memcpy(g + k, raw, sizeof raw); k += sizeof raw;
    codec_ctx x = {0};
    if (kg_decode(&x, g, k, out, sizeof out) != 0 || memcmp(out, raw, sizeof raw)) { printf("FAIL graph leaf control (stored leaf) does not decode\n"); fails++; }
    const kolmo_codec *c = codec_get(C_FONT);
    if (!c || c->compress || c->decompress) { printf("FAIL codec 54 has a coder in the codec table\n"); fails++; }
    g[5] = C_FONT;
    if (kg_decode(&x, g, k, out, sizeof out) != -1) { printf("FAIL a graph leaf naming codec 54 decodes\n"); fails++; }
    if (codec_decompress(&x, C_FONT, g + 8, sizeof raw, out, sizeof out) != -1) { printf("FAIL codec_decompress runs codec 54\n"); fails++; }
    return fails;
}

/* Memory limits (ACCEPTANCE.md 3c; the CLI's -M; #139): at ultra's floor, 300 MiB, 1 GiB and 1100 MiB (the last two
 * a step value and not), with and without the bit, at 1 and 4 threads: the frame with the bit is never larger than
 * without it under the same limit, the same at both thread counts, declares at most the limit, and decodes under the
 * same limit. The route declines below its own figure (font_route_fits): then the bytes are
 * the plain level's. */
static int memlimit(const char *name, const uint8_t *s, size_t n, int *used) {
    int fails = 0;
    const uint64_t lims[4] = {kolmo_mem_floor(KOLMO_ULTRA), (uint64_t)300 << 20, (uint64_t)1 << 30, (uint64_t)1100 << 20};
    for (int l = 0; l < 4; l++) {
        kolmo_params p = {KOLMO_ULTRA, 0, 1, 0, 1}; p.mem_limit = lims[l];
        kolmo_params e = p; e.transforms |= KOLMO_T_REBUILD;
        size_t cap = kolmo_bound(n, &p);
        uint8_t *a = malloc(cap), *b = malloc(cap), *b4 = malloc(cap), *o = malloc(n ? n : 1);
        int64_t na = kolmo_compress(s, n, a, cap, &p), nb = kolmo_compress(s, n, b, cap, &e);
        e.threads = 4; int64_t nb4 = kolmo_compress(s, n, b4, cap, &e);
        const int fits = font_route_fits(&p, n);
        if (na <= 0 || nb <= 0 || nb > na) { printf("FAIL -M %llu MiB: %s: %lld with the bit, %lld without\n", (unsigned long long)(lims[l] >> 20), name, (long long)nb, (long long)na); fails++; }
        else {
            if (nb4 != nb || memcmp(b, b4, (size_t)nb)) { printf("FAIL -M %llu MiB: %s: 1 and 4 threads differ\n", (unsigned long long)(lims[l] >> 20), name); fails++; }
            if (!fits && (na != nb || memcmp(a, b, (size_t)na))) { printf("FAIL -M %llu MiB: %s: the route ran above its figure\n", (unsigned long long)(lims[l] >> 20), name); fails++; }
            if (get32(b + 20) == 1 && b[HDR + 12] == C_FONT) (*used)++;
            kolmo_decode_limits dl = {0}; dl.max_memory = lims[l];
            const int64_t need = kolmo_decode_memory(b, (size_t)nb);
            if (need < 0 || (uint64_t)need > lims[l]) { printf("FAIL -M %llu MiB: %s: declares %llu bytes to decode\n", (unsigned long long)(lims[l] >> 20), name, (unsigned long long)need); fails++; }
            if (kolmo_decompress_limited(b, (size_t)nb, o, n, 2, &dl) != (int64_t)n || memcmp(o, s, n)) { printf("FAIL -M %llu MiB: %s: round trip within the limit\n", (unsigned long long)(lims[l] >> 20), name); fails++; }
        }
        free(a); free(b); free(b4); free(o);
    }
    /* the gate itself: the route's figure fits a limit of exactly that figure, and not one byte less */
    kolmo_params p = {KOLMO_ULTRA, 0, 1, 0, 1}; p.mem_limit = font_route_need(&p, n);
    if (!font_route_fits(&p, n)) { printf("FAIL %s: the route's figure does not fit itself\n", name); fails++; }
    p.mem_limit--; if (font_route_fits(&p, n)) { printf("FAIL %s: the route fits below its figure\n", name); fails++; }
    return fails;
}

/* Decoder memory (the review of decoders that allocate from stream metadata): the layout's model arrays are allocated
 * only within the budget core/decode.c derives from the frame's declared figure, and a font frame whose own buffers
 * exceed its declared figure is refused before they are allocated. */
static int decoder_budget(const uint8_t *s, size_t n) {
    int fails = 0; size_t tn; uint8_t *t = kfont_fwd(s, n, &tn), *o = malloc(n);
    if (!t || !o) { free(t); free(o); printf("FAIL decoder budget: no layout\n"); return 1; }
    if (kfont_inv_budget(t, tn, o, n, 0) || memcmp(o, s, n)) { printf("FAIL decoder budget: no budget\n"); fails++; }
    if (kfont_inv_budget(t, tn, o, n, (uint64_t)1 << 20) || memcmp(o, s, n)) { printf("FAIL decoder budget: 1 MiB\n"); fails++; }
    if (!kfont_inv_budget(t, tn, o, n, 16)) { printf("FAIL decoder budget: a 16-byte budget was enough for the model\n"); fails++; }
    free(t);
    kolmo_params p = {KOLMO_ULTRA, 0, 1, 0, 1 | KOLMO_T_REBUILD}; size_t cap = kolmo_bound(n, &p); uint8_t *z = malloc(cap);
    int64_t zn = z ? kolmo_compress(s, n, z, cap, &p) : -1;
    if (zn > 0 && get32(z + 20) == 1 && z[HDR + 12] == C_FONT) {
        for (int c = 1; c < z[11]; c++) {                    /* every smaller declared figure: refused, never decoded */
            uint8_t k = z[11]; z[11] = (uint8_t)c;
            uint32_t hc = kolmo_crc32c(0, z, 28); hc = kolmo_crc32c(hc, z + HDR, IDX); uint32_t h0 = get32(z + 28); put32(z + 28, hc);
            if (kolmo_decompress(z, (size_t)zn, o, n, 1) >= 0) { printf("FAIL decoder budget: declared figure code %d (of %d) decoded\n", c, k); fails++; }
            z[11] = k; put32(z + 28, h0);
        }
        if (kolmo_decompress(z, (size_t)zn, o, n, 1) != (int64_t)n || memcmp(o, s, n)) { printf("FAIL decoder budget: control round trip\n"); fails++; }
    } else { printf("FAIL decoder budget: no font frame\n"); fails++; }
    free(z); free(o);
    return fails;
}

/* The buffer API: the normal coding the route compares with has its own buffer, so a destination that holds the font
 * frame, though not the larger normal frame, gets the font frame; one byte less fails with KOLMO_ERR_DSTSIZE. */
static int exact_cap(const uint8_t *s, size_t n) {
    int fails = 0; kolmo_params p = {KOLMO_ULTRA, 0, 1, 0, 1 | KOLMO_T_REBUILD}, q = p; q.transforms = 1;
    size_t cap = kolmo_bound(n, &p); uint8_t *a = malloc(cap), *b = malloc(cap), *c = malloc(cap);
    int64_t na = kolmo_compress(s, n, a, cap, &p), np = kolmo_compress(s, n, c, cap, &q);
    if (na <= 0 || np <= na || a[HDR + 12] != C_FONT) { printf("FAIL exact cap: no smaller font frame (%lld, plain %lld)\n", (long long)na, (long long)np); fails++; }
    else {
        int64_t nb = kolmo_compress(s, n, b, (size_t)na, &p);
        if (nb != na || memcmp(a, b, (size_t)na)) { printf("FAIL exact cap: %lld with a %lld-byte destination\n", (long long)nb, (long long)na); fails++; }
        if (kolmo_compress(s, n, b, (size_t)na - 1, &p) != KOLMO_ERR_DSTSIZE) { printf("FAIL exact cap: one byte short is not KOLMO_ERR_DSTSIZE\n"); fails++; }
    }
    free(a); free(b); free(c);
    return fails;
}

/* A font frame whose last nested frame is cut short (#134 review, F1): frame_head checks a nested frame's header and
 * index but not that its payloads lie inside the bytes given, so the decoder and kolmo_frame_cost must hold each
 * nested frame's end to the outer block. The outer index and checksum are fixed up after the cut, so only the nested
 * frame is short; the copy is exactly its size (ASan sees any read past it). Buffer, file and cost paths: corrupt. */
static int nested_overrun(const uint8_t *s, size_t n) {
    int fails = 0; kolmo_params p = {KOLMO_ULTRA, 0, 1, 0, 1 | KOLMO_T_REBUILD};
    size_t cap = kolmo_bound(n, &p); uint8_t *d = malloc(cap), *out = malloc(n);
    int64_t z = kolmo_compress(s, n, d, cap, &p);
    if (z <= 0 || d[HDR + 12] != C_FONT) { printf("FAIL nested overrun: no font frame\n"); free(d); free(out); return 1; }
    size_t at = HDR + IDX + 4, last = 0;
    while (at < (size_t)z) { uint64_t o, en; if (frame_head(d + at, (size_t)z - at, &o, &en) || !en) break; last = at; at += (size_t)en; }
    if (at != (size_t)z) { printf("FAIL nested overrun: the nested frames do not tile the block\n"); fails++; }
    size_t cuts[2] = {1, ((size_t)z - last) / 2};
    for (int k = 0; k < 2 && !fails; k++) {
        size_t zn = (size_t)z - cuts[k]; uint8_t *x = malloc(zn); memcpy(x, d, zn);
        put32(x + HDR + 4, get32(x + HDR + 4) - (uint32_t)cuts[k]);
        { uint32_t hc = kolmo_crc32c(0, x, 28); hc = kolmo_crc32c(hc, x + HDR, IDX); put32(x + 28, hc); }
        int64_t r = kolmo_decompress(x, zn, out, n, 1);
        if (r != KOLMO_ERR_CORRUPT) { printf("FAIL nested overrun (cut %zu): decode gives %lld, not corrupt\n", cuts[k], (long long)r); fails++; }
        kolmo_decode_cost c; int rc = kolmo_frame_cost(x, zn, &c);
        if (rc != KOLMO_ERR_CORRUPT) { printf("FAIL nested overrun (cut %zu): frame cost gives %d\n", cuts[k], rc); fails++; }
        FILE *fi = tmpfile(), *fo = tmpfile();
        if (!fi || !fo || fwrite(x, 1, zn, fi) != zn || fflush(fi)) { printf("FAIL nested overrun: temp files\n"); fails++; }
        else if ((r = kolmo_decompress_file(fileno(fi), fileno(fo), zn, 1, NULL, 0)) != KOLMO_ERR_CORRUPT) {
            printf("FAIL nested overrun (cut %zu): file decode gives %lld, not corrupt\n", cuts[k], (long long)r); fails++;
        }
        if (fi) fclose(fi);
        if (fo) fclose(fo);
        free(x);
    }
    free(d); free(out);
    return fails;
}

/* No whole frame nests another (#134 review, F3; codec_is_whole_frame): a font frame wrapped as the nested frame of a
 * font frame (54 in 54) or of a video frame (54 in 20), the outer header's figure, size and checksum copied from the
 * inner one, is refused as corrupt by the decoder and by kolmo_frame_cost. The helper names 20, 53, 54 and 58. */
static int nesting(const uint8_t *s, size_t n) {
    int fails = 0; kolmo_params p = {KOLMO_ULTRA, 0, 1, 0, 1 | KOLMO_T_REBUILD};
    if (!codec_is_whole_frame(C_VID) || !codec_is_whole_frame(53) || !codec_is_whole_frame(C_FONT) || !codec_is_whole_frame(58)
        || codec_is_whole_frame(C_GRAPH) || codec_is_whole_frame(C_KJPG)) { printf("FAIL codec_is_whole_frame\n"); fails++; }
    size_t cap = kolmo_bound(n, &p); uint8_t *f = malloc(cap), *out = malloc(n);
    int64_t z = kolmo_compress(s, n, f, cap, &p);
    if (z <= 0 || f[HDR + 12] != C_FONT) { printf("FAIL nesting: no font frame\n"); free(f); free(out); return 1; }
    if (kolmo_decompress(f, (size_t)z, out, n, 1) != (int64_t)n) { printf("FAIL nesting: control does not decode\n"); fails++; }
    const int outer[2] = {C_FONT, C_VID};
    for (int k = 0; k < 2; k++) {
        size_t wn = HDR + IDX + 4 + (size_t)z; uint8_t *w = calloc(1, wn);
        memcpy(w, f, HDR + IDX);                                /* magic, version, mode, figure, sizes, block entry */
        put32(w + HDR + 4, (uint32_t)(4 + z)); w[HDR + 12] = (uint8_t)outer[k];
        w[HDR + IDX] = T_NONE; memcpy(w + HDR + IDX + 4, f, (size_t)z);
        { uint32_t hc = kolmo_crc32c(0, w, 28); hc = kolmo_crc32c(hc, w + HDR, IDX); put32(w + 28, hc); }
        int64_t r = kolmo_decompress(w, wn, out, n, 1);
        if (r != KOLMO_ERR_CORRUPT) { printf("FAIL font in %s: decode gives %lld, not corrupt\n", k ? "video" : "font", (long long)r); fails++; }
        kolmo_decode_cost c; int rc = kolmo_frame_cost(w, wn, &c);
        if (rc != KOLMO_ERR_CORRUPT) { printf("FAIL font in %s: frame cost gives %d\n", k ? "video" : "font", rc); fails++; }
        free(w);
    }
    free(f); free(out);
    return fails;
}

/* -Ue with KOLMO_T_COLUMNS (#134 review, F2): the route's normal frame would be made without the columns bit, so with
 * both bits the route is skipped and the bytes are the columns frame's */
static int with_columns(const uint8_t *s, size_t n) {
    int fails = 0; kolmo_params a = {KOLMO_ULTRA, 0, 1, 0, 1 | KOLMO_T_REBUILD | KOLMO_T_COLUMNS}, b = a;
    b.transforms = 1 | KOLMO_T_COLUMNS;
    size_t cap = kolmo_bound(n, &a); uint8_t *x = malloc(cap), *y = malloc(cap);
    int64_t xn = kolmo_compress(s, n, x, cap, &a), yn = kolmo_compress(s, n, y, cap, &b);
    if (xn <= 0 || xn != yn || memcmp(x, y, (size_t)xn)) { printf("FAIL -Ue with columns: %lld bytes, columns alone %lld\n", (long long)xn, (long long)yn); fails++; }
    free(x); free(y);
    return fails;
}

int main(int argc, char **argv) {
    int verbose = 0, fails = 0, files = 0; const char *odir = NULL; uint64_t tin = 0, tout = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-v")) { verbose = 1; continue; }
        if (!strcmp(argv[i], "-o") && i + 1 < argc) { odir = argv[++i]; continue; }
        size_t n; uint8_t *s = readall(argv[i], &n);
        if (!s) { printf("cannot read %s\n", argv[i]); fails++; continue; }
        fails += one(argv[i], s, n, verbose, odir, &tin, &tout); files++;
        free(s);
    }
    if (!files) {
        size_t n; uint8_t *s = synth_ttf(&n), *c;
        size_t tn; uint8_t *t = kfont_fwd(s, n, &tn);
        if (!t) { printf("FAIL synthetic TrueType not transformed\n"); fails++; } free(t);
        fails += one("synthetic.ttf", s, n, verbose, NULL, &tin, &tout); free(s);
        c = synth_cff(&n);
        t = kfont_fwd(c, n, &tn);
        if (!t) { printf("FAIL synthetic CFF not transformed\n"); fails++; } free(t);
        fails += one("synthetic.cff", c, n, verbose, NULL, &tin, &tout);
        int used = 0; fails += frames("synthetic.cff", c, n, &used); free(c);
        s = synth_ttf(&n);
        uint8_t *big = malloc(64 * n);                       /* a collection-sized input: the synthetic font repeated */
        for (int k = 0; k < 64; k++) memcpy(big + k * n, s, n);
        fails += frames("synthetic.ttf", s, n, &used); free(s);
        fails += frames("synthetic.ttf x64", big, 64 * n, &used); free(big);
        s = synth_ttf_big(400, &n);
        t = kfont_fwd(s, n, &tn);
        if (!t) { printf("FAIL synthetic 400-glyph TrueType not transformed\n"); fails++; } free(t);
        fails += one("synthetic400.ttf", s, n, verbose, NULL, &tin, &tout);
        fails += frames("synthetic400.ttf", s, n, &used);
        int mused = 0; fails += memlimit("synthetic400.ttf", s, n, &mused);
        if (!mused) { printf("FAIL -M: the route never wrote a font frame under a limit\n"); fails++; }
        fails += decoder_budget(s, n);
        fails += exact_cap(s, n);
        fails += nested_overrun(s, n);
        fails += nesting(s, n);
        fails += with_columns(s, n);
        fails += back_to_back(s, n); free(s);
        fails += graph_leaf_54();
        if (!used) { printf("FAIL the route never wrote a font frame\n"); fails++; }
        uint8_t junk[64] = {0, 1, 0, 0, 0, 200};             /* claims 200 tables: not a font */
        if (kfont_fwd(junk, sizeof junk, &tn)) { printf("FAIL junk accepted\n"); fails++; }
    }
    printf("font transform: %d inputs, %llu -> %llu bytes, %d failures\n", files ? files : 2, (unsigned long long)tin, (unsigned long long)tout, fails);
    return fails != 0;
}
