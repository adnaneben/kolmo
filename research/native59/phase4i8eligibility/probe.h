/* SPDX-License-Identifier: Apache-2.0
 * Stock-only observer. It has no fallback call and never writes codec state.
 */
#define ELIG_WRAP_FIELDS(X) \
    X(policy_zero) X(no_reentry) X(preset_8) X(size_min) X(size_max) X(rebuild_off)
#define ELIG_JOB_FIELDS(X) \
    X(outer_armed) X(source_is_outer) X(length_is_outer) X(single_segment) \
    X(single_block) X(plain_segment) X(buffer_input) X(buffer_output) \
    X(initial_lzma) X(internal_level_1) X(columns_off)
#define ELIG_BLOCK_FIELDS(X) \
    X(job_armed) X(body_called) X(body_bwt) X(body_input_raw) X(body_input_full) \
    X(final_bwt) X(no_net_bwt_body) X(no_metadata) X(no_transform_flag) \
    X(final_input_raw) X(final_input_full) X(plain_or_word_plan) X(no_mp3) \
    X(no_image) X(no_audio) X(estimate_under_ceiling) X(estimate_under_reservation) \
    X(allowance_at_least_16) X(decode_cap_explicit) X(decode_need_under_cap)
#define ELIG_FACT_FIELDS(X) \
    X(raw) X(plan) X(body_codec) X(body_input) X(body_output) X(final_codec) \
    X(final_input) X(final_body) X(metadata) X(transform_flag) X(stock_store) \
    X(reservation) X(estimate) X(slot) X(allowance) X(decode_cap) X(decode_need)
#define DECLARE_FIELD(name) int64_t name;
struct elig_wrapper { ELIG_WRAP_FIELDS(DECLARE_FIELD) };
struct elig_job { ELIG_JOB_FIELDS(DECLARE_FIELD) };
struct elig_block { ELIG_BLOCK_FIELDS(DECLARE_FIELD) };
struct elig_facts { ELIG_FACT_FIELDS(DECLARE_FIELD) };
#undef DECLARE_FIELD
#define FIELD_NAME(name) #name,
static const char *const elig_wrapper_keys[] = {ELIG_WRAP_FIELDS(FIELD_NAME)};
static const char *const elig_job_keys[] = {ELIG_JOB_FIELDS(FIELD_NAME)};
static const char *const elig_block_keys[] = {ELIG_BLOCK_FIELDS(FIELD_NAME)};
static const char *const elig_fact_keys[] = {ELIG_FACT_FIELDS(FIELD_NAME)};
#undef FIELD_NAME

enum { ELIG_MAX_BLOCKS = 128 };
struct elig_probe {
    struct elig_wrapper wrapper;
    struct elig_job job;
    struct elig_block block[ELIG_MAX_BLOCKS];
    struct elig_facts facts[ELIG_MAX_BLOCKS];
    unsigned job_seen, block_count;
};
struct elig_body {
    int codec, raw_pointer;
    size_t input_size, output_size;
};

static _Thread_local struct elig_probe elig_probe;
static _Thread_local const uint8_t *elig_request;
static _Thread_local size_t elig_length;
static _Thread_local int elig_armed;

unsigned l8_eligibility_count(unsigned stage) {
    switch (stage) {
        case 0: return 1;
        case 1: return elig_probe.job_seen;
        case 2: case 3: return elig_probe.block_count;
        default: return 0;
    }
}

#define ELIG_GET_CASE(stage, keys, records) \
    case stage: \
        if (index < sizeof(keys) / sizeof((keys)[0]) && block < l8_eligibility_count(stage)) { \
            int64_t value; \
            memcpy(&value, (const uint8_t *)&(records) + index * sizeof(value), sizeof(value)); \
            return value; \
        } \
        break

int64_t l8_eligibility_value(unsigned stage, unsigned block, unsigned index) {
    if (block >= ELIG_MAX_BLOCKS) return INT64_MIN;
    switch (stage) {
        ELIG_GET_CASE(0, elig_wrapper_keys, elig_probe.wrapper);
        ELIG_GET_CASE(1, elig_job_keys, elig_probe.job);
        ELIG_GET_CASE(2, elig_block_keys, elig_probe.block[block]);
        ELIG_GET_CASE(3, elig_fact_keys, elig_probe.facts[block]);
    }
    return INT64_MIN;
}
#undef ELIG_GET_CASE

