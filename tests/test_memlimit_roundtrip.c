/* A frame written under an explicit memory limit decodes under the same limit (docs/MEMORY-MODEL.md, rule 2).
 *
 * The header declares the decode figure rounded up to a step of about 9% (byte 11, kmem_code) and the decoder compares
 * that with its limit. An encoder that sizes its tables against the exact limit can therefore write a frame whose
 * declaration is above it: 0.0.2 did, e.g. 37 MB of text at ultra under 1100M declared 1116.7 MiB and was refused.
 * The limits that show it are the ones that are not step values, so this test sweeps those: one byte under a step
 * (the sharpest case: any need above the step below it used to fail) and round figures as typed on a command line.
 * Includes the library to reach the step table and the sizing rules. */
#include "../src/kolmo.c"
#include <stdio.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } } while (0)
static const uint64_t MiB = 1u << 20;

static uint8_t *text_input(size_t n, uint32_t seed) {
    uint8_t *b = malloc(n); size_t o = 0; uint32_t s = seed;
    static const char *w[] = {"a", "limit", "that", "is", "not", "step", "value", "lands", "between", "the", "two", "figures"};
    while (o < n) {
        s = s * 1103515245u + 12345u; const char *x = w[(s >> 16) % 12]; size_t l = strlen(x);
        for (size_t i = 0; i < l && o < n; i++) b[o++] = (uint8_t)x[i];
        if (o < n) b[o++] = (s >> 8) % 11 ? ' ' : '\n';
    }
    return b;
}
/* a small 4:2:0 Y4M file (the video route nests a frame and adds its own buffers to the declaration) */
static uint8_t *y4m_input(size_t *n) {
    enum { W = 64, H = 48, F = 12 };
    static const char hd[] = "YUV4MPEG2 W64 H48 F25:1 Ip A1:1 C420jpeg\n";
    size_t o = sizeof hd - 1; uint8_t *b = malloc(o + F * (6 + W * H * 3 / 2)); memcpy(b, hd, o);
    for (int f = 0; f < F; f++) {
        memcpy(b + o, "FRAME\n", 6); o += 6;
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) b[o++] = (uint8_t)(x * 3 + y * 2 + f * 2 + (x * x + y * f) % 5);
        for (int i = 0; i < W * H / 2; i++) b[o++] = (uint8_t)(124 + (i * 7 + f) % 9);
    }
    *n = o; return b;
}

/* the cap the format decisions read: the largest declarable figure within the limit */
/* a tar of two 1.5 MiB binary members that repeat each other: -9e merges them into one block (KOLMO_T_REBUILD) */
static size_t tar_hdr(uint8_t *h, const char *name, size_t size) {
    memset(h, 0, 512); snprintf((char *)h, 100, "%s", name); memcpy(h + 100, "0000644", 7);
    snprintf((char *)h + 124, 12, "%011zo", size); h[156] = '0'; memcpy(h + 257, "ustar\0" "00", 8);
    memset(h + 148, ' ', 8); unsigned sum = 0; for (int i = 0; i < 512; i++) sum += h[i];
    snprintf((char *)h + 148, 8, "%06o", sum); h[155] = ' ';
    return 512 + (size + 511) / 512 * 512;
}
static uint8_t *tar_input(size_t *n) {
    const size_t m = 3u << 19; uint8_t *t = calloc(2 * (m + 1024) + 1024, 1), *mem = malloc(m); uint64_t x = 88172645463325252ull;
    for (size_t i = 0; i < m; i++) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; mem[i] = (uint8_t)(x >> 59); }
    size_t o = 0; for (int i = 0; i < 2; i++) { char nm[16]; snprintf(nm, sizeof nm, "m%d", i); size_t at = o + 512; o += tar_hdr(t + o, nm, m); memcpy(t + at, mem, m); }
    free(mem); *n = o + 1024; return t;
}
static void cap_step(void) {
    for (int v = 1; v < 255; v++) {
        uint64_t d = kmem_declared((uint8_t)v), up = kmem_declared((uint8_t)(v + 1));
        CHECK(kmem_cap_step(d) == d);                               /* a step value is unchanged (frames under it too) */
        CHECK(kmem_cap_step(d + 1) == d && kmem_cap_step(up - 1) == d && kmem_cap_step((d + up) / 2) == d);
    }
    CHECK(kmem_cap_step(0) == 0 && kmem_cap_step(KMEM_UNLIMITED) == KMEM_UNLIMITED);
    for (int m = KOLMO_RT; m <= KOLMO_ULTRA; m++) CHECK(kmem_cap_step(kmem_floor(m)) == kmem_floor(m));   /* floors are steps */
    puts("cap step: ok");
}

