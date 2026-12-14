/* Block splitting, slot sizes, and the block encoder run by the pool (compress_worker). */
/* block boundaries: newline-aligned for transposed text, element-aligned for shuffled arrays */
static uint32_t make_blocks(const uint8_t *s, size_t n, uint32_t B, plan_t pl, uint64_t **starts_out,
                            int fd, uint64_t offset, int64_t *error) {
    size_t cap = n / (B / 2 + 1) + 2; uint64_t *st = array_alloc(cap, sizeof(uint64_t), 0); uint32_t nb = 0; size_t pos = 0;
    *starts_out = NULL;
    if (!st) return 0;
    if (pl.t == T_SHUF) { uint32_t u = pl.a * pl.b; B = B / u * u; if (!B) B = u; }
    if (pl.t == T_IMG) B &= ~1u;
    if (pl.t == T_A64) B = B >= 4096 ? B & ~4095u : 4;             /* ARM64 code: instruction words stay aligned in every block */
    if (pl.t == T_REC) { B = B / pl.rec->P * pl.rec->P; if (!B) B = pl.rec->P; }
    int kgnum = pl.t == T_KG && pl.a == 0;                     /* integer graph: width-aligned blocks after the head */
    const int kgal = kgnum && !pl.fastf;                       /* (level 2, a part for the tensor route: main's blocks) */
    if (kgal) {
        uint32_t kw = pl.b & 96 ? pl.kgw : (uint32_t)(pl.b & 15);     /* IMG8, DEC64: whole rows; INT/FLOAT: whole words */
        B = B / kw * kw; if (!B) B = kw;
    }
    while (pos < n) {
        size_t end = B < n - pos ? pos + B : n;
        if (pl.t == T_REC && pos == 0) end = (size_t)pl.rec->h + B < n ? (size_t)pl.rec->h + B : n;
        if (kgal && pos == 0) end = (size_t)pl.c + B < n ? (size_t)pl.c + B : n;
        if ((pl.t == T_TP || pl.t == T_TBL || pl.t == T_LOG || pl.t == T_LINES || (pl.t == T_KG && !kgnum) || pl.experimental_table || (pl.lines && !kgnum)) && end < n) {
            size_t lo = pos + B / 2, e = end;
            if (fd >= 0 && (pl.wide || pl.experimental_table)) {
                /* Avoid faulting a sparse page from the planning map at every
                 * boundary of a large file. Search the same bytes backwards. */
                uint8_t tail[4096];
                while (e > lo) {
                    size_t count = e - lo < sizeof(tail) ? e - lo : sizeof(tail);
                    if (read_block(fd, tail, count, offset + e - count)) {
                        free(st); *error = KOLMO_ERR_IO; return 0;
                    }
                    size_t at = count;
                    while (at && tail[at - 1] != '\n') at--;
                    e -= count - at;
                    if (at) break;
                }
            } else while (e > lo && s[e - 1] != '\n') e--;
            if (e > lo) end = e;
        }
        if (nb == UINT32_MAX - 1) { free(st); return 0; }
        if ((size_t)nb + 1 >= cap) {
            if (cap > SIZE_MAX / 2) { free(st); return 0; }
            uint64_t *grown = array_resize(st, cap * 2, sizeof(uint64_t));
            if (!grown) { free(st); return 0; }
            st = grown; cap *= 2;
        }
        st[nb++] = pos; pos = end;
    }
    if (n == 0) st[nb++] = 0;
    st[nb] = n;
    *starts_out = st; return nb;
}

static size_t slot_size(uint32_t B, int codec) { size_t a = codec_bound(codec, (size_t)B + TBL_SLACK(B)), b = codec_bound(C_BWT, (size_t)B + TBL_SLACK(B)); return (a > b ? a : b) + 256 * 4 + 64; }

/* Speed-tier (rt/fast) default block size: aim for ~8 balanced blocks so decode and
   compress parallelise across cores, with a 1 MiB floor (below it ratio drops faster
   than speed rises) and the 4 MiB ceiling (so large inputs are unchanged). A pure
   function of n, so output stays byte-identical across machines regardless of cores. */
static uint32_t kolmo_fast_block(size_t n) {
    uint64_t b = (uint64_t)n / 8;
    if (b < (1u << 20)) b = 1u << 20;
    if (b > (4u << 20)) b = 4u << 20;
    return (uint32_t)b;
}
/* The default block of a mode (p->block 0): ratio and -x 128 MiB, except max at codec level 1 (level 8, block sorting
 * for every block) 32 MiB (0.0.3): -8 then needs about a third less memory and scales over cores on large text, and
 * -9 keeps the one large window (enwik8: -9 20.80 MB, -8 21.97 MB; it was 20.80 MB at both). eco and hc 16 MiB,
 * rt and fast kolmo_fast_block. Encoder only: any decoder reads blocks of any size. */
#ifndef KOLMO_MAX_FAST_BLOCK
#define KOLMO_MAX_FAST_BLOCK (32u << 20)
#endif
static uint32_t kolmo_default_block(const kolmo_params *p, size_t n) {
    if (p && p->mode == KOLMO_MAX && p->level == 1) return KOLMO_MAX_FAST_BLOCK;
    return p && p->mode >= KOLMO_MAX ? (128u << 20) : p && p->mode >= KOLMO_ECO ? (16u << 20) : kolmo_fast_block(n);
}

/* ------------------------------------------------------------------ parallel driver */
typedef struct {
    const uint8_t *src; int input_fd; uint8_t *dst; const uint64_t *starts; uint32_t nb; size_t slot; uint8_t *idx;
    int codec, level, default_level, output_fd, native_leaf, fqthreads, columns; plan_t pl; atomic_uint next; atomic_int err; size_t B;
    const plan_t *plans; const uint32_t *bplan; const uint64_t *rstart;   /* per-block plan (container v2) */
    const uint64_t *poff;   /* decode: payload offsets */
    uint64_t rlo, rhi; uint8_t *rdst;   /* range read */
    uint8_t **out;          /* compressed block copies */
    size_t *outlen;         /* their sizes */
    pthread_mutex_t wmu; uint32_t wnext; size_t wpos, cap; int werr;   /* blocks are written to dst in order as they finish */
    int psum;               /* checksums over stored bytes (rt) instead of decoded bytes */
    int aud_prof, aud_ch, aud_be; uint64_t aud_off, aud_end;   /* aud_be: AIFF, big-endian samples (swapped for kaud; plan prefix 0, 1) */
    int mp3_on;                                                /* kmp3 (codec 56): the input holds MPEG Layer III frames */
    uint8_t *mp3_blk;                                          /* per block: kmp3 is tried (gate R6 passed, 4 KiB or more) */
    int img_on; uint32_t img_w, img_ch; uint64_t img_off, img_end;   /* kimg (codec 31): 8-bit image rows of img_w bytes, pixels [off, end) */
    int jpg_on;             /* kjpg (codec 52, ultra): a block that starts a JPEG file with a restart interval is coded by it */
      /* format 2: 16-bit PCM WAV (kaud profile, channels, sample bytes [off, end)); aud_prof < 0: none */
    uint64_t memcap;        /* the call's limit for the governor (explicit, auto or unlimited) */
    int cmmap;              /* the caller's kmem_tls_cmmap, for the workers */
    int cm_only;            /* font route parts (core/compress.c): no trials beside context mixing, LZMA2 after it only on poor parts */
    uint64_t xcap;          /* the explicit cap only (0: none): the one memory figure format decisions may read */
    _Atomic uint64_t dneed; /* the largest block decode figure (blk_dec_need), declared in header byte 11 */
    int cm_leaves;          /* ultra level 2: graph leaves may be context mixing */
    /* dispatch (review40 #7): the longest unstarted block inside the window first; the window is the blocks that start
     * less than win bytes after the first block not yet written, so the reorder buffer (finished blocks waiting for
     * an earlier one) never holds more than the blocks of win input bytes. Under wmu. */
    uint8_t *started; uint32_t scan; uint64_t win; pthread_cond_t wcv; int wcv_ready;
    size_t held, held_max;  /* bytes in the reorder buffer now, and at most (tests) */
    kolmo_budget *bud;      /* the call's elastic thread budget: threads a worker gives back when it runs out of blocks */
    int threads;            /* the call's thread count */
} job_t;
#define KOLMO_FD_COUNT (-2)   /* output_fd of a sizing pass (compress.c, the `e` tier): count the frame's bytes, write nothing */
static void job_note_need(job_t *j, uint64_t v) {
    uint64_t cur = atomic_load_explicit(&j->dneed, memory_order_relaxed);
    while (v > cur && !atomic_compare_exchange_weak_explicit(&j->dneed, &cur, v, memory_order_relaxed, memory_order_relaxed)) {}
}
static void append_bytes(job_t *j, const uint8_t *bytes, size_t size) {
    if (j->werr) return;
    if (size > j->cap - j->wpos) { j->werr = KOLMO_ERR_DSTSIZE; return; }
    if (j->output_fd >= 0) j->werr = write_block(j->output_fd, bytes, size, j->wpos);
    else if (j->output_fd != KOLMO_FD_COUNT) memcpy(j->dst + j->wpos, bytes, size);   /* KOLMO_FD_COUNT: size only */
    j->wpos += size;
}

static void drain_blocks(job_t *j) {
    while (j->wnext < j->nb && j->out[j->wnext]) {
        uint32_t next = j->wnext++;
        append_bytes(j, j->out[next], j->outlen[next]);
        free(j->out[next]); j->out[next] = NULL; j->held -= j->outlen[next];
    }
}

/* Serialize the next payload. Copy out-of-order results outside the lock. */
static void emit_block(job_t *j, uint32_t i, const uint8_t *header, const uint8_t *body, size_t size) {
    pthread_mutex_lock(&j->wmu);
    if (i == j->wnext) {
        if (!header) append_bytes(j, body, size);
        else { append_bytes(j, header, 4); append_bytes(j, body, size - 4); }
        j->wnext++;
        drain_blocks(j);
        if (j->wcv_ready) pthread_cond_broadcast(&j->wcv);   /* the window moved: a waiting worker may start a block */
        pthread_mutex_unlock(&j->wmu);
        return;
    }
    pthread_mutex_unlock(&j->wmu);
    uint8_t *saved = malloc(size);
    if (!saved) { atomic_store(&j->err, KOLMO_ERR_ALLOC); return; }
    if (!header) memcpy(saved, body, size);
    else { memcpy(saved, header, 4); memcpy(saved + 4, body, size - 4); }
    pthread_mutex_lock(&j->wmu);
    j->out[i] = saved; j->outlen[i] = size; j->held += size;
    if (j->held > j->held_max) j->held_max = j->held;
    uint32_t w0 = j->wnext;
    drain_blocks(j);
    if (j->wcv_ready && j->wnext != w0) pthread_cond_broadcast(&j->wcv);
    pthread_mutex_unlock(&j->wmu);
}