const char *l8_eligibility_key(unsigned stage, unsigned index) {
    switch (stage) {
        case 0: return index < sizeof(elig_wrapper_keys) / sizeof(*elig_wrapper_keys) ? elig_wrapper_keys[index] : NULL;
        case 1: return index < sizeof(elig_job_keys) / sizeof(*elig_job_keys) ? elig_job_keys[index] : NULL;
        case 2: return index < sizeof(elig_block_keys) / sizeof(*elig_block_keys) ? elig_block_keys[index] : NULL;
        case 3: return index < sizeof(elig_fact_keys) / sizeof(*elig_fact_keys) ? elig_fact_keys[index] : NULL;
        default: return NULL;
    }
}

static struct elig_probe *elig_job_begin(const uint8_t *src, size_t n, unsigned nseg,
                                         unsigned nb, unsigned kind, int input_fd, int output_fd,
                                         int codec, int level, int columns, unsigned data_kind) {
    if (!elig_request || src != elig_request || n != elig_length) return NULL;
    elig_probe.job_seen = 1;
    elig_probe.job = (struct elig_job){
        .outer_armed = elig_armed, .source_is_outer = elig_armed && src == elig_request,
        .length_is_outer = elig_armed && n == elig_length, .single_segment = nseg == 1,
        .single_block = nb == 1, .plain_segment = kind == data_kind,
        .buffer_input = input_fd < 0, .buffer_output = output_fd == -1,
        .initial_lzma = codec == R_LZMA, .internal_level_1 = level == 1, .columns_off = !columns,
    };
    return &elig_probe;
}

static void elig_block_end(struct elig_probe *probe, unsigned index, struct elig_body body,
                           size_t n, const uint8_t *in, const uint8_t *raw, size_t inlen,
                           int codec, size_t cl, size_t meta, int tflag, int plan, int mp3,
                           int image, int audio_profile, uint64_t reservation, size_t slot, uint64_t cap) {
    if (!probe) return;
    if (index >= ELIG_MAX_BLOCKS) { probe->block_count = index + 1; return; }
    if (probe->block_count <= index) probe->block_count = index + 1;
    struct elig_job j = probe->job;
    const uint64_t estimate = kmem_enc_codec(R_LZMA, 1, n);
    const size_t margin = (n + HDR + IDX + 4 + 49) / 50;
    const size_t allowed = n > margin ? n - margin : 0;
    const size_t limit = allowed < slot ? allowed : slot;
    const uint64_t need = kmem_buffers(n) + kmem_pow2_dict(n + TBL_SLACK(n)) + 2 * KMEM_MIB;
    probe->block[index] = (struct elig_block){
        .job_armed = j.outer_armed && j.source_is_outer && j.length_is_outer && j.single_segment &&
                     j.single_block && j.plain_segment && j.buffer_input && j.buffer_output &&
                     j.initial_lzma && j.internal_level_1 && j.columns_off,
        .body_called = body.codec >= 0, .body_bwt = body.codec == C_BWT, .body_input_raw = body.raw_pointer,
        .body_input_full = body.input_size == n, .final_bwt = codec == C_BWT,
        .no_net_bwt_body = cl == 0 || cl >= n, .no_metadata = meta == 0, .no_transform_flag = tflag == 0,
        .final_input_raw = in == raw, .final_input_full = inlen == n,
        .plain_or_word_plan = plan == T_NONE || plan == T_WORD, .no_mp3 = !mp3,
        .no_image = !image, .no_audio = audio_profile < 0,
        .estimate_under_ceiling = estimate <= (5ULL << 20), .estimate_under_reservation = estimate <= reservation,
        .allowance_at_least_16 = limit >= 16, .decode_cap_explicit = cap != 0, .decode_need_under_cap = need <= cap,
    };
    probe->facts[index] = (struct elig_facts){
        .raw = n, .plan = plan, .body_codec = body.codec, .body_input = body.input_size,
        .body_output = body.output_size, .final_codec = codec, .final_input = inlen, .final_body = cl,
        .metadata = meta, .transform_flag = tflag, .stock_store = cl == 0 || cl + meta >= n,
        .reservation = reservation, .estimate = estimate, .slot = slot, .allowance = limit,
        .decode_cap = cap, .decode_need = need,
    };
}