/* The sizing rules alone, over many limits and block sizes (no data is coded): whatever the tables and blocks a limit
 * gives, the figure they declare is within the limit. Limits: 256 MiB to 8 GiB by 1.7%, and one byte under each step. */
static uint64_t need3(size_t raw, size_t m) { return kmem_buffers(raw) + cm_mem_for(cm_bits_for(m), 3) + 4 * ((uint64_t)m + 8); }
static uint64_t need4(size_t raw, size_t m, uint32_t mask) { return kmem_buffers(raw) + cm_mem4(m, cm4_shift_for(m, mask), mask) + cm4_chain(m); }
static void sizing_one(uint64_t limit, long *cases, long *shaped) {
    static const uint32_t masks[] = {CM4_MASK_TEXT, 0xFFFFFFFFu};
    static const int tables[] = {-1, 0};
    const uint64_t cap = kmem_cap_step(limit);
    CHECK(cap <= limit);
    uint32_t B = kmem_block_for_cap(KOLMO_ULTRA, C_CM, 0, 128u << 20, cap);
    for (int t = 0; t < 2; t++) {
        kolmo_set_x_tables(tables[t]);
        for (size_t raw = B; raw >= (1u << 20); raw = raw / 4 * 3) {
            size_t m = raw + TBL_SLACK(raw);                        /* the stream a transform may hand the coder */
            kmem_tls_cap = 0; kmem_tls_raw = 0;
            uint64_t free3 = need3(raw, m), free4 = need4(raw, m, masks[0]);
            kmem_tls_cap = cap; kmem_tls_raw = raw;
            uint64_t n3 = need3(raw, m);
            CHECK(kmem_declared(kmem_code(n3)) <= limit);
            for (int k = 0; k < 2; k++) CHECK(kmem_declared(kmem_code(need4(raw, m, masks[k]))) <= limit);
            *cases += 3; *shaped += (n3 < free3) + (need4(raw, m, masks[0]) < free4);
        }
    }
    kolmo_set_x_tables(-1); kmem_tls_cap = 0; kmem_tls_raw = 0;
    if (limit >= kmem_floor(KOLMO_MAX)) {                           /* levels 8 and 9: the block is what the cap shapes */
        static const int codecs[] = {C_BWT, C_BSC5, C_KLZMA, R_LZMA, C_KLZH2};
        int mc, ml; kolmo_params p = {KOLMO_MAX, 0, 1, 0, 1, 0}; mode_codec(&p, &mc, &ml);
        uint32_t B9 = kmem_block_for_cap(KOLMO_MAX, mc, ml, 128u << 20, cap);
        for (int k = 0; k < 5; k++) CHECK(kmem_declared(kmem_code(blk_dec_need(codecs[k], 1, B9, NULL, 0, KOLMO_MAX_VERSION, 0))) <= limit);
        *cases += 5;
    }
}
static void sizing_sweep(void) {
    long cases = 0, shaped = 0, limits = 0;
    for (double l = 256.0 * (double)MiB; l < 8192.0 * (double)MiB; l *= 1.017, limits++) sizing_one((uint64_t)l, &cases, &shaped);
    for (int v = kmem_code(256 * MiB) + 1; kmem_declared((uint8_t)v) <= 8192 * MiB; v++, limits++) sizing_one(kmem_declared((uint8_t)v) - 1, &cases, &shaped);
    CHECK(shaped > 1000);                                           /* the sweep reaches limits that shrink the tables */
    printf("sizing rules: %ld limits, %ld figures within their limit (%ld with tables the limit shrank): ok\n", limits, cases, shaped);
}

