/* PackBits: decoding and exact rebuild (kpackbits.h). */
#include "algo/kpackbits.h"
#include <stdlib.h>
#include <string.h>

static size_t run_at(const uint8_t *p, size_t i, size_t n) {
    size_t r = 1; while (i + r < n && r < 128 && p[i + r] == p[i]) r++; return r;
}
/* the next header of the reference encoder with minimum run m at raw[i..n); *adv: bytes it covers */
static uint8_t ref_next(const uint8_t *raw, size_t i, size_t n, int m, size_t *adv) {
    size_t r = run_at(raw, i, n);
    if (r >= (size_t)m) { *adv = r; return (uint8_t)(257 - r); }
    size_t j = i;
    while (j < n && j - i < 128) { if (run_at(raw, j, n) >= (size_t)m) break; j++; }
    *adv = j - i; return (uint8_t)(j - i - 1);
}
static int hdr_push(kpb_params *p, uint8_t h) {
    if (p->nhdr == p->cap) {
        size_t c = p->cap ? 2 * p->cap : 256; uint8_t *q = realloc(p->hdr, c); if (!q) return -2;
        p->hdr = q; p->cap = c;
    }
    p->hdr[p->nhdr++] = h; return 0;
}

int kpb_analyse_seg(const uint8_t *in, size_t n, size_t max_out, uint8_t **raw, size_t *rawn, kpb_params *p) {
    size_t start = *rawn, h0 = p->nhdr, i = 0;
    while (i < n) {
        uint8_t h = in[i++]; size_t k;
        if (h < 128) k = (size_t)h + 1; else if (h > 128) k = 257 - (size_t)h; else k = 0;
        if (h < 128 && k > n - i) return -1;
        if (h > 128 && i >= n) return -1;
        if (k > max_out - *rawn) return -3;
        uint8_t *q = realloc(*raw, *rawn + k ? *rawn + k : 1); if (!q) return -2; *raw = q;
        if (h < 128) { memcpy(*raw + *rawn, in + i, k); i += k; }
        else if (h > 128) { memset(*raw + *rawn, in[i], k); i++; }
        *rawn += k;
        if (hdr_push(p, h)) return -2;
    }
    /* do the reference encoders give the same headers for this segment? */
    for (int m = KPB_RUN2; m <= KPB_RUN3; m++) {
        if (!(p->ok & (1u << m))) continue;
        size_t pos = start, hi = h0; int same = 1;
        while (pos < *rawn) {
            size_t adv; uint8_t h = ref_next(*raw, pos, *rawn, m, &adv);
            if (hi >= p->nhdr || p->hdr[hi] != h) { same = 0; break; }
            hi++; pos += adv;
        }
        if (!same || hi != p->nhdr) p->ok &= ~(1u << m);
    }
    return 0;
}
void kpb_finish(kpb_params *p) {
    p->mode = KPB_EXPLICIT;
    for (int m = KPB_RUN3; m >= KPB_RUN2; m--) if (p->ok & (1u << m)) { p->mode = (uint8_t)m; break; }
    if (p->mode != KPB_EXPLICIT) { free(p->hdr); p->hdr = NULL; p->nhdr = p->cap = 0; }
}