/* the next block to code: the longest unstarted one in the window (ties: the earliest), or -1 when every block has
 * started or the call failed. A worker that finds the window full of started blocks waits for the next write; it
 * gives its threads to the budget meanwhile (helpers of the running blocks use them) and takes them back after. */
static int64_t claim_block(job_t *J, int own) {
    if (!J->started) {                               /* a job built without dispatch state (plan/frontier.c): input order */
        uint32_t i = atomic_fetch_add(&J->next, 1);
        return i < J->nb ? (int64_t)i : -1;
    }
    pthread_mutex_lock(&J->wmu);
    int lent = 0; int64_t got = -1;
    for (;;) {
        while (J->scan < J->nb && J->started[J->scan]) J->scan++;
        if (J->scan >= J->nb || atomic_load(&J->err)) break;
        const uint64_t lim = J->starts[J->wnext < J->nb ? J->wnext : J->nb - 1] + J->win;
        uint64_t best = 0;
        for (uint32_t i = J->scan; i < J->nb && J->starts[i] < lim; i++) {
            const uint64_t len = J->starts[i + 1] - J->starts[i];
            if (!J->started[i] && (got < 0 || len > best)) { got = i; best = len; }
        }
        if (got >= 0) { J->started[got] = 1; atomic_fetch_add(&J->next, 1); break; }
        /* the window is full of started blocks: block wnext is running (an unstarted wnext would be a candidate), and
         * its write broadcasts wcv */
        if (!lent) { kolmo_budget_give(J->bud, own); lent = 1; }
        pthread_cond_wait(&J->wcv, &J->wmu);
    }
    pthread_mutex_unlock(&J->wmu);
    if (lent) kolmo_budget_take(J->bud, own);          /* take back the threads lent while waiting (before helpers) */
    return got;
}

static inline uint64_t kw_rd64(const uint8_t *q) { uint64_t v; memcpy(&v, q, 8); return v; }
/* The bytes of p[0, n) inside repeats of earlier bytes in p[0, n), at any distance and offset, found greedily at
 * content-defined anchors (kw_anchors64: a hash of two bytes, one position in 32 on varied data), so that equal data has
 * equal anchors wherever it lies. A 64-byte chunk with no anchor (runs, low-entropy periodic data) takes its first
 * position instead: such content then repeats at a whole number of chunks back. The 16 bytes at each anchor are looked
 * up in a table of earlier anchors (2^15 entries) and added to it; a hit is checked and extended forward, and one of 48
 * bytes or more counts (anchors inside it are skipped). Plain LZ codes these bytes almost for free where the route's
 * planes (Huffman or stored) cannot. A repeat is missed when it is shorter than about 80 bytes (no anchor with 48 bytes
 * of it after), or when its source's anchors have left the table (overwritten by later anchors with the same hash:
 * about half are gone after 2^15 anchors, ~1 MiB of varied data). Deterministic; about 1.5 instructions and 0.7 cycles
 * per byte. A table entry holds the anchor's position (PB bits: n is under 2 MiB, the windows of kw_part_repeats are
 * 1 MiB) and 11 more bits of its hash, so that an earlier anchor's bytes are read only when those bits match too (one in
 * 2048 otherwise): the read was a cache miss into the block on nearly every anchor. The repeats found are the same. */
/* Bit k: whether p + k is an anchor of kw_long_repeats, for k < 64 (reads p[0, 65)): a hash of p[k] and p[k + 1] is
 * under 8 (one position in 32 on varied data). The NEON kernel gives the same bits as the C loop. */
#if KOLMO_NEON
#include <arm_neon.h>
#endif
static inline uint64_t kw_anchors64(const uint8_t *p) {
    if (KOLMO_NEON && !kolmo_force_c) {
#if KOLMO_NEON
        const uint8x16_t ka = vdupq_n_u8(0x9D), kb = vdupq_n_u8(0x3B), ko = vdupq_n_u8(0x5A), k8 = vdupq_n_u8(8);
        static const uint8_t bw[16] = {1, 2, 4, 8, 16, 32, 64, 128, 1, 2, 4, 8, 16, 32, 64, 128};
        const uint8x16_t bits = vld1q_u8(bw);
        uint8x16_t v[4];
        for (int j = 0; j < 4; j++)
            v[j] = vandq_u8(vcltq_u8(vaddq_u8(veorq_u8(vmulq_u8(vld1q_u8(p + 16 * j), ka), vmulq_u8(vld1q_u8(p + 16 * j + 1), kb)), ko), k8), bits);
        const uint8x16_t s = vpaddq_u8(vpaddq_u8(v[0], v[1]), vpaddq_u8(v[2], v[3]));
        return vgetq_lane_u64(vreinterpretq_u64_u8(vpaddq_u8(s, s)), 0);
#endif
    }
    uint8_t a[64]; uint64_t m = 0;
    for (int k = 0; k < 64; k++) a[k] = (uint8_t)((uint8_t)(((uint8_t)(p[k] * 0x9Du) ^ (uint8_t)(p[k + 1] * 0x3Bu)) + 0x5Au) >> 3 == 0);
    for (int k = 0; k < 64; k += 8) m |= ((kw_rd64(a + k) * 0x0102040810204080ULL) >> 56) << k;
    return m;
}
enum { KW_HB = 15 };   /* the anchor table: 2^15 entries */
/* T: a table of 2^KW_HB entries (cleared here) */
static size_t kw_repeats_in(const uint8_t *p, size_t n, uint32_t *T) {
    enum { HB = KW_HB, PB = 21 }; size_t cov = 0, skip = 0;
    if (n < 128 || n >= ((size_t)1 << PB)) return 0;
    memset(T, 0, sizeof *T << HB);
    for (size_t c = 0; c + 64 + 16 <= n; c += 64) {
        if (c + 64 <= skip) continue;
        uint64_t m = kw_anchors64(p + c);
        if (!m) m = 1;
        for (; m; m &= m - 1) {
            const size_t i = c + (size_t)__builtin_ctzll(m);
            if (i < skip) continue;
            const uint64_t a = kw_rd64(p + i), b = kw_rd64(p + i + 8), hv = (a * 0x9E3779B97F4A7C15ULL) ^ (b * 0xC2B2AE3D27D4EB4FULL);
            const uint32_t h = (uint32_t)(hv >> (64 - HB)), tag = (uint32_t)(hv >> (64 - HB - (32 - PB))) & ((1u << (32 - PB)) - 1), e = T[h], j = e & ((1u << PB) - 1);
            T[h] = (uint32_t)(i + 1) | tag << PB;
            if (j && e >> PB == tag && kw_rd64(p + j - 1) == a && kw_rd64(p + j + 7) == b) {
                size_t L = 16; const size_t s = j - 1;
                while (i + L + 8 <= n && kw_rd64(p + s + L) == kw_rd64(p + i + L)) L += 8;
                while (i + L < n && p[s + L] == p[i + L]) L++;
                if (L >= 48) { cov += L; skip = i + L; }
            }
        }
    }
    return cov;
}
static size_t kw_long_repeats(const uint8_t *p, size_t n) {
    uint32_t *T = malloc(sizeof *T << KW_HB); const size_t r = T ? kw_repeats_in(p, n, T) : 0; free(T); return r;
}
/* Level 2, a block of a part for the tensor route: 1 when any 1 MiB window of it has over 1/64 of its bytes in long
 * repeats (kw_long_repeats). Run on the block, by the block workers: the plain coding the route is weighed against
 * finds repeats inside the block only. */
static int kw_part_repeats(const uint8_t *p, size_t n, uint32_t *T) {   /* T: as kw_repeats_in */
    for (size_t o = 0; o < n; o += 1u << 20) { const size_t l = n - o < (1u << 20) ? n - o : 1u << 20; if (kw_repeats_in(p + o, l, T) * 64 > l) return 1; }
    return 0;
}
/* Level 2, a block of a part for the tensor route (plan/parallel.c, fastf 1; the part is cut into main's blocks,
 * make_blocks): the block as FLOAT planes with Huffman or stored leaves (kg_encode_fast), into sl. 0 when it does not
 * apply or the plain block of the level's coder is smaller (plain, it is main's block): level 2's plain coder may still
 * win (repeats: zero padding, weights widened from a shorter type). The whole plain block is coded, and the smaller
 * kept, when the block is under 256 KiB, when it has long repeats (kw_part_repeats: any distance and offset), or when
 * three 32 KiB slices (start, middle, end) coded plainly come within 2% of the route's rate. Otherwise the route is kept
 * without the plain coding: a corpus result, not a bound (what the probe misses, kw_long_repeats). A generated float16
 * tensor with varied slices and one 4 KiB block repeated between them was 7.5x main's level 2 when the slices alone
 * decided (#133 review, round 12); with the probe, generated repeats at distances 1 to 1 MiB + 7, of units of 48 bytes
 * to 64 KiB, zeros and runs, are not larger than main (round 14).
 * The probe runs here, in the block workers, on every thread: run when the plan was made (round 13) it ran before the
 * workers started (2.1 cores busy at 10 threads on a 91 MB float32 file, main 4.2; verdict s43).
 * Out of line: compress_worker, every other level's hot path, keeps main's code but for one branch. */
