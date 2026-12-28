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
/* CLAUDE 2026-12-24 (lane U): kwrap_p4j.h (this folder): kwrap.h with the compressed input released after phase 1 of
 * the decode (kw_dec_rel() below); was #include "kwrap.h" from bench/wrappers. Same container bytes. */
#include "kwrap_p4j.h"

static size_t kw_cap(size_t n) { return b4_bound(n); }
/* CLAUDE 2026-12-17 (lane C): the default policy is now a build switch: B4_P4J (7, the P4J1 frame) unless the
 * build passes -DP4J_CLI_POLICY=6 (lane B's p4j-b binary, B4_TRIAL); KW_POLICY=0..7 selects any policy. */
#ifndef P4J_CLI_POLICY
#define P4J_CLI_POLICY B4_P4J
#endif
/* CLAUDE 2026-12-27 (lane SC): the policy choice of kw_enc(), now shared with kw_enc_crc() (same rule) */
static int kw_policy(void) {
    int policy = kw_env_int("KW_POLICY", P4J_CLI_POLICY);
    /* CLAUDE 2026-12-17 (lane E): KW_POLICY=8..12 selects the PJM column coder (B4_PJM_LITE .. B4_PJM_AUTO, P4J2
     * frames); p4j-e is built with -DP4J_CLI_POLICY=B4_PJM_MIX. Was: policy > B4_P4J fell back to the default. */
    if (policy < B4_SMALL || policy > B4_PJM_AUTO) policy = P4J_CLI_POLICY;
    return policy;
}
/* CLAUDE 2026-12-27 (lane SC): unused since lane SC (kw_enc_crc() below); kept for kwrap.h's contract. Its policy lines
 * moved to kw_policy(), unchanged. */
__attribute__((unused)) static size_t kw_enc(const uint8_t *x, size_t n, uint8_t *y, size_t cap, int threads) {
    return b4_pack(x, n, y, cap, kw_policy(), threads);
}
/* CLAUDE 2026-12-27 (lane SC): the shell's encoder (kwrap_p4j.h kw_compress()): kw_enc() that also extends the shell's
 * CRC from the frame's own CRC pass (frame.h b4_pack_crc()); the same frame bytes */
static size_t kw_enc_crc(const uint8_t *x, size_t n, uint8_t *y, size_t cap, int threads, uint32_t *crc) {
    return b4_pack_crc(x, n, y, cap, kw_policy(), threads, crc);
}
/* CLAUDE 2026-12-24 (lane U): unused since kwrap_p4j.h (kw_dec_rel() below); kept for kwrap.h's contract */
__attribute__((unused)) static int kw_dec(const uint8_t *y, size_t z, uint8_t *x, size_t n, int threads) {
    return b4_unpack(y, z, x, n, threads);
}
/* CLAUDE 2026-12-24 (lane U): the shell's decoder (kwrap_p4j.h): b4_unpack_ex() releases the compressed segment after
 * phase 1 (frame.c); same output bytes as kw_dec() */
/* CLAUDE 2026-12-27 (lane SC): unused since lane SC (kw_dec_rel_crc() below); kept for the lane-U contract */
__attribute__((unused)) static int kw_dec_rel(const uint8_t *y, size_t z, uint8_t *x, size_t n, int threads,
                                              void (*release)(void *), void *ctx) {
    return b4_unpack_ex(y, z, x, n, threads, SIZE_MAX, release, ctx);
}
/* CLAUDE 2026-12-27 (lane SC): the shell's decoder (kwrap_p4j.h kw_decompress()): kw_dec_rel() that also extends the
 * shell's CRC from the pass that checks the frame's CRC (frame.h b4_unpack_crc()); the same output bytes */
static int kw_dec_rel_crc(const uint8_t *y, size_t z, uint8_t *x, size_t n, int threads, void (*release)(void *),
                          void *ctx, uint32_t *crc) {
    return b4_unpack_crc(y, z, x, n, threads, SIZE_MAX, release, ctx, crc);
}
