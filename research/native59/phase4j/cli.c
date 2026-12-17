/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-17: new file, not Codex code (lane B). Command-line adapter for phase4j's frame, the same as the
 * bench adapter bench/wrappers/p4b1.c (Claude, 2026-12-17) except for the default policy and the name:
 *  - default policy B4_TRIAL (6, the block mode chosen by trial); KW_POLICY=0..6 selects any policy;
 *  - messages say "p4j" (lane A's binary used p4b1.c unchanged and printed "p4b1").
 * It uses the coordinator's command-line shell kwrap.h (bench/wrappers/, passed with -I): stored fallback,
 * files above 128 MiB as independent segments, `c|d IN OUT`, KW_THREADS=N (bytes do not depend on N).
 * Build: see build.sh, target cli. */
#include "frame.h"
#define KW_NAME "p4j"
#define KW_SEG_MAX ((size_t)B4_MAX)
#include "kwrap.h"

static size_t kw_cap(size_t n) { return b4_bound(n); }
static size_t kw_enc(const uint8_t *x, size_t n, uint8_t *y, size_t cap, int threads) {
    int policy = kw_env_int("KW_POLICY", B4_TRIAL);
    if (policy < B4_SMALL || policy > B4_TRIAL) policy = B4_TRIAL;
    return b4_pack(x, n, y, cap, policy, threads);
}
static int kw_dec(const uint8_t *y, size_t z, uint8_t *x, size_t n, int threads) {
    return b4_unpack(y, z, x, n, threads);
}