static __attribute__((noinline)) size_t kw_route_block(codec_ctx *xp, const plan_t *pl, const uint8_t *raw, size_t len, uint64_t rs,
                                                       uint8_t *sl, size_t cap, int codec, int level, tls_t *S) {
    const size_t w = (size_t)(pl->b & 15) > 1 ? (size_t)(pl->b & 15) : 0, hd = w ? ((size_t)pl->c + w - (size_t)(rs % w)) % w : 0;   /* this block's first element */
    uint8_t *scr = S->rbuf = grow(S->rbuf, &S->rbcap, cap + 4);
    size_t cl = kg_encode_fast(xp, raw, len, (int)w, hd, sl, cap, scr, scr ? cap : 0);
    if (cl) {
        /* alt: the probe's table first (len >= 256 KiB here, so the block's buffer holds its 128 KiB: no allocation and no
         * fresh pages per block), then the plain coding */
        uint8_t *alt = S->rbuf = grow(S->rbuf, &S->rbcap, cap + 4);
        /* no buffer for the comparison (an allocation failed; scr was the same buffer, so this covers a route frame made
         * without scratch too): the plain block, never a route frame that was not weighed against it. grow does not go
         * through the KOLMO_TESTING allocation counter, so no test forces this path. */
        if (!alt) return 0;
        int full = len < (256u << 10) || (cap >= sizeof(uint32_t) << KW_HB && kw_part_repeats(raw, len, (uint32_t *)(void *)alt));
        if (!full) {
            const size_t sn = 16u << 10; size_t cs = 0;
            for (int k = 0; k < 3; k++) {
                size_t z = codec_compress(xp, codec, level, raw + (k == 0 ? 0 : k == 1 ? ((len - sn) / 2) & ~(size_t)63 : len - sn), sn, alt, cap);
                cs += z && z < sn ? z : sn;
            }
            full = (double)cs / (double)(3 * sn) < 1.02 * (double)cl / (double)len;
        }
        size_t pc = full ? codec_compress(xp, codec, level, raw, len, alt, cap) : 0;
        if (pc && pc < cl) cl = 0;
    }
    return cl;
}

#ifndef KOLMO_KJPG_GATE
#define KOLMO_KJPG_GATE 1   /* 1: kjpg only on JPEG files with a restart interval and quantisation tables that are not all ones; 0 (measurement builds): on every JPEG file */
#endif
#ifndef KOLMO_KJPG_BOTH
#define KOLMO_KJPG_BOTH 0   /* 1 (measurement builds, benchmark/jpeg/bar.py): a block off the direct path, a stored one too, is coded both ways and the smaller kept */
#endif
/* An explicit memory limit (the call's mem_limit, xcap here; 0: none) covers a kjpg block like any other: the frame
 * must decode within it (kolmo.h). The block size chosen for the limit (kmem_block_for_cap) does not see to that,
 * because the codec's working set follows the picture's 8x8 blocks and not the bytes of the block: 8 MiB of a
 * 20000x17440 picture need 724 MiB. So, under a limit:
 * - before the codec runs, the figure for the picture its headers describe must fit (kjpg_frame_need: the decoder's
 *   figure and the encoder's two copies of the block), or the codec is not run;
 * - a stream is kept only when the figure the decoder will compute from it fits (the block's buffers and
 *   kjpg_need, as in blk_dec_need; it differs from the first only for a file of several pictures);
 * - the codec is told what is left of the limit beside the block's buffers (kjpg_cap_mem), and holds every picture
 *   of the block to it: a second picture in the block is read while the first is still held.
 * With or without a limit the codec takes no more than the planner counts for it (KJPG_ENC_NEED, core/memneed.c): a
 * picture whose blocks need more is left to the general coder, before anything is allocated for it.
 * A figure fits when the step the frame header rounds it up to (kmem_code, 9% apart) is within the limit: that is
 * the figure a decoder holds against its own limit.
 * Both read the block and the limit, the one memory figure a format decision may read, so the bytes are the same
 * on every thread count. Without a limit neither changes anything. */
