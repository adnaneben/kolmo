/* SPDX-License-Identifier: Apache-2.0
 * Private selection overlay. The stock block writer and readers own the wire.
 */
struct store_receipt {
    uint64_t attempted, raw, bwt_size, allowance, coded, memory, selected;
};

static _Thread_local struct store_receipt store_counters;
static _Thread_local const uint8_t *store_outer;
static _Thread_local size_t store_outer_size;

uint64_t l8_store_stat(unsigned i) {
    switch (i) {
        case 0: return store_counters.attempted;
        case 1: return store_counters.raw;
        case 2: return store_counters.bwt_size;
        case 3: return store_counters.allowance;
        case 4: return store_counters.coded;
        case 5: return store_counters.memory;
        case 6: return store_counters.selected;
        default: return 0;
    }
}

static size_t l8_store_trial(struct store_receipt *receipt, const uint8_t *raw,
                             size_t n, uint8_t *body, size_t slot, size_t bwt_size,
                             uint64_t reservation, uint64_t decode_cap) {
    const uint64_t estimate = kmem_enc_codec(R_LZMA, 1, n);
    if (estimate > (5ULL << 20) || estimate > reservation) return 0;
    const size_t frame_overhead = HDR + IDX + 4;
    const size_t margin = (n + frame_overhead + 49) / 50;
    const size_t limit = n - margin < slot ? n - margin : slot;
    /* C_KLZMA's declared footprint depends on n, not its coded bytes. */
    const uint64_t need = kmem_buffers(n) + kmem_pow2_dict(n + TBL_SLACK(n)) + 2 * KMEM_MIB;
    if (limit < 16 || !decode_cap || need > decode_cap) return 0;

    const size_t z = kolmo_klzma_compress(raw, n, body, limit, 1);
    const int selected = z && z <= limit;
    *receipt = (struct store_receipt){1, n, bwt_size, limit, z, estimate, selected};
    return selected ? z : 0;
}