static int out_put(size_t max, uint8_t **out, size_t *outn, size_t *cap, const uint8_t *s, size_t k, int fill, uint8_t v) {
    if (max && k > max - (*outn < max ? *outn : max)) return -1;   /* past the caller's limit (kpb_params.max_out) */
    if (*outn + k > *cap) {
        size_t c = *cap ? *cap : 4096; while (c < *outn + k) c *= 2;
        if (max && c > max) c = max;
        uint8_t *q = realloc(*out, c); if (!q) return -2; *out = q; *cap = c;
    }
    if (!k) return 0;
    if (fill) memset(*out + *outn, v, k); else memcpy(*out + *outn, s, k);
    *outn += k; return 0;
}
int kpb_encode_seg(const uint8_t *raw, size_t n, const kpb_params *p, size_t *hpos, uint8_t **out, size_t *outn, size_t *cap) {
    size_t i = 0; int e;
    if (p->mode == KPB_RUN2 || p->mode == KPB_RUN3) {
        while (i < n) {
            size_t adv; uint8_t h = ref_next(raw, i, n, p->mode, &adv);
            if ((e = out_put(p->max_out, out, outn, cap, &h, 1, 0, 0))) return e;
            if (h < 128) { if ((e = out_put(p->max_out, out, outn, cap, raw + i, adv, 0, 0))) return e; }
            else if ((e = out_put(p->max_out, out, outn, cap, raw + i, 1, 0, 0))) return e;
            i += adv;
        }
        return 0;
    }
    if (p->mode != KPB_EXPLICIT) return -1;
    /* the headers of this segment, until its bytes are covered (no-op headers after them belong to the next one) */
    while (i < n) {
        if (*hpos >= p->nhdr) return -1;
        uint8_t h = p->hdr[(*hpos)++];
        if ((e = out_put(p->max_out, out, outn, cap, &h, 1, 0, 0))) return e;
        if (h < 128) {
            size_t k = (size_t)h + 1; if (k > n - i) return -1;
            if ((e = out_put(p->max_out, out, outn, cap, raw + i, k, 0, 0))) return e; i += k;
        } else if (h > 128) {
            size_t k = 257 - (size_t)h; if (k > n - i) return -1;
            for (size_t q = 1; q < k; q++) if (raw[i + q] != raw[i]) return -1;
            if ((e = out_put(p->max_out, out, outn, cap, raw + i, 1, 0, 0))) return e; i += k;
        }
    }
    return 0;
}

static size_t uv_len(uint64_t v) { size_t k = 1; while (v >>= 7) k++; return k; }
static size_t uv_put(uint8_t *w, uint64_t v) { size_t k = 0; while (v >= 128) { w[k++] = (uint8_t)(v | 128); v >>= 7; } w[k++] = (uint8_t)v; return k; }
static int uv_get(const uint8_t *r, size_t n, size_t *pos, uint64_t *v) {
    uint64_t x = 0; int sh = 0;
    for (;;) {
        if (*pos >= n || sh > 63) return -1;
        uint8_t b = r[(*pos)++];
        if (sh == 63 && b > 1) return -1;
        x |= (uint64_t)(b & 127) << sh;
        if (!(b & 128)) { if (b == 0 && sh) return -1; *v = x; return 0; }
        sh += 7;
    }
}
size_t kpb_params_size(const kpb_params *p) { return 1 + (p->mode == KPB_EXPLICIT ? uv_len(p->nhdr) + p->nhdr : 0); }
size_t kpb_params_put(uint8_t *w, const kpb_params *p) {
    size_t k = 0; w[k++] = p->mode;
    if (p->mode == KPB_EXPLICIT) { k += uv_put(w + k, p->nhdr); if (p->nhdr) memcpy(w + k, p->hdr, p->nhdr); k += p->nhdr; }
    return k;
}
int kpb_params_get(const uint8_t *r, size_t n, size_t *pos, kpb_params *p) {
    memset(p, 0, sizeof *p);
    if (*pos >= n) return -1;
    p->mode = r[(*pos)++];
    if (p->mode == KPB_RUN2 || p->mode == KPB_RUN3) return 0;
    if (p->mode != KPB_EXPLICIT) return -1;
    uint64_t c; if (uv_get(r, n, pos, &c) || c > n - *pos) return -1;
    p->nhdr = p->cap = (size_t)c;
    if (c) { if (!(p->hdr = malloc((size_t)c))) return -1; memcpy(p->hdr, r + *pos, (size_t)c); *pos += (size_t)c; }
    return 0;
}
void kpb_params_free(kpb_params *p) { free(p->hdr); p->hdr = NULL; p->nhdr = p->cap = 0; }
