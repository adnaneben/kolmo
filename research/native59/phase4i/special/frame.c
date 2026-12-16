/* SPDX-License-Identifier: Apache-2.0
 * One API call per encode process. Only the separate stock build can read. */
#ifdef __APPLE__
#include <pthread/qos.h>
#endif
#include "kolmo.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "%d %s\n", __LINE__, #x); exit(1); } } while (0)
#define FIELD(k, v) printf(#k " %" PRIu64 "\n", (uint64_t)(v))

static uint8_t *read_all(const char *path, size_t *size) {
    FILE *fp = fopen(path, "rb");
    REQUIRE(fp && !fseek(fp, 0, SEEK_END));
    long n = ftell(fp);
    REQUIRE(n > 0 && n <= (16 << 20) && !fseek(fp, 0, SEEK_SET));
    *size = (size_t)n;
    uint8_t *data = malloc(*size);
    REQUIRE(data && fread(data, 1, *size, fp) == *size && !fclose(fp));
    return data;
}

#ifndef SPECIAL
static void recover(const uint8_t *s, size_t n, const char *path, const kolmo_params *p) {
    size_t z;
    uint8_t *frame = read_all(path, &z);
    int64_t need = kolmo_decode_memory(frame, z);
    REQUIRE(z >= 52 && need > 1 && (uint64_t)need <= p->mem_limit);
    uint8_t *out = malloc(n + 1);
    REQUIRE(out);
    out[n] = 0xb5;
    kolmo_decode_limits lim = {.max_output_bytes=n, .max_memory=(uint64_t)need};
    REQUIRE(kolmo_decompress_limited(frame, z, out, n, p->threads, &lim) == (int64_t)n);
    REQUIRE(!memcmp(out, s, n) && out[n] == 0xb5);
    out[n - 1] = 0x71;
    REQUIRE(kolmo_decompress_limited(frame, z, out, n-1, p->threads, &lim) == KOLMO_ERR_DSTSIZE);
    REQUIRE(out[n - 1] == 0x71 && out[n] == 0xb5);
    lim.max_memory--;
    REQUIRE(kolmo_decompress_limited(frame, z, out, n, p->threads, &lim) == KOLMO_ERR_MEMORY);
    lim.max_memory++;
    REQUIRE(kolmo_decompress_limited(frame, z-1, out, n, p->threads, &lim) < 0);
    frame[28] ^= 1;
    REQUIRE(kolmo_decompress_limited(frame, z, out, n, p->threads, &lim) < 0);
    REQUIRE(out[n] == 0xb5);
    FIELD(declared, need);
    free(out);
    free(frame);
}
#else
static void report(void) {
    FIELD(scans, meters.scans);
    FIELD(extra_census, meters.extra_census);
    FIELD(blocked, meters.skipped_layout);
    FIELD(attempts, meters.attempts);
    FIELD(swaps, meters.swaps);
    FIELD(searches, meters.calls);
    FIELD(trials, meters.trials);
    FIELD(krf_calls, meters.krf_calls);
    FIELD(work_charge, meters.work);
    FIELD(inflations, meters.inflated_streams);
    FIELD(inflated, meters.inflated_bytes);
    FIELD(writer_capacity, meters.allocated);
    FIELD(pdx, meters.pdx);
    FIELD(inverse_scratch, meters.scratch);
    FIELD(rebuilt, meters.st.rebuilt);
    FIELD(stored, meters.st.deflate_bytes);
    FIELD(diff, meters.st.diff_bytes);
    FIELD(budget, admission.budget);
    FIELD(minimum, admission.minimum);
    FIELD(proposed, admission.proposed);
    FIELD(pre_search, admission.before_search);
    FIELD(pre_diff, admission.before_diff);
    FIELD(post_proof, admission.after_proof);
    FIELD(requests, speculative.calls);
    FIELD(request_bytes, speculative.bytes);
    FIELD(largest, speculative.largest);
    FIELD(refused, speculative.refused);
}
#endif

int main(int argc, char **argv) {
#ifdef __APPLE__
    REQUIRE(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND, 0) && qos_class_self() == QOS_CLASS_BACKGROUND);
#endif
    REQUIRE(argc == 8);
    size_t n;
    uint8_t *s = read_all(argv[1], &n);
    kolmo_params q = {.threads=atoi(argv[5]), .mem_limit=strtoull(argv[4], NULL, 10)};
    REQUIRE(!kolmo_params_for_level(10, &q));
#ifdef SPECIAL
    q.transforms |= KOLMO_T_REBUILD;
    arm = atoi(argv[6]);
    REQUIRE(arm >= FIRST_FIT && arm <= ADMIT);
    policy = arm == FIRST_FIT ? FIRST : PROVED;
    speculative.fail_first = atoi(argv[7]);
#else
    if (!strcmp(argv[3], "read")) {
        recover(s, n, argv[2], &q);
        free(s);
        return 0;
    }
    if (atoi(argv[6])) q.transforms |= KOLMO_T_REBUILD;
#endif
    REQUIRE(!strcmp(argv[3], "encode"));
    size_t cap = kolmo_bound(n, &q);
    uint8_t *out = malloc(cap);
    REQUIRE(out);
    int64_t z = kolmo_compress(s, n, out, cap, &q);
    REQUIRE(z >= 52 && (uint64_t)z <= cap);
    FILE *fp = fopen(argv[2], "wb");
    REQUIRE(fp && fwrite(out, 1, (size_t)z, fp) == (size_t)z && !fclose(fp));
#ifdef SPECIAL
    report();
#endif
    free(out);
    free(s);
    return 0;
}
