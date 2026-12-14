/* SPDX-License-Identifier: Apache-2.0
 * Isolated #150 planner for automatic N4 frames. Include Kolmo's kmem_code
 * and kmem_declared first. Cap is resolved by the caller, zero means zero.
 * Each concurrent slot reserves a whole raw block and a maximum-size frame,
 * with separate 8-byte-aligned slots. No overlap between encode and decode.
 * Supply the aggregate crew, stacks, allocator and outer I/O charges for
 * each direction. The format cannot depend on the size of a runtime crew. */
#ifndef N4_ADMISSION_H
#define N4_ADMISSION_H
#include "parallel.h"

enum p4_policy { P4_PLAIN, P4_SAMPLED, P4_TWO_ATTEMPTS };
struct p4_budget {
    uint64_t enc_arena, dec_arena, enc_peak, dec_peak, declared, required;
    uint8_t code;
};

static int p4_total(uint64_t arena, uint64_t io, uint64_t slots,
                    uint64_t extra, uint64_t *total) {
    if (!slots || io>UINT64_MAX-7 || arena>UINT64_MAX-io-7) return -1;
    uint64_t stride=(arena+io+7)&~UINT64_C(7);
    if (!stride || slots>(UINT64_MAX-extra)/stride) return -1;
    *total=extra+slots*stride;
    return 0;
}

/* 0 admits, 1 declines a valid plan, -1 refuses an invalid bound.
 * Calculate with the largest live block in the selected schedule. Set
 * decoder slots to the fixed minimum schedule represented by the frame,
 * independently of the runtime encode parallelism. */
static int p4_admit(size_t n, enum p4_policy policy,
                    uint64_t enc_slots, uint64_t dec_slots,
                    uint64_t enc_extra, uint64_t dec_extra,
                    uint64_t cap, struct p4_budget *out) {
    if (!out) return -1;
    *out=(struct p4_budget){0};
    if (n>P3_LIMIT || (unsigned)policy>P4_TWO_ATTEMPTS) return -1;
    struct p4_budget b={0};
    b.enc_arena=policy==P4_TWO_ATTEMPTS?p4_compare_bytes(n):p3_auto_enc_bytes(n);
    b.dec_arena=policy==P4_SAMPLED?p3_sampled_dec_bytes(n):p3_auto_dec_bytes(n);
    uint64_t io=2*(uint64_t)n+P3_HEADER;
    if (b.enc_arena==SIZE_MAX || b.dec_arena==SIZE_MAX ||
        p4_total(b.enc_arena,io,enc_slots,enc_extra,&b.enc_peak) ||
        p4_total(b.dec_arena,io,dec_slots,dec_extra,&b.dec_peak)) return -1;
    b.code=kmem_code(b.dec_peak);
    b.declared=kmem_declared(b.code);
    if (b.declared<b.dec_peak) return -1; /* saturated code */
    b.required=b.enc_peak>b.declared?b.enc_peak:b.declared;
    *out=b;
    return b.required>cap;
}
#endif
