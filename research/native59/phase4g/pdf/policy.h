/* SPDX-License-Identifier: Apache-2.0
 * Included in a scratch copy of the pinned PDF encoder, before forward(). */
#define REPEAT_WAYS 2
#define TRACE_COMPARE(n) do { meters.compares++; meters.compare_bound += (n); } while (0)
#define TRACE_HIT() (++meters.exact_hits)
#define TRACE_STORE(length) ((void)0)
#include "../../phase4cdef/pdf-repeat/cache.h"

/* Remember one successful reconstruction before font transforms. Copy the
 * diff, never a pointer into a recipe that might grow. The work increment
 * includes the failed setting search that preceded this success. */
typedef struct {
    size_t q, used, un, dn;
    uint32_t kinds;
    uint64_t charge;
    uint8_t data[256];
} diff_slot;
typedef struct {
    repeat_cache settings;
    diff_slot last;
    size_t first_i;
} policy_state;

static int reuse_diff(diff_slot *r, const uint8_t *in, size_t q, size_t used,
                      size_t un, uint32_t kinds, uint64_t room,
                      pd_set *set, uint64_t *work) {
    if (!r->dn || r->dn > room || used != r->used || un != r->un || kinds != r->kinds)
        return 0;
    TRACE_COMPARE(used);
    if (memcmp(in + r->q, in + q, used)) return 0;
    *set = (pd_set){ .kind=PDFD_KIND_REFLATE, .dn=r->dn, .diff=r->data };
    *work += r->charge;
    meters.diff_hits++;
    return 1;
}

/* A conservative lexical subset, not a PDF parser. Neither length fallback
 * nor finding a Flate name somewhere inside a filter array is sufficient. */
static int direct_flate(const uint8_t *in, size_t n, size_t i, size_t q, size_t used) {
    static const char marker[] = "/Filter /FlateDecode";
    size_t dn, declared, found = 0;
    const uint8_t *d = stream_dict(in, i, &dn);
    if (!t1_dict_num(d, dn, "/Length", &declared) || declared != used ||
        stream_len(in, n, q, d, dn) != used) return 0;
    for (size_t j = 0; j + 7 <= dn; j++) {
        if (memcmp(d + j, "/Filter", 7)) continue;
        if (j + sizeof marker > dn || memcmp(d + j, marker, sizeof marker - 1) ||
            !strchr(" \r\n\t>", d[j + sizeof marker - 1])) return 0;
        found++;
    }
    return found == 1;
}

/* Require the second stream to be terminal. Even a bogus later stream
 * marker vetoes the swap. The surrounding endstream follows the data. */
static int terminal(const uint8_t *in, size_t n, size_t end) {
    if (end < n && in[end] == '\r') end++;
    if (end < n && in[end] == '\n') end++;
    if (n - end < 9 || memcmp(in + end, "endstream", 9)) return 0;
    for (size_t j=end+9; n-j >= 6; j++)
        if (in[j] == 's' && !memcmp(in+j, "stream", 6)) return 0;
    return 1;
}

static int can_swap(const policy_state *state, const kolmo_pdfd_stats *st,
                    const kolmo_pdfd_opts *opt, const uint8_t *in, size_t n,
                    size_t i, size_t q, size_t used, const uint8_t *u, size_t un,
                    size_t pos, size_t body_cap, uint64_t limit) {
    if (n > UINT32_MAX || limit <= n || opt->trial || opt->min_comp != 1024 ||
        (opt->kinds && opt->kinds != PDFD_K_ALL) || st->streams != 2 ||
        st->rebuilt != 1 || st->reflated || st->type1 || st->fonts ||
        st->jpeg_seen || st->lzw_seen || st->deflate_bytes * 8 >= n ||
        used * UINT64_C(8) < n || used < opt->min_comp || un > limit ||
        n - used > limit - un || n - used > body_cap || un > body_cap - (n - used))
        return 0;
    if (policy == HALF && un > (limit - n) / 2) return 0;
    size_t back = i < 2048 ? i : 2048, l1, l2;
    if (t1_detect(in + i - back, back, u, un, &l1, &l2) ||
        (opt->codecs && opt->codecs->font_sniff && opt->codecs->font_sniff(u, un))) return 0;
    if (!terminal(in, n, q + used) ||
        !direct_flate(in, n, state->first_i, pos - st->deflate_bytes, st->deflate_bytes) ||
        !direct_flate(in, n, i, q, used)) return 0;
    kolmo_pdfd_kinds ck;
    meters.extra_census++;
    kolmo_pdfd_census(in, n, opt->min_comp, NULL, &ck);
    return ck.streams == 2 && ck.flate == st->deflate_bytes + used;
}

/* Optional extension for streams such as Z_SYNC_FLUSH. One bounded
 * attempt after exact settings failed. Caller frees *diff even on veto. */
static int terminal_diff(const uint8_t *p, size_t used, const uint8_t *u,
                         size_t un, size_t gap, uint64_t room, size_t capacity,
                         uint8_t **diff, pd_set *set) {
    if (!un || un > (2u << 20) || used / 2 > un + 2048) return 0;
    krf_opts ko = {.max_raw=un};
    size_t rawn = 0, dn = 0, ku = 0;
    uint8_t *raw = NULL;
    meters.krf_calls++;
    if (kolmo_reflate_zlib_analyse(p, used, &ko, &raw, &rawn, diff, &dn, &ku, NULL) != KRF_OK)
        return 0;
    int ok = ku == used && rawn == un && !memcmp(raw, u, un) &&
             dn <= sizeof(((diff_slot *)0)->data) && dn <= room;
    free(raw);
    if (!ok) return 0;
    *set = (pd_set){.kind=PDFD_KIND_REFLATE, .diff=*diff, .dn=dn};
    return record_len(gap, un, set) <= capacity;
}