/* one frame: written under the limit, it declares at most the limit and decodes under it, to the input */
static int64_t round_trip(const uint8_t *in, size_t n, kolmo_params p, uint64_t limit, int dthreads, uint8_t *out, size_t cap, uint8_t *back) {
    p.mem_limit = limit;
    int64_t r = kolmo_compress(in, n, out, cap, &p);
    if (r <= 0) { fprintf(stderr, "FAIL: mode %d level %d under %llu bytes: compress returns %lld\n", p.mode, p.level, (unsigned long long)limit, (long long)r); exit(1); }
    int64_t need = kolmo_decode_memory(out, (size_t)r);
    kolmo_decode_limits lim = {0, 0, 0, limit};
    int64_t d = kolmo_decompress_limited(out, (size_t)r, back, n, dthreads, &lim);
    if (need <= 0 || (uint64_t)need > limit || d != (int64_t)n || memcmp(back, in, n) || kolmo_check_frame(out, (size_t)r, &lim)) {
        fprintf(stderr, "FAIL: mode %d level %d: a frame written under a limit of %llu bytes declares %lld (header byte 11 = 0x%02x) and "
                "decoding under the same limit returns %lld (%s)\n", p.mode, p.level, (unsigned long long)limit, (long long)need, out[11],
                (long long)d, d < 0 ? kolmo_strerror(d) : d == (int64_t)n ? "bytes differ or the frame check refuses" : "short");
        exit(1);
    }
    return need;
}
/* A level on one input. Limits: one byte under each step from the figure the level declares without a limit down to
 * the mode's floor (at most `sharp` of them; the first is the exact case of the 0.0.2 refusal: the unlimited tables
 * fit the limit and their declaration does not), then round figures in MiB (0 ends the list). Returns how many limits
 * lowered the declaration (the cap shaped the frame). */
static int level_sweep(const char *name, const uint8_t *in, size_t n, kolmo_params p, int sharp, const uint64_t *typed, int want_codec) {
    size_t cap = kolmo_bound(n, &p); uint8_t *out = malloc(cap), *back = malloc(n); CHECK(out && back);
    p.mem_limit = 0; int64_t r = kolmo_compress(in, n, out, cap, &p); CHECK(r > 0);
    if (want_codec >= 0) CHECK(out[HDR + 12] == want_codec);
    const uint8_t c0 = out[11]; const uint64_t floor = kmem_floor(p.mode); int runs = 0, shaped = 0;
    for (int v = c0, k = 0; k < sharp && kmem_declared((uint8_t)v) - 1 >= floor; v--, k++, runs++)
        shaped += round_trip(in, n, p, kmem_declared((uint8_t)v) - 1, 1 + 3 * (k & 1), out, cap, back) < (int64_t)kmem_declared(c0);
    for (; *typed; typed++, runs++) {
        CHECK(*typed * MiB >= floor && kmem_cap_step(*typed * MiB) != *typed * MiB);   /* a limit the mode takes, not a step value */
        shaped += round_trip(in, n, p, *typed * MiB, 1, out, cap, back) < (int64_t)kmem_declared(c0);
        if (want_codec >= 0) CHECK(out[HDR + 12] == want_codec);
    }
    printf("%s: %zu bytes, declares %.1f MiB without a limit; %d limits round-trip under themselves (%d shaped the frame): ok\n",
           name, n, kmem_declared(c0) / (double)MiB, runs, shaped);
    free(out); free(back); return shaped;
}

/* The columnar route (-Ue, codec 57; core/compress.c kc_compress_frame) under an explicit limit: it reads the limit
 * rounded down to a step (kmem_cap_step), so a routed frame declares at most the limit and decodes under it; where the
 * route cannot fit (its own buffers, or the nested coding under what they leave), it declines and the frame is
 * byte for byte the one the same call writes without the bit (-U -M). Limits: one byte under each step from the
 * unlimited declaration down to the ultra floor, the floor itself, and round figures. */