static int kjpg_cap_fits(uint64_t need, uint64_t xcap) { return need <= xcap && kmem_declared(kmem_code(need)) <= xcap; }
static int kjpg_cap_before(const uint8_t *raw, size_t len, uint64_t xcap) {
    if (!xcap) return 1;
    const uint64_t u = kjpg_frame_need(raw, len);
    return u && kjpg_cap_fits(kmem_buffers(len) + u, xcap);
}
static uint64_t kjpg_cap_mem(size_t len, uint64_t xcap) {
    const uint64_t e = KJPG_ENC_NEED(len), b = kmem_buffers(len);
    return !xcap ? e : xcap <= b ? 0 : xcap - b < e ? xcap - b : e;
}
static int kjpg_cap_after(const uint8_t *z, size_t kz, size_t len, uint64_t xcap) {
    if (!xcap) return 1;
    const uint64_t u = kjpg_need(z, kz, len);
    return u && kjpg_cap_fits(kmem_buffers(len) + u, xcap);
}
static void *compress_worker(void *arg) {
    job_t *J = arg; tls_t *S = tls_begin();
    if (!S) { atomic_store(&J->err, KOLMO_ERR_ALLOC); return NULL; }
    codec_ctx *xp = &S->x;
    xp->threads = J->fqthreads;                                            /* threads left over per block (BWT) */
    xp->threads_max = J->threads; xp->budget = J->bud;                     /* the elastic match finders (KLZMA, KLZH2) */
    uint8_t *tbuf = S->tbuf = grow(S->tbuf, &S->tcap, J->B + TBL_SLACK(J->B) + 64);
    uint8_t *slot = S->slot = grow(S->slot, &S->scap, J->slot + 4);
    uint8_t *input = J->input_fd >= 0 ? malloc(J->B ? J->B : 1) : NULL;
    if (!tbuf || !slot || (J->input_fd >= 0 && !input)) {
        free(input); atomic_store(&J->err, KOLMO_ERR_ALLOC); xp->budget = NULL;
        pthread_mutex_lock(&J->wmu); if (J->wcv_ready) pthread_cond_broadcast(&J->wcv); pthread_mutex_unlock(&J->wmu);
        kolmo_budget_give(J->bud, J->fqthreads); tls_end(S); return NULL;
    }
    uint64_t held = 0; const int cmm0 = kmem_tls_cmmap; kmem_tls_cmmap = J->cmmap;   /* restored on the way out */
    for (;;) {
#ifdef KOLMO_GPU
        uint32_t nx = atomic_load(&J->next);
        if (!kolmo_gpu_take(nx < J->nb ? J->nb - nx : 0)) break;          /* GPU worker: only while the CPU has a backlog */
#endif
        const int64_t ci = claim_block(J, J->fqthreads); if (ci < 0) break;
        const uint32_t i = (uint32_t)ci;
        const plan_t pl = J->plans[J->bplan[i]]; const uint64_t rs = J->rstart[i];
        size_t len = J->starts[i + 1] - J->starts[i];
        /* the governor: this block's working set is reserved before it starts (it waits when memory is short; one
         * block always runs). Changes when blocks run, never what they write. */
        uint64_t resv = kmem_enc_block(J->codec, J->level, len, J->slot);
        const int mp3b = J->mp3_blk && J->mp3_blk[i];
        if (mp3b) {                                     /* kmp3 runs first, with its own working set; the stock */
            uint64_t k = kmem_enc_block(C_MP3, 0, len, J->slot);   /* coders run after it, or not at all */
            if (k > resv) resv = k;
        }
        kmem_reserve(resv, J->memcap); held = resv;
        kmem_tls_job = 1; kmem_tls_cap = J->xcap; kmem_tls_raw = len;
        const uint8_t *raw;
        if (input) {
            if (read_block(J->input_fd, input, len, J->starts[i])) { atomic_store(&J->err, KOLMO_ERR_IO); break; }
            raw = input;
        } else raw = J->src + J->starts[i];
        const uint8_t *in = raw; size_t meta = 0; int tflag = 0; unsigned modes = 0;
        /* a block of WAV samples is coded by the audio codec when that is smaller (it was on all 43 WAV files measured,
         * by 17% or more); the rest of the block's path keeps rc2's leaf rule, without the format-2 leaf trials */
        xp->no_f2 = J->aud_prof >= 0 && J->starts[i] < J->aud_end && J->starts[i + 1] > J->aud_off;
        xp->used_bwt = 0;
        uint8_t *sl = slot + 4;                                             /* slot: plan (4 bytes) | meta | codec data */
        slot[0] = (uint8_t)pl.t; slot[1] = (uint8_t)pl.a; slot[2] = (uint8_t)pl.b; slot[3] = (uint8_t)pl.c;
#ifdef KOLMO_FRONTIER
        size_t trial_len = 0;
        if (J->default_level) {
            if (pl.experimental_table)
                trial_len = frontier_table_encode(raw, len, pl.experimental_table, tbuf, len + TSLACK);
            else if (pl.lags.near)
                trial_len = frontier_lag_encode(raw, len, &pl.lags, tbuf, len + TSLACK);
        }
        if (trial_len) {
            put32(sl, (uint32_t)trial_len);
            slot[0] = T_TBL; slot[1] = (uint8_t)pl.experimental_table;
            slot[2] = slot[3] = 0; tflag = pl.experimental_table ? 10 : 11;
            meta = 4; in = tbuf; modes |= 4;
        } else
#endif
        if (pl.t == T_TP && len) {
            int k = pl.c + 1; int64_t colsz[256];
            int quoted = pl.b && (memchr(raw, '"', len) || memchr(raw, '[', len) || memchr(raw, ']', len));
            if (quoted) { transpose_fwd(raw, len, (uint8_t)pl.a, k, pl.b, tbuf, colsz); tflag = 1; }
            else if (pl.wide) { tpq_wide_fwd(raw, len, (uint8_t)pl.a, tbuf, colsz); tflag = 2; }
            else {
                uint32_t *pos = S->pos = grow(S->pos, &S->pcap, (J->B + 1) * sizeof(uint32_t));
                if (!pos) { atomic_store(&J->err, KOLMO_ERR_ALLOC); break; }
                tpq_fwd(raw, len, (uint8_t)pl.a, k, tbuf, colsz, pos); tflag = 2;
            }
            for (int j = 0; j < k; j++) put32(sl + 4 * j, (uint32_t)colsz[j]);
            meta = 4 * k; in = tbuf;
        } else if (pl.t == T_TBL && len) {
            int64_t tn = tbl2_encode(raw, len, (uint8_t)pl.a, pl.c + 1, pl.b, pl.fs, tbuf, &modes);
            if (tn > 0) { put32(sl, (uint32_t)tn); meta = 4; in = tbuf; tflag = 4; if ((size_t)tn > len + TSLACK) modes |= 128; }
            else modes = 0;
        } else if (pl.t == T_LOG && len) {
            uint8_t *sp = pl.a == 2 && !memchr(raw, '\n', len) ? malloc(2 * len + 64) : NULL;
            if (sp) {                                   /* minified JSON: records split onto lines (block flag 10) */
                size_t sn = json_split(raw, len, sp); int64_t tn = log_encode_m(sp, sn, tbuf, len + TSLACK, 1);
                if (tn > 0) { put32(sl, (uint32_t)tn); put32(sl + 4, (uint32_t)(sn - len)); meta = 8; in = tbuf; tflag = 10; modes |= 4; }
                free(sp);
            } else {
                int64_t tn = log_encode_m(raw, len, tbuf, len + TSLACK, pl.a >= 1);
                if (tn > 0) { put32(sl, (uint32_t)tn); meta = 4; in = tbuf; tflag = 5; }
            }
        } else if (pl.t == T_LINES && len) {
            int64_t tn = lines_encode(raw, len, tbuf, len + TSLACK);
            if (tn > 0) { put32(sl, (uint32_t)tn); meta = 4; in = tbuf; tflag = 12; modes |= 16; }
        } else if (pl.t == T_IMG && len) {
            int64_t tn = img16_encode(raw, len, rs, &pl.img, tbuf);
            if (tn > 0 && (size_t)tn <= len + TSLACK - 64) { put32(sl, (uint32_t)tn); meta = 4; in = tbuf; tflag = 6; }
        } else if (pl.t == T_REC && len) {
            int64_t tn = rec_encode(raw, len, rs, pl.rec, tbuf, J->B + TSLACK);
            if (tn > 0 && (size_t)tn <= len + TSLACK - 64) { put32(sl, (uint32_t)tn); meta = 4; in = tbuf; tflag = 7; }
        } else if (pl.t == T_SHUF && len) {
            size_t u = pl.a * pl.b, rows = len / u;
            shuffle_fwd(raw, rows, pl.a, pl.b, pl.c, tbuf);
            memcpy(tbuf + rows * u, raw + rows * u, len - rows * u);
            in = tbuf; tflag = 1;
        } else if (pl.t == T_WORD && len && !(J->codec == C_CM ||
                   (J->codec == R_LZMA && ((pl.wide && J->default_level ? 1 : J->level) == 1 || looks_text(raw, len))))) {
            /* (ratio/max and ultra drop the word transform of a text block below, coding the plain bytes with block
             * sorting or context mixing: it is not computed for them; it cost 10% of ratio's encode time on text) */
            int64_t tn = word_encode(raw, len, tbuf, len + TSLACK);
            if (tn > 0) { put32(sl, (uint32_t)tn); meta = 4; in = tbuf; tflag = 9; }
        } else if (pl.t == T_X86 && len) {
            memcpy(tbuf, raw, len); e8e9_fwd(tbuf, len); in = tbuf; tflag = 8;
        } else if (pl.t == T_A64 && len) {                                  /* ARM64 code: the block's own page phase in a, b */
            const uint32_t ph = (uint32_t)(pl.a | pl.b << 8) + (uint32_t)rs;
            slot[1] = (uint8_t)ph; slot[2] = (uint8_t)((ph >> 8) & 15); slot[3] = 0;
            memcpy(tbuf, raw, len); a64_fwd(tbuf, len, ph & 0xFFF); in = tbuf; tflag = 14; modes |= 128;
        }
        size_t inlen = (tflag >= 3 && tflag <= 7) || (tflag >= 9 && tflag != 14) ? get32(sl) : len, cl = 0;
        int codec = J->codec, level = (pl.wide || (tflag >= 10 && pl.t == T_TBL)) && J->default_level ? 1 : J->level;
        /* trials run beside context mixing (ultra, core/trials.c), and whether this block is FASTQ for the family coder */
        enum { XT_ALT, XT_ALTS, XT_A1, XT_FQ, XT_ALTB, XT_N }; xtrial_t xt[XT_N]; memset(xt, 0, sizeof xt);
        const int xfq = J->codec == C_CM && J->level != 1 && len >= 64 && kf_fastq_like(raw, len);
        if (mp3b) {
            /* ultra, MP3 frames: kmp3 (codec 56) first, against a quick stock reference (fast LZ). When kmp3's payload
             * is at most 90% of it (KMP3_DIRECT_NUM / DEN) the block keeps it and the stock coders are not run: stock
             * ultra was at most 7.2% below the reference on the corpus, so such a block is no larger than stock ultra
             * would make it. Otherwise kmp3's payload is dropped (before its check decode) and the block is coded
             * exactly as without kmp3. Coding both and keeping the smaller is not done at ultra: it cost 0.42-0.57x
             * encode speed (timing mp3-kmp3c) and belongs to a slower tier. */
            size_t ref = codec_compress(xp, KMP3_REF_CODEC, KMP3_REF_LEVEL, raw, len, sl, J->slot);
            if (!ref || ref >= len) ref = len;
            uint8_t *alt = S->rbuf = grow(S->rbuf, &S->rbcap, J->slot + 4);
            size_t kz = alt ? kmp3_compress_bar(raw, len, alt, len < J->slot ? len : J->slot, ref) : 0;
            if (k3_ref_log) fprintf(stderr, "kmp3 block %u: len %zu kmp3 %zu ref %zu\n", i, len, kz, ref);
            if (kz) {
                memcpy(sl, alt, kz); cl = kz; codec = C_MP3; tflag = 0; meta = 0; modes = 128; in = raw; inlen = len;
                slot[0] = T_NONE; slot[1] = slot[2] = slot[3] = 0; goto coded;
            }
        }
#if KOLMO_KJPG_BOTH
        uint8_t *jpgz = NULL; size_t jpgn = 0, jpgref = 0;
#else
        if (pl.packed && meta_incompressible(raw, len)) { cl = 0; goto coded; }   /* compressed content: stored */
#endif
        if (J->jpg_on && J->default_level && len >= KJPG_MIN && raw[0] == 0xFF && raw[1] == 0xD8 && raw[2] == 0xFF
            && (!KOLMO_KJPG_GATE || (kjpg_has_restart(raw, len) && !kjpg_q_ones(raw, len))) && kjpg_cap_before(raw, len, J->xcap)) {
            /* kjpg (codec 52, ultra): a block that starts a JPEG file with a restart interval is coded as one (the
             * coefficients under a context model) when that is sure to be the smaller frame; any other block is
             * coded exactly as if the codec did not exist. The codec keeps a stream only when it has reproduced
             * the block exactly.
             * Three tests, each cheaper than the next step, and none reads anything but the block and the
             * planner's result, so the bytes do not depend on the thread count:
             * - a block the planner stores at once (the line above) stays stored: storing takes milliseconds, and
             *   against that the codec is several times slower both ways (four to nine times on the two such
             *   files of the corpus), which ultra's rates do not allow whatever the bytes saved. JPEG files
             *   without a restart interval are left out for the same reason: most are stored at once;
             * - a quick reference, the block through the fast LZ coder, must find almost nothing in it
             *   (kjpg_try, codecs/kjpg.c). A block that LZ shortens (a flat or synthetic image, whose Huffman data
             *   repeats; a very small file) is one the general model may code better, so the codec is not run.
             *   That pass is the route's whole cost on such a block: 0.45% of the general coder's time (0.3 ms on
             *   a 90 KB logo). On a block of 64 KiB or more its first quarter goes through the reference alone
             *   first, and when that already settles the test (kjpg_lost) the whole pass is not run;
             * - the kjpg stream must be well below the reference (kjpg_direct, with the numbers): then it is
             *   smaller than what the general attempt below (context mixing and its trials) would have written,
             *   and that attempt is not run. The codec gets no more room than that, so a stream that would be
             *   larger is given up where it gets there. That is late in the pass (no stream measured was above
             *   85% of the reference, so at 92% of the way or later): a block that passes the second test and
             *   fails this one has paid for most of the codec's pass before the general attempt runs. No corpus
             *   file is such a block. A generated quality-100 4:4:4 file with a restart interval was (stream at
             *   80.8% of the reference: main's bytes at 0.72 to 0.75 times main's encode speed, timings
             *   jpeg-kjpg4 and jpeg-kjpg5), and the bar was not moved for it (82% would leave 3 points to the
             *   lowest general-coder result measured, in place of 7). Instead the gate above leaves a file
             *   whose quantisation tables are all ones (kjpg_q_ones) to the normal path. That is a carve-out
             *   for the one kind of file seen on this path, not a law: the 57 corpus files with such tables
             *   (none has a restart interval, so none was routed and no corpus frame changes) span 61% to 84%
             *   of the reference, and of the 34 that pass the second test 18 are at or under the bar. A damaged
             *   file can still pay (tests/jpeg/damaged_rst_number.jpg, 5.9 KB).
             * Under an explicit memory limit the block's working set must fit it as well (kjpg_cap_before, above).
             * Running both and keeping the smaller was measured (jpeg-kjpg3): 22 to 25% smaller on 12 files that
             * LZ shortens, for twice the encode time and more memory than the general coder alone. That, like
             * the codec on stored JPEG files, is for a mode beyond ultra. */
            uint8_t *alt = S->rbuf = grow(S->rbuf, &S->rbcap, J->slot + 4);   /* (sl may hold a transform's lengths) */
            size_t kcap = len - 1 < J->slot ? len - 1 : J->slot;
            /* a large block whose first quarter already shows that the reference test is lost: no whole pass */
            const int lost = alt && !KOLMO_KJPG_BOTH && len >= KJPG_QUICK_MIN
                             && kjpg_lost(codec_compress(xp, KJPG_REF_CODEC, KJPG_REF_LEVEL, raw, len / 4, alt, J->slot), len / 4, len);
            size_t ref = alt && !lost ? codec_compress(xp, KJPG_REF_CODEC, KJPG_REF_LEVEL, raw, len, alt, J->slot) : 0;
            if (!ref || ref > len) ref = len;
            if (!KOLMO_KJPG_BOTH && kjpg_direct_room(ref) < kcap) kcap = kjpg_direct_room(ref);   /* no room above the bar */
            size_t kz = alt && !lost && (KOLMO_KJPG_BOTH || kjpg_try(ref, len)) ? kjpg_compress(raw, len, alt, kcap, kjpg_cap_mem(len, J->xcap)) : 0;
            if (kz && !kjpg_cap_after(alt, kz, len, J->xcap)) kz = 0;            /* more memory to decode than the call's limit */
            if (kz && kjpg_direct(kz, ref, len)) {
#ifdef KOLMO_KJPG_LOG
                fprintf(stderr, "kjpg block %u: len %zu kjpg %zu ref %zu direct\n", i, len, kz, ref);
#endif
                memcpy(sl, alt, kz); cl = kz; codec = C_KJPG; tflag = 0; meta = 0; modes = 128; in = raw; inlen = len;
                slot[0] = T_NONE; slot[1] = slot[2] = slot[3] = 0;
                goto coded;
            }
#if KOLMO_KJPG_BOTH
            if (kz && (jpgz = malloc(kz))) { memcpy(jpgz, alt, kz); jpgn = kz; jpgref = ref; }
#elif defined(KOLMO_KJPG_LOG)
            fprintf(stderr, "kjpg block %u: len %zu kjpg %zu ref %zu general%s\n", i, len, kz, lost ? 0 : ref, lost ? " (lost on the first quarter)" : kjpg_try(ref, len) ? " (codec run)" : "");
#endif
        }
#if KOLMO_KJPG_BOTH
        if (pl.packed && meta_incompressible(raw, len)) { cl = 0; goto coded; }   /* compressed content: stored */
#endif
        if (xfq && len >= (64u << 10)) {
            /* ultra, a FASTQ block: the family coder first, with every thread the block has. It has beaten context
             * mixing on every FASTQ input measured (by 10 to 20%), so when it applies the context-mixing, LZMA2 and
             * block-sorting trials are not run (the frame is unchanged; encoding is about 20 times faster). Blocks under
             * 64 KiB still try both. */
            size_t fz = 0; uint8_t *fq = kf_fastq_compress(raw, len, J->fqthreads, kf_chunk_for(len), KF_BCHUNK, &fz);
            if (fq && fz < len && fz <= J->slot) {
                memcpy(sl, fq, fz); cl = fz; codec = C_FQ; tflag = 0; meta = 0; modes = 64; in = raw; inlen = len;
                slot[0] = T_NONE; slot[1] = slot[2] = slot[3] = 0; free(fq); goto coded;
            }
            free(fq);
        }
        if (pl.fastf && pl.t == T_KG && len) {                            /* level 2, a part for the tensor route */
            cl = kw_route_block(xp, &pl, raw, len, rs, sl, J->slot, codec, level, S);
            if (cl) { codec = C_GRAPH; tflag = 0; meta = 0; modes |= 8; goto coded; }
            slot[0] = T_NONE; slot[1] = slot[2] = slot[3] = 0;               /* did not apply: plain block */
        } else
        if (pl.t == T_KG && len) {                                          /* kolmo graph: the block is a program + leaves */
            /* max, wide table: the column leaves are text, so they take BWT like any text block at max (LZMA2 on the
             * leaves was 3% smaller and ten times slower to encode). Float and decimal arrays too: on float planes
             * BWT is the same size and four to six times faster; on decimal planes LZMA2 is 10 to 12% smaller at 25
             * to 30 times the encode time, 18 KB saved per CPU second where the cost model breaks even at 54 (data kept
             * a year) or 652 (30 days). Integer arrays keep LZMA2 (2 to 9% smaller, small inputs). */
            /* max -l 10 keeps LZMA2 on decimal planes: the smallest output without context mixing, whatever it costs */
            int kgc = codec == R_LZMA && (pl.a || (!(pl.b & 32) && ((pl.b & 16) || ((pl.b & 64) && level < 10)))) ? C_BWT : codec, kgl = kgc != codec ? 9 : level;
            /* hc: zstd 19 over float planes gives the size of zstd 9 (the planes are coded by Huffman or rANS when that
             * is smaller) at up to 16 times the time. Decimal planes keep zstd 19: zstd 12 was 3 to 36% larger. */
            if (codec == R_LZH && level > 9 && !pl.a && !(pl.b & (32 | 64)) && (pl.b & 16)) kgl = 9;
            xp->native_leaf = J->native_leaf; xp->used_native_leaf = 0; xp->used_f2 = 0; xp->used_cmt = 0;
            cl = pl.a ? kg_encode_table(xp, kgc, kgl, raw, len, (uint8_t)pl.a, (uint8_t)pl.b, sl, J->slot)
                      : pl.b & 32 ? kg_encode_img8(xp, kgc, kgl, raw, len, pl.kgw, (unsigned)(pl.b & 15), rs == 0 ? (size_t)pl.c : 0, sl, J->slot)
                      : pl.b & 64 ? kg_encode_dec64(xp, kgc, kgl, raw, len, pl.b & 1 ? 0 : pl.b & 2 ? (pl.kgw / 4) | KG_DEC_F32 : pl.kgw / 8, rs == 0 ? (size_t)pl.c : 0, sl, J->slot)
                      : pl.b & 16 ? kg_encode_float(xp, kgc, kgl, raw, len, pl.b & 15, rs == 0 ? (size_t)pl.c : 0, sl, J->slot)
                      : kg_encode_num(xp, kgc, kgl, raw, len, pl.b, rs == 0 ? (size_t)pl.c : 0, sl, J->slot);
            if (cl && (pl.b & 32) && !pl.a && (codec == R_LZMA || codec == C_CM)) {
                /* 8-bit images under the slow coders: block-sorted leaves are 5 to 10% smaller than LZMA2 leaves on
                 * colour photographs (the residual planes are noise-like, with no matches to find). Both are coded. */
                uint8_t *alt = S->rbuf = grow(S->rbuf, &S->rbcap, J->slot + 4);
                size_t c2 = alt ? kg_encode_img8(xp, C_BWT, 9, raw, len, pl.kgw, (unsigned)(pl.b & 15), rs == 0 ? (size_t)pl.c : 0, alt, J->slot) : 0;
                if (c2 && c2 < cl) { memcpy(sl, alt, c2); cl = c2; }
            }
            if (cl && (pl.b & 32) && !pl.a && codec == C_CM && level != 1 && len < ((size_t)1 << 28)) {
                /* ultra, 8-bit image: context mixing with the image model (the pixel's neighbours as contexts) over
                 * the plain pixels; 12 to 20% smaller than the predictor graph on photographs */
                uint8_t *alt = S->rbuf = grow(S->rbuf, &S->rbcap, J->slot + 4);
                size_t c2 = alt ? cm_compress_img(raw, len, pl.kgw, (unsigned)(pl.b & 15), rs == 0 ? (uint32_t)pl.c : 0, alt, J->slot) : 0;
                if (c2 && c2 < cl) { memcpy(sl, alt, c2); cl = c2; codec = C_CMI; tflag = 0; meta = 0; slot[0] = T_NONE; slot[1] = slot[2] = slot[3] = 0; goto coded; }
            }
            if (cl && (len < (256u << 10) || xp->used_native_leaf)) {      /* small block (or a native leaf, scored on a slice): the block's
                                                                             * own coder on the plain bytes may still be smaller */
                uint8_t *alt = S->rbuf = grow(S->rbuf, &S->rbcap, J->slot + 4);
                size_t pc = alt ? codec_compress(xp, codec, level, raw, len, alt, J->slot) : 0;
                if (pc && pc < cl) cl = 0;
            }
            const int kgfl = (pl.b & 16) && !(pl.b & (32 | 64)) && codec == R_LZMA;   /* max, float planes (0.0.1: see below) */
            if (cl && !pl.a && len >= (256u << 10) && (pl.verify || kgfl || codec == C_CM || ((pl.b & 64) && (codec == R_LZMA || codec == C_BWT)))) {
                /* decimal doubles under the slow coders: the plan was scored with zstd, and on small-integer tables
                 * block sorting or context mixing over the plain bytes can still be smaller. Marked plans (the input
                 * is not one kind of data throughout): this block may be the part the graph does not fit. Both are
                 * coded; the smaller one is kept. */
                uint8_t *alt = S->rbuf = grow(S->rbuf, &S->rbcap, J->slot + 4); int bc = 0; size_t bz = cl;
                if (alt && codec != R_LZH && codec != R_SPEED) {
                    /* the slow coders: block sorting of a slice from the middle tells whether plain coding is within
                     * reach (a slice sorts worse than the block, so the limit is loose); otherwise the graph stands */
                    size_t sn = len < (512u << 10) ? len : (512u << 10), so = ((len - sn) / 2) & ~(size_t)63;
                    /* ultra: every numeric graph block comes here, and context mixing over the plain bytes costs 20
                     * times the graph's time. The slice is coded by the coder in question: a 256 KiB slice under
                     * context mixing (a slice codes worse than the block, so within 10% of the graph's rate is close
                     * enough). Block sorting was the probe before rc3w2 and missed the cases that matter: on 10 MB of
                     * float64 sensor data plain context mixing is 33% smaller than the graph, block sorting is not
                     * within reach (benchmark/rc3w2/twopass/RESULTS.md). */
                    if (codec == C_CM) sn = len < (256u << 10) ? len : (256u << 10), so = ((len - sn) / 2) & ~(size_t)63;
                    /* max, float planes: the plan was scored with the fast probe, and plain KLZMA can be smaller (0.0.1-rc1 holdout:
                     * a 47 MB bf16 weights file was 12.7% larger as a float graph than as one plain KLZMA block). Block
                     * sorting is a poor probe on floats, so the slice is coded by KLZMA itself. */
                    size_t cs = codec == C_CM ? cm_compress_auto(raw + so, sn, alt, J->slot)
                              : codec_compress(xp, kgfl ? R_LZMA : C_BWT, 9, raw + so, sn, alt, J->slot);
                    if (!cs || (double)cs / sn > (codec == C_CM ? 1.10 : 1.35) * (double)cl / len) alt = NULL;
                }
                if (alt && (codec == R_LZH || codec == R_SPEED) && len >= ((size_t)1 << 20)) {
                    /* the fast coders: three 64 KiB slices (start, middle, end) coded plain; the full plain pass costs
                     * as much as the graph, so it runs only when the slices come within 35% of the graph's rate */
                    const size_t sn = 64u << 10; size_t cs = 0;
                    for (int k = 0; k < 3; k++) {
                        size_t z = codec_compress(xp, codec, level, raw + (k == 0 ? 0 : k == 1 ? ((len - sn) / 2) & ~(size_t)63 : len - sn), sn, alt, J->slot);
                        cs += z && z < sn ? z : sn;
                    }
                    if ((double)cs / (double)(3 * sn) > 1.35 * (double)cl / (double)len) alt = NULL;
                }
                size_t a1 = alt ? codec_compress(xp, codec, level, raw, len, alt, J->slot) : 0;
                if (a1 && a1 < bz) { memcpy(sl, alt, a1); bz = a1; bc = codec; }
                size_t a2 = alt && codec == R_LZMA ? codec_compress(xp, C_BWT, 9, raw, len, alt, J->slot) : 0;
                if (a2 && a2 < bz) { memcpy(sl, alt, a2); bz = a2; bc = C_BWT; }
                if (bc) { cl = bz; codec = bc; tflag = 0; meta = 0; slot[0] = T_NONE; slot[1] = slot[2] = slot[3] = 0; goto coded; }
            }
            if (cl) { codec = C_GRAPH; tflag = 0; meta = 0; modes |= 8 | (xp->used_native_leaf ? 32 : 0) | (xp->used_f2 || xp->used_cmt ? 128 : 0); goto coded; }
            slot[0] = T_NONE; slot[1] = slot[2] = slot[3] = 0;               /* did not apply: plain block */
        }
        if (codec == C_CM && tflag == 9) { in = raw; inlen = len; tflag = 0; meta = 0; }                    /* ultra: CM models words itself */
        int l8lz = 0;   /* level 8 (max -l 1), a binary block: KLZMA level 1, because a slice found BWT not 2% smaller */
        /* levels 8-9, a plain block under KOLMO_MAX_SMALL_BLOCK (0 by default: off) that goes to BWT unconditionally:
         * coded both ways, and the smaller kept (no margin, so it is never larger; KLZMA on a tie) */
        const int small_plain = KOLMO_MAX_SMALL_BLOCK > 0 && codec == R_LZMA && !tflag && len < (size_t)KOLMO_MAX_SMALL_BLOCK;
        int small_min = 0;
        if (codec == R_LZMA && level == 1) {   /* level 8: BWT for text, JSON token and log streams; other blocks by a slice */
            /* BWT for every block made -8 larger than -7 on executables and weights (mozilla +2.8%, bf16 +6.2%) and
             * slower to decode than -9. A 512 KiB slice from the middle (blocks of up to 2 MiB: the whole block) is coded
             * both ways, and BWT is kept only where it is at least 2% smaller than KLZMA 1 */
            int textish = tflag == 9 || tflag == 10 || (tflag == 5 && pl.t == T_LOG && pl.a == 1) || (!tflag && looks_text_latin(raw, len));
            if ((!textish && inlen >= (64u << 10)) || small_plain) {   /* blocks of up to 2 MiB are coded both ways whole: a slice of an eighth of them misjudged a 1.2 MB executable and a 135 KB table by 12% */
                uint8_t *alt = S->rbuf = grow(S->rbuf, &S->rbcap, J->slot + 4);
                size_t sn = inlen <= (2u << 20) ? inlen : 512u << 10, so = ((inlen - sn) / 2) & ~(size_t)63;
                size_t sb = alt ? codec_compress(xp, C_BWT, 9, in + so, sn, alt, J->slot - meta) : 0, slz = sb ? codec_compress(xp, R_LZMA, 1, in + so, sn, alt, J->slot - meta) : 0;
                if (sb && slz && (small_plain ? sb >= slz : (uint64_t)sb * 100 > (uint64_t)slz * 98)) l8lz = 1;
            }
            if (!l8lz) { codec = C_BWT; if (tflag == 9) { in = raw; inlen = len; tflag = 0; meta = 0; } }
        }
        else if (codec == R_LZMA && (tflag == 10 || (tflag == 5 && pl.t == T_LOG && pl.a == 1))) codec = C_BWT;            /* max, JSON token streams (minified or one record per line): BWT won over LZMA2 by 10%; coding it first skips the LZMA2 pass */
        else if (codec == R_LZMA && (!tflag || tflag == 9) && looks_text_latin(raw, len)) {   /* max: text to BWT */
            if (small_plain) small_min = 1;   /* a small plain block: KLZMA, then BWT below when it is smaller */
            else { codec = C_BWT; if (tflag == 9) { in = raw; inlen = len; tflag = 0; meta = 0; } }
        }
        else if (KOLMO_ECO_TEXT_BWT && codec == R_ECO && J->default_level && len >= (64u << 10)
                 && (tflag == 10 || (tflag == 5 && pl.t == T_LOG && pl.a == 1))) codec = C_BWT, level = 9;   /* eco, JSON token streams: as max */
        else if (KOLMO_ECO_TEXT_BWT && codec == R_ECO && J->default_level && (!tflag || tflag == 9) && len >= (64u << 10)
                 && !pl.packed && looks_text8(raw, len)) {   /* eco, text: block sorting of the plain bytes (w4: smaller than brotli -11 on
                                               * prose and markup, at 10-20x its encode speed; decodes at block-sorting speed) */
            codec = C_BWT; level = 9; if (tflag == 9) { in = raw; inlen = len; tflag = 0; meta = 0; }
        }
#ifdef KOLMO_FRONTIER
#ifdef KOLMO_FRONTIER_PATCHED_PCM
        if (pl.experimental_pcm && J->default_level) {
            cl = frontier_pcm_encode(raw, len, pl.experimental_pcm, sl, J->slot);
            if (cl) {
                codec = C_PCM; tflag = 0; meta = 0; modes |= 4;
                memset(slot, 0, 4);
            }
        }
#endif
        if (pl.experimental_dna && J->default_level) {
            size_t packed = frontier_dna_encode(raw, len, tbuf, J->B + TSLACK);
            if (packed) {
                cl = frontier_runs_encode(tbuf, packed, sl, J->slot);
                if (cl) codec = C_DNA_RUNS;
                else {
                    cl = frontier_prefix_encode(tbuf, packed, sl, J->slot);
                    if (cl) codec = C_DNA_PREFIX;
                    else { memcpy(sl, tbuf, packed); cl = packed; codec = C_DNA; }
                }
                modes |= 4;
            }
        }
#endif
#ifdef KOLMO_FRONTIER_FAST_PCM
        if (pl.experimental_pcm && J->default_level && codec == R_LZH) level = 1;
#endif
        if (!cl && tflag == 4 && J->columns) {      /* KOLMO_T_COLUMNS: one coded segment per column (flag 13) */
            cl = tblc_compress(xp, codec, level, in, inlen, sl, J->slot);
            if (cl) { tflag = 13; meta = 0; goto coded; }
        }
        /* ultra with threads to spare: the alternative coders start now, beside context mixing (core/trials.c) */
        if (codec == C_CM && level != 1 && !cl && J->fqthreads > 1 && !J->cm_only) {
            const int text = !tflag && looks_text(in, inlen), ak = text ? C_BWT : R_LZMA;
            xtrial_start(&xt[XT_ALT], ak, 9, in, inlen, J->slot - meta, 1);
            if (inlen > (2u << 20) && ak == R_LZMA) xtrial_start(&xt[XT_ALTS], ak, 9, in + (inlen - (1u << 20)) / 2, 1u << 20, J->slot - meta, 1);   /* only LZMA2 is gated by a slice */
            if (in != raw && len >= (64u << 10)) xtrial_start(&xt[XT_A1], C_BWT, 9, raw, len, J->slot, 1);
            if (xfq) xtrial_start(&xt[XT_FQ], C_FQ, 0, raw, len, 0, J->fqthreads - 1);
            if (!text) xtrial_start(&xt[XT_ALTB], C_BWT, 9, in, inlen, J->slot - meta, 1);   /* binary blocks: block sorting too */
        }
        int cmp_used = 0;
        if (!cl && codec == C_CM && pl.cmp && pl.t == T_TP && tflag && inlen == len) {
            /* ultra, a table chosen as columns: one context-mixing model per column, in parallel (codec 25) */
            if (pl.cmpz && rs == 0 && len == pl.cmpn && pl.cmpzn <= J->slot - meta) { memcpy(sl + meta, pl.cmpz, pl.cmpzn); cl = pl.cmpzn; }
            else {
                size_t parts[256]; int np = 0;
                for (int j = 0; j < pl.c + 1; j++) { size_t v = get32(sl + 4 * j); if (v) parts[np++] = v; }
                cl = cmp_compress_model(in, inlen, parts, np, sl + meta, J->slot - meta, J->fqthreads, level == 1 ? 1 : 2);
            }
            cmp_used = cl != 0;
        }
        if (!cl && codec == C_CM && level != 1 && inlen >= CMP_SPLIT_MIN && inlen < ((size_t)1 << 29) && !looks_text(in, inlen)) {
            /* ultra, a large single stream that is not text: two halves, each with its own model at half the table
             * size, coded and decoded in parallel (codec 25), 2x faster both ways. From 32 MiB: the measured cost was
             * 0.14% on 100 MB of binary data, but 0.14 to 2.3% for 5 MB halves (CSV, binary, Silesia osdb); text
             * costs 2.8 to 8.7% and stays whole (benchmark/rc3/xmode/RESULTS.md). */
            size_t parts[2] = {inlen / 2, inlen - inlen / 2};
            cl = cmp_compress_cap(in, inlen, parts, 2, sl + meta, J->slot - meta, J->fqthreads, 0, cm_bits_for(parts[1]) - 1);
            cmp_used = cl != 0;
        }
        int slice_verdict = 0;                        /* max, binary block over 8 MiB: 1 BWT clearly wins, -1 skip BWT */
        if (codec == R_LZMA && !cl && level != 1 && tflag != 8 && tflag != 14 && tflag != 4 && tflag != 5 && inlen > (8u << 20)) {
            /* A slice from the middle, coded both ways (BWT against LZMA2 at its fastest preset), predicts the outcome
             * (see below). Where the slice already shows BWT at most KOLMO_BWT_SKIP_LZMA_PCT (98%) of LZMA2, BWT won on
             * the whole block by more (osdb: slice 0.84, block 0.78; akiyo_cif.y4m: slice 0.976, block 0.904) and the
             * full LZMA2 pass, the slowest step of this mode, is skipped. */
            uint8_t *alt = S->rbuf = grow(S->rbuf, &S->rbcap, J->slot + 4);
            size_t sn = inlen <= (2u << 20) ? inlen : 512u << 10, so = ((inlen - sn) / 2) & ~(size_t)63;
            size_t sb = alt ? codec_compress(xp, C_BWT, 9, in + so, sn, alt, J->slot - meta) : 0, slz = sb ? codec_compress(xp, R_LZMA, 1, in + so, sn, alt, J->slot - meta) : 0;
            if (!sb || !slz || (uint64_t)sb * 100 > (uint64_t)slz * 103) slice_verdict = -1;
            else if ((uint64_t)sb * 100 <= (uint64_t)slz * KOLMO_BWT_SKIP_LZMA_PCT && (uint64_t)slz * 100 <= (uint64_t)sn * KOLMO_BWT_REACH_PCT) { codec = C_BWT; level = 9; slice_verdict = 1; }
        }
        if (!cl) {
            /* the block's own coding: the strong KLZMA parse (composite paths, nice 273) here only, never in a trial or a
             * probe (review40 #93, gate C03-1), and only on x86 code (tflag 8): the one stream type where it gained at
             * least 0.5% (ooffice -0.8%) and never lost. Tables, records and 16-bit images gained under 0.3% and a
             * table lost 4 B (ragged.csv); plain blocks, word, shuffle and log streams gained on most files but lost on
             * some (canterbury.tar +1.07%, bgl-1m +1.25%, 3 KB FASTQ +2.9%), with no cheap feature telling them apart
             * (benchmark/klzma/RESULTS.md) */
            xp->final_coding = tflag == 8;
            cl = codec_compress(xp, codec, level, in, inlen, sl + meta, J->slot - meta); xp->final_coding = 0;
        }
        if (pl.verify && tflag == 1 && pl.t == T_SHUF && cl && len >= (64u << 10)) {   /* marked plan: this block may not suit the shuffle */
            uint8_t *alt = S->rbuf = grow(S->rbuf, &S->rbcap, J->slot + 4);
            size_t a1 = alt ? codec_compress(xp, codec, level, raw, len, alt, J->slot) : 0;
            if (a1 && a1 < cl) { memcpy(sl, alt, a1); cl = a1; in = raw; inlen = len; tflag = 0; meta = 0; slot[0] = T_NONE; slot[1] = slot[2] = slot[3] = 0; cmp_used = 0; }
        }
        if (codec == R_LZMA && cl) {                  /* max, binary block: BWT too, kept only when clearly smaller */
            /* BWT decodes about half as fast as LZMA2 here, so it must pay for that: at least KOLMO_BWT_GAIN_PCT smaller. */
            /* BWT is tried only where it has won in tests: not on x86 or ARM64 code (tflag 14 treated as 8, unmeasured), typed table columns or log token streams (4 to 12% larger), and only when LZMA2 already reaches
             * KOLMO_BWT_REACH_PCT or less (was 35%: on less compressible binary data BWT was 1.5 to 8% larger, but the
             * 3% gain rule below already refuses those; raw video residual planes gained 5-6%) */
            uint8_t *alt = !small_min && (tflag == 8 || tflag == 14 || tflag == 4 || tflag == 5 || (uint64_t)cl * 100 > (uint64_t)inlen * KOLMO_BWT_REACH_PCT) ? NULL : (S->rbuf = grow(S->rbuf, &S->rbcap, J->slot + 4));
            if (slice_verdict < 0 || l8lz) alt = NULL;     /* a slice above already ruled BWT out */
            else if (alt && inlen > (8u << 20) && !slice_verdict) {   /* large blocks only: on small ones the slice costs as much as the attempt */
                /* a short slice from the middle, coded both ways (BWT against LZMA2 at its fastest preset), predicts the
                 * outcome: where BWT won on the whole block the slice ratio was at most 1.02, where it lost by 5% or
                 * more it was 1.04 or higher. Above 1.03 the full attempt is skipped. */
                size_t sn = inlen <= (2u << 20) ? inlen : 512u << 10, so = ((inlen - sn) / 2) & ~(size_t)63;
                size_t sb = codec_compress(xp, C_BWT, 9, in + so, sn, alt, J->slot - meta), slz = sb ? codec_compress(xp, R_LZMA, 1, in + so, sn, alt, J->slot - meta) : 0;
                if (!sb || !slz || (uint64_t)sb * 100 > (uint64_t)slz * 103) alt = NULL;
            }
            size_t c2 = alt ? codec_compress(xp, C_BWT, 9, in, inlen, alt, J->slot - meta) : 0;
            if (c2 && (small_min ? c2 < cl : (uint64_t)c2 * 100 <= (uint64_t)cl * (100 - KOLMO_BWT_GAIN_PCT))) { memcpy(sl + meta, alt, c2); cl = c2; codec = C_BWT; }
        }
        if ((codec == R_LZMA || codec == C_BWT) && J->codec == R_LZMA && cl && in != raw && len >= (64u << 10)) {
            /* max, transformed block: the transform was chosen by its zstd score, and under block sorting or LZMA2 the
             * plain bytes can be smaller (Silesia nci: template tokens 1.53 MB, plain block sorting 1.23 MB). Block
             * sorting of the plain block is tried when a slice from the middle comes within 10% of the transformed
             * block's ratio (25% for text transforms); blocks up to 2 MiB also try plain LZMA2. A plain result must be 3% smaller to be kept. */
            uint8_t *alt = S->rbuf = grow(S->rbuf, &S->rbcap, J->slot + 4);
            int try_bsc = alt != NULL, bc = 0; size_t bz = cl + meta;
            if (alt && len > (2u << 20)) {
                size_t sn = inlen <= (2u << 20) ? inlen : 512u << 10, so = ((len - sn) / 2) & ~(size_t)63, cs = codec_compress(xp, C_BWT, 9, raw + so, sn, alt, J->slot);
                /* a slice sorts worse than the whole block, most of all on repetitive text (nci: slice 5.2%, block 3.7%) */
                const double tol = tflag == 4 || tflag == 5 || tflag == 12 ? 1.25 : 1.10;
                if (!cs || (double)cs / sn > tol * (double)bz / len) try_bsc = 0;
            }
            size_t a1 = try_bsc ? codec_compress(xp, C_BWT, 9, raw, len, alt, J->slot) : 0;
            if (a1 && (uint64_t)a1 * 100 <= (uint64_t)bz * 97) { memcpy(sl, alt, a1); bz = a1; bc = C_BWT; }
            /* plain LZMA2 only where plain block sorting came within 25% of the transformed block */
            size_t a2 = alt && len <= (2u << 20) && a1 && (double)a1 <= 1.25 * (double)(cl + meta) ? codec_compress(xp, R_LZMA, level, raw, len, alt, J->slot) : 0;
            if (a2 && (uint64_t)a2 * 100 <= (uint64_t)(cl + meta) * 97 && a2 < bz) { memcpy(sl, alt, a2); bz = a2; bc = R_LZMA; }
            if (bc) { cl = bz; codec = bc; in = raw; inlen = len; tflag = 0; meta = 0; slot[0] = T_NONE; slot[1] = slot[2] = slot[3] = 0; }
        }
        if (codec == C_CM && level != 1) {            /* ultra: best of context mixing, LZMA2 and (text) BWT per block */
            uint8_t *alt = S->rbuf = grow(S->rbuf, &S->rbcap, J->slot + 4);
            if (alt) {
                int alts[2] = {R_LZMA, C_BWT};
                for (int k = 0; k < 2; k++) {
                    int text = !tflag && looks_text(in, inlen);
                    /* font route parts (J->cm_only): LZMA2 alone, and only where context mixing left more than 30% of the
                     * part (the parts where it won, by 3-5% on the fonts traced; block sorting never won on a font part) */
                    if (J->cm_only && (alts[k] != R_LZMA || (uint64_t)cl * 10 <= (uint64_t)inlen * 3)) continue;
                    if (alts[k] == R_LZMA && text) continue;  /* text: BWT always beat LZMA2 in tests; saves ~25% of the time */
                    int hit;
                    /* large block: LZMA2 (1-2 MB/s, a tenth of CM's time) is coded in full only when a 1 MiB slice from
                     * the middle comes within 25% of CM's rate. Slices are pessimistic: on a table stream (owid-energy)
                     * the slice was 22% worse and the whole block 1% smaller than CM. Block sorting (10-25 MB/s, a few
                     * percent of CM's time) is always coded in full, on binary blocks too: on Silesia osdb its slice
                     * was 11% worse than CM and the whole block 1% smaller (benchmark/rc3/router/RESULTS.md).
                     * The 25% reach applies to transformed streams (tflag), where it was measured; raw blocks keep rc3's
                     * gate (the slice 3% below CM): on raw video residual planes LZMA2 came 13% short and the 25% reach
                     * coded it in full for nothing, +25% -x time at one thread (kvid -m x, akiyo: 83 -> 104 s). */
                    if (cl && inlen > (2u << 20) && alts[k] == R_LZMA) {
                        size_t sn = 1u << 20, so = (inlen - sn) / 2;
                        size_t cs = xtrial_take(&xt[XT_ALTS], alts[k], in + so, sn, &hit);
                        if (!hit) cs = codec_compress(xp, alts[k], 9, in + so, sn, alt, J->slot - meta);
                        if (!cs || (double)cs / sn > (tflag ? 1.25 : 0.97) * (double)cl / inlen) continue;   /* not within reach of CM */
                    }
                    size_t c2 = xtrial_take(&xt[alts[k] == C_BWT && !text ? XT_ALTB : XT_ALT], alts[k], in, inlen, &hit);
                    if (hit) { if (c2) memcpy(alt, xt[alts[k] == C_BWT && !text ? XT_ALTB : XT_ALT].out, c2); }
                    else c2 = codec_compress(xp, alts[k], 9, in, inlen, alt, J->slot - meta);
#if defined(KOLMO_TRACE) || defined(KOLMO_PROF)
                    fprintf(stderr, "len %zu t%d text %d cm %zu alt%d %zu\n", (size_t)inlen, tflag, looks_text(in, inlen), cl, alts[k], c2);
#endif
                    if (c2 && (!cl || c2 < cl)) { memcpy(sl + meta, alt, c2); cl = c2; codec = alts[k]; }
                }
                if (cl && in != raw && len >= (64u << 10)) {
                    /* ultra, transformed block: the transform was chosen by its zstd score, and the plain bytes can be
                     * smaller under the strong coders (a 1 MB image array was larger at ultra than at max). Plain block
                     * sorting is quick; when it comes within 2% of the transformed block, plain context mixing and,
                     * up to 2 MiB, plain LZMA2 are tried as well. The smallest is kept. */
                    int bc = 0, hit; size_t bz = cl + meta, ref = cl + meta;
                    size_t a1 = xtrial_take(&xt[XT_A1], C_BWT, raw, len, &hit);
                    if (hit) { if (a1) memcpy(alt, xt[XT_A1].out, a1); }
                    else a1 = codec_compress(xp, C_BWT, 9, raw, len, alt, J->slot);
                    if (a1 && a1 < bz) { memcpy(sl, alt, a1); bz = a1; bc = C_BWT; }
                    if (a1 && (double)a1 <= 1.02 * (double)ref) {
                        /* plain LZMA2 (up to 2 MiB) beside plain context mixing when a thread is free */
                        xtrial_t *x3 = &xt[XT_A1]; xtrial_free(x3);
                        if (len <= (2u << 20) && J->fqthreads > 1) xtrial_start(x3, R_LZMA, 9, raw, len, J->slot, 1);
                        size_t a2 = codec_compress(xp, C_CM, level, raw, len, alt, J->slot);
                        if (a2 && a2 < bz) { memcpy(sl, alt, a2); bz = a2; bc = C_CM; }
                        size_t a3 = xtrial_take(x3, R_LZMA, raw, len, &hit);
                        if (hit) { if (a3) memcpy(alt, x3->out, a3); }
                        else a3 = len <= (2u << 20) ? codec_compress(xp, R_LZMA, 9, raw, len, alt, J->slot) : 0;
                        if (a3 && a3 < bz) { memcpy(sl, alt, a3); bz = a3; bc = R_LZMA; }
                    }
                    if (bc) { cl = bz; codec = bc; in = raw; inlen = len; tflag = 0; meta = 0; slot[0] = T_NONE; slot[1] = slot[2] = slot[3] = 0; cmp_used = 0; }
                }
                /* GR6+ (codec 26: fields as decisions, column predictors and formulas, CM over 6-bit units) on the
                 * plain block, kept when smaller than the best so far (codecs/gr6.c; benchmark/rc3/gr6/RESULTS.md) */
                if (!J->cm_only && gr6_applies(raw, len)) {
                    size_t g = codec_compress(xp, C_GR6, level, raw, len, alt, J->slot);
                    if (g && (!cl || g < cl + meta)) {
                        memcpy(sl, alt, g); cl = g; codec = C_GR6; in = raw; inlen = len; tflag = 0; meta = 0; modes = 128;
                        slot[0] = T_NONE; slot[1] = slot[2] = slot[3] = 0;
                    }
                }
            }
        }
        /* the payload is still codec 25's when no later trial replaced it (they clear cmp_used or change codec) */
        if (cmp_used && codec == C_CM) { codec = C_CMP; modes |= 128; }
coded:;
#if KOLMO_KJPG_BOTH
        if (jpgz) {                                                   /* measurement builds: both sizes, the smaller kept */
            const size_t cur = cl && cl + meta < len ? cl + meta : len;
            fprintf(stderr, "kjpg block %u: len %zu kjpg %zu ref %zu stock %zu\n", i, len, jpgn, jpgref, cur);
            if (jpgn < cur) {
                memcpy(sl, jpgz, jpgn); cl = jpgn; codec = C_KJPG; tflag = 0; meta = 0; modes = 128;
                slot[0] = T_NONE; slot[1] = slot[2] = slot[3] = 0;
            }
            free(jpgz); jpgz = NULL;
        }
#endif
        if (xfq && codec != C_FQ) {
            /* ultra (not level 1), a block of complete FASTQ records: the family coder (codec 16: layout, names,
             * bases, base exceptions and qualities, each with its own model) when it is smaller than the block as
             * coded above. Anything that is not complete FASTQ fails the split and leaves the block as it is. */
            size_t fz = 0, cur = cl && cl + meta < len ? cl + meta : len; int hit;
            uint8_t *fq = NULL; fz = xtrial_take(&xt[XT_FQ], C_FQ, raw, len, &hit);
            if (hit) { fq = xt[XT_FQ].out; xt[XT_FQ].out = NULL; }
            else fq = kf_fastq_compress(raw, len, J->fqthreads, kf_chunk_for(len), KF_BCHUNK, &fz);
            if (fq && fz < cur && fz <= J->slot) {
                memcpy(sl, fq, fz); cl = fz; codec = C_FQ; tflag = 0; meta = 0; modes = 64;
                slot[0] = T_NONE; slot[1] = slot[2] = slot[3] = 0;
            }
            free(fq);
        }
        if (J->aud_prof >= 0) {                                         /* format 2: audio block (codec 19) */
            const uint64_t fs = 2 * (uint64_t)J->aud_ch, s0 = J->starts[i], s1 = J->starts[i + 1];
            const uint64_t a = s0 > J->aud_off ? s0 : J->aud_off, b = s1 < J->aud_end ? s1 : J->aud_end;
            const uint64_t f0 = a < b ? (a - J->aud_off + fs - 1) / fs : 0, f1 = a < b ? (b - J->aud_off) / fs : 0;
            if (f1 > f0 + 1024) {
                uint8_t *alt = S->rbuf = grow(S->rbuf, &S->rbcap, J->slot + 4);
                size_t cur = cl && cl + meta < len ? cl + meta : len;
                const size_t ho = (size_t)(J->aud_off + f0 * fs - s0); const uint8_t *ain = raw; uint8_t *sw = NULL;
                if (J->aud_be && alt && (sw = malloc(len))) {          /* AIFF: the samples little-endian, as kaud reads them */
                    memcpy(sw, raw, len); aud_swap16(sw + ho, (size_t)(f1 - f0) * (size_t)fs); ain = sw;
                }
                size_t az = alt && (!J->aud_be || sw) ? aud_compress(J->aud_prof, J->aud_ch, ain, len, ho, f1 - f0, alt, J->slot) : 0;
                free(sw);
                if (az && az < cur) {
                    memcpy(sl, alt, az); cl = az; codec = C_AUD; tflag = 0; meta = 0; modes = 128;
                    slot[0] = T_NONE; slot[1] = (uint8_t)J->aud_be; slot[2] = slot[3] = 0;
                }
            }
        }
        if (J->img_on && J->default_level) {                         /* kimg: the block's image pixels (codec 31) */
            const uint64_t s0 = J->starts[i], s1 = J->starts[i + 1];
            const uint64_t p0 = s0 > J->img_off ? s0 : J->img_off, p1 = s1 < J->img_end ? s1 : J->img_end;
            if (p1 > p0 + (64u << 10)) {
                uint8_t *alt = S->rbuf = grow(S->rbuf, &S->rbcap, J->slot + 4);
                size_t cur = cl && cl + meta < len ? cl + meta : len;
                size_t kz = alt ? kimg_compress(raw, len, J->img_w, J->img_ch, (uint32_t)((p0 - J->img_off) % J->img_w), (size_t)(p0 - s0),
                                                (size_t)(p1 - p0), alt, J->slot) : 0;
                if (kz && kz < cur) {
                    memcpy(sl, alt, kz); cl = kz; codec = C_KIMG; tflag = 0; meta = 0; modes = 128;
                    slot[0] = T_NONE; slot[1] = slot[2] = slot[3] = 0;
                }
            }
        }
#ifdef KOLMO_IMPACT
        impact_block(i, xp, S, J->slot, level, raw, len, slot, &codec, &tflag, &meta, &cl, in, inlen);   /* research build only */
#endif
        (void)modes;   /* the format features this block used (once the frame's version); every frame is version 12 */
        for (int k = 0; k < XT_N; k++) xtrial_free(&xt[k]);
        size_t tot = 4 + meta + cl;
        uint8_t *e = J->idx + (size_t)i * IDX;
        if (cl == 0 || cl + meta >= len) {                                  /* store raw */
            codec = C_STORE; tflag = 0; tot = 4 + len;
            static const uint8_t h0[4] = {T_NONE, 0, 0, 0};
            emit_block(J, i, h0, raw, tot);
        } else {
            emit_block(J, i, NULL, slot, tot);
        }
        put32(e, (uint32_t)len); put32(e + 4, (uint32_t)tot);
        if (J->psum) put32(e + 8, codec == C_STORE ? (uint32_t)kolmo_khash64(raw, len, 0x637a6e31u ^ (uint32_t)T_NONE)
                                                   : (uint32_t)kolmo_khash64(slot + 4, tot - 4, 0x637a6e31u ^ get32(slot)));
        else put32(e + 8, blk_sum(raw, len));
        e[12] = codec_wire(xp, codec); e[13] = (uint8_t)tflag; e[14] = e[15] = 0;
        /* what decoding this block will need, from the payload as written (the frame declares the largest) */
        job_note_need(J, codec == C_STORE ? blk_dec_floor(len) : blk_dec_need(codec_wire(xp, codec), tflag, len, slot, tot, KOLMO_MAX_VERSION, J->cm_leaves));   /* the codec as written (native ids) */
        kmem_tls_job = 0; kmem_tls_cap = 0; kmem_tls_raw = 0;
        kmem_release(resv); held = 0;
    }
    if (held) { kmem_tls_job = 0; kmem_tls_cap = 0; kmem_tls_raw = 0; kmem_release(held); }   /* left the loop on an error */
    free(input);
    xp->budget = NULL; xp->threads_max = 0;
    if (atomic_load(&J->err)) {                               /* waiting workers must see the failure */
        pthread_mutex_lock(&J->wmu); if (J->wcv_ready) pthread_cond_broadcast(&J->wcv); pthread_mutex_unlock(&J->wmu);
    }
    kolmo_budget_give(J->bud, J->fqthreads);                  /* no block left: this worker's threads help the others */
    kmem_tls_cmmap = cmm0;
    tls_end(S);
    return NULL;
}