static uint8_t *slurp_file(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(l > 0 ? (size_t)l : 1); if (b && fread(b, 1, (size_t)l, f) != (size_t)l) { free(b); b = NULL; }
    fclose(f); *n = (size_t)l; return b;
}
static void columnar_route(const char *path) {
    size_t n; uint8_t *in = slurp_file(path, &n); CHECK(in && n > 1000);
    kolmo_params e; CHECK(!kolmo_params_for_level(KOLMO_LEVEL_ULTRA, &e)); e.threads = 1; e.transforms |= KOLMO_T_REBUILD;
    kolmo_params u = e; u.transforms &= ~KOLMO_T_REBUILD;
    const size_t cap = kolmo_bound(n, &e); uint8_t *out = malloc(cap), *ref = malloc(cap), *back = malloc(n); CHECK(out && ref && back);
    e.mem_limit = 0; int64_t r = kolmo_compress(in, n, out, cap, &e); CHECK(r > 0 && out[HDR + 12] == C_KCOL);
    const uint8_t c0 = out[11]; const uint64_t floor = kmem_floor(KOLMO_ULTRA);
    uint64_t lims[64]; int nl = 0;
    for (int v = c0; nl < 40 && kmem_declared((uint8_t)v) - 1 >= floor; v--) lims[nl++] = kmem_declared((uint8_t)v) - 1;
    lims[nl++] = floor; lims[nl++] = floor + 1; lims[nl++] = 300 * MiB; lims[nl++] = 512 * MiB; lims[nl++] = 1100 * MiB;
    int routed = 0, declined = 0;
    for (int k = 0; k < nl; k++) {
        const int64_t need = round_trip(in, n, e, lims[k], 1 + 3 * (k & 1), out, cap, back);
        kolmo_params x = e; x.mem_limit = lims[k]; r = kolmo_compress(in, n, out, cap, &x);
        CHECK(r > 0 && (uint64_t)need <= lims[k]);
        u.mem_limit = lims[k]; const int64_t ru = kolmo_compress(in, n, ref, cap, &u); CHECK(ru > 0);
        if (out[HDR + 12] == C_KCOL) { routed++; CHECK(r < ru); }
        else { declined++; CHECK(r == ru && !memcmp(out, ref, (size_t)r)); }   /* declined: -U -M's frame */
    }
    printf("columnar route (%s, %zu bytes): declares %.1f MiB without a limit; %d limits round-trip under themselves, %d routed, "
           "%d declined to the -U frame: ok\n", path, n, kmem_declared(c0) / (double)MiB, nl, routed, declined);
    CHECK(routed > 0);
    free(in); free(out); free(ref); free(back);
}

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    static const uint64_t one[] = {300, 0}, two[] = {300, 1100, 0}, big[] = {1100, 1234, 1555, 0};
    cap_step();
    sizing_sweep();
    size_t vn; uint8_t *in = text_input(3 * MiB, 29), *vid = y4m_input(&vn);
    /* ultra level 1: just over 1 MiB declares about 0.5 GiB, so the limits under that shrink the tables */
    CHECK(level_sweep("ultra level 1", in, MiB + 65536, (kolmo_params){KOLMO_ULTRA, 1, 1, 0, 1, 0}, 3, one, -1) >= 3);
    /* ultra as -U gives it (model 4), with full tables so that 2.5 MiB is enough for a limit to shrink them */
    kolmo_set_x_tables(0);
    CHECK(level_sweep("ultra (-U), full tables", in, 5 * MiB / 2, (kolmo_params){KOLMO_ULTRA, 0, 4, 0, 1, 0}, 1, one, -1) >= 1);
    kolmo_set_x_tables(-1);
    level_sweep("ultra (-U)", in, MiB, (kolmo_params){KOLMO_ULTRA, 0, 4, 0, 1, 0}, 0, two, -1);
    level_sweep("ultra level 2", in, MiB / 2, (kolmo_params){KOLMO_ULTRA, 2, 4, 0, 1, 0}, 0, one, -1);
    level_sweep("ultra, Y4M", vid, vn, (kolmo_params){KOLMO_ULTRA, 0, 1, 0, 1, 0}, 0, two, C_VID);
    /* levels 8 and 9 (floor 1 GiB): the cap sizes their blocks; and the video route at -9 */
    for (int lv = 8; lv <= 9; lv++) {
        kolmo_params p = {0}; CHECK(!kolmo_params_for_level(lv, &p)); p.threads = 4;
        level_sweep(lv == 8 ? "level 8" : "level 9", in, MiB, p, 0, big, -1);
        if (lv == 9) level_sweep("level 9, Y4M", vid, vn, p, 0, big, C_VID);
    }
    /* -8e and -9e (KOLMO_T_REBUILD): the segment merge and its sizing pass under a limit; -9e takes this input */
    size_t tn; uint8_t *tar = tar_input(&tn);
    for (int lv = 8; lv <= 9; lv++) {
        kolmo_params p = {0}; CHECK(!kolmo_params_for_level(lv, &p)); p.threads = 4; p.transforms |= KOLMO_T_REBUILD;
        if (lv == 9) {
            kolmo_params q = p; q.transforms &= ~KOLMO_T_REBUILD; size_t cap = kolmo_bound(tn, &p); uint8_t *a = malloc(cap), *b = malloc(cap);
            CHECK(a && b && kolmo_compress(tar, tn, a, cap, &p) < kolmo_compress(tar, tn, b, cap, &q));   /* the merge applies */
            free(a); free(b);
        }
        level_sweep(lv == 8 ? "level 8e" : "level 9e (merged)", tar, tn, p, 0, big, -1);
    }
    free(in); free(vid); free(tar);
    columnar_route("tests/kcol/seed_snappy.parquet");
    columnar_route("tests/kcol/seed_v2.parquet");
    columnar_route("tests/kcol/seed_arrow.feather");
    puts("memlimit round trip: all ok");
    return 0;
}
