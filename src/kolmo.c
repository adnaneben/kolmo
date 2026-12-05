/* kolmo — native core of the kolmo compressor. See kolmo.h and docs/LAYOUT.md.
 *
 * The library is one translation unit: this file includes the parts of src/ below in dependency order, so the
 * compiler sees all of it at once (inlining across parts, as before the split) and the internal functions stay
 * static (tests include this file to reach them). Assembly kernels (src/arch/<isa>/NAME.S) are
 * compiled on their own. Add a new part here and to the layer list in docs/LAYOUT.md. */
#define _GNU_SOURCE
#include "core/common.h"
#ifdef KOLMO_GPU
#include "core/hetero.h"            /* the GPU worker (make GPU=1, macOS): compiled on its own, off unless asked for */
#endif

/* arch: CPU features, checksums and the vector kernels with their portable references */
#include "arch/cpu.h"
#include "arch/x86_64/crc32c_sse42.c"
#include "arch/aarch64/crc32c_arm.c"
#include "arch/crc32c.c"
#include "arch/x86_64/int_inv_sse2.c"
#include "arch/x86_64/int_inv_avx2.c"
#include "transforms/transpose.c"
#include "transforms/common.h"
#include "algo/decimal.c"
#include "arch/x86_64/decimal_avx2.c"
#include "arch/aarch64/decimal_neon.c"
#include "arch/decimal.c"
/* NEON kernels of the simd-arm lane (src/arch/arch.h: KOLMO_NEON, kolmo_force_c); each has its C reference in the
 * part that calls it, and tests/test_arch.c compares the two */
#include "arch/arch.h"
int kolmo_force_c;
#if KOLMO_NEON
#include "arch/aarch64/word_neon.c"
#include "arch/aarch64/shuffle_neon.c"
#include "arch/aarch64/image_neon.c"
#include "arch/aarch64/intinv_neon.c"
#include "arch/aarch64/table_neon.c"
#include "arch/aarch64/dec64_neon.c"
#endif
#include "arch/x86_64/word_avx2.c"      /* x86 AVX2 word decoder (decmap lane), chosen by CPUID; same contract as the NEON one */

#include "core/memory.c"
#include "transforms/table_v03.c"
#include "plan/tunables.h"
#include "plan/detect.c"
#include "plan/meta.c"              /* structure read from the input's own headers (docs/METADATA.md) */
#include "codecs/codec.h"

/* These transforms take their scratch memory from the per-thread cache (core/memory.c). */
#define malloc(n) zs_malloc(n)
#define calloc(a, b) zs_calloc(a, b)
#define realloc(p, n) zs_realloc(p, n)
#define free(p) zs_free(p)
#include "transforms/table.c"
#include "transforms/log.c"
#include "algo/hist.c"
#include "transforms/sci.c"
#include "transforms/word.c"
#undef malloc
#undef calloc
#undef realloc
#undef free

/* codecs */
#ifdef KOLMO_IMPACT
#include "algo/texttype.c"         /* research build: kinds of text for the per-kind CM priors (benchmark/impact) */
#endif
#include "codecs/cm.c"
#include "codecs/cm_image.c"
#include "codecs/kimg.c"             /* codec 31: lossless 8-bit images (ratio, ultra) */
#include "codecs/gr6.c"
#include "codecs/cm_par.c"
#include "transforms/shuffle.c"
#include "codecs/fastq.c"
#include "transforms/x86.c"
#include "transforms/arm64.c"         /* ARM64 branch transform (plan type 11, tflag 14; plan/meta.c chooses it) */
#include "codecs/store.c"
#include "codecs/bwt.c"
#include "algo/varint.h"
#include "codecs/rans.c"
#include "codecs/native.c"            /* Kolmo's LZ, Huffman and LZMA-class coders (codecs 24, 27-29, 32) and the encoder roles */
#include "codecs/graph_leaf.c"
#include "codecs/codec.c"
/* format 2: audio and video blocks, per-plane and zero-run graph leaves */
#include "codecs/audio.c"
#include "codecs/video.c"
#include "codecs/planes_leaf.c"
#include "codecs/zrun_leaf.c"
#include "codecs/nplane.c"
#include "transforms/graph.c"

/* core, plan, api */
/* JPEG streams recompressed: the image codec of PR #129 (codec 52 there), here without its block codec entry, which
 * that PR registers. PDF frames call its three entry points for DCTDecode streams. */
#undef KOLMO_CODEC_REGISTRY
#include "codecs/kjpg.c"
#define KOLMO_CODEC_REGISTRY 1
#include "algo/pdfflate.h"          /* PDF frames (plan type 12, tflag 15): compiled on its own, like the coders above */
#include "transforms/font.c"          /* the font table transform of PR #134 (codec 54 there): PDF frames call it for FontFile2 and FontFile3 programs */
/* A DCTDecode stream keeps the JPEG coder's stream only under a bound, because nothing else compares it with what
 * the general model would make of the same bytes (a smooth synthetic JPEG came out 25% larger through the JPEG coder):
 * the coder's output must be at most KOLMO_PDF_JPEG_BAR/256 of the stream's size probe (KLZH2 level 1, common.h).
 * Measured on the 87 DCT streams of 8 KiB and more in the PDF corpus (9 documents; ultra's own coding of each stream
 * against its probe): the lowest is 0.790 of the probe, so a stream under the bar (0.75) is smaller than ultra would
 * have made it. The JPEG coder's output there is 0.51 to 0.81 of the probe (streams with a restart interval: at most
 * 0.76; one of the 35 is above the bar and is left to the general model). Under 8 KiB ultra's coding goes down to
 * 0.48 of the probe (headers and tables dominate), so those streams are not offered to the JPEG coder at all.
 * The bound is also the coder's output limit, so a stream that fails it stops early. A function of the stream only.
 * (The JPEG lane, PR #129, is closing the same hole in its block route: its version replaces this one when it lands.) */
#ifndef KOLMO_PDF_JPEG_BAR
#define KOLMO_PDF_JPEG_BAR 192
#endif
#ifndef KOLMO_PDF_JPEG_MIN
#define KOLMO_PDF_JPEG_MIN 8192
#endif
static size_t pdf_jpeg_enc(const uint8_t *in, size_t n, uint8_t *out, size_t cap) {
#ifdef KOLMO_PDF_TUNE
    if (getenv("KOLMO_PDF_NOBAR")) return kjpg_compress(in, n, out, cap);   /* research build: the coder unchecked */
#endif
    if (n < KOLMO_PDF_JPEG_MIN) return 0;
    const uint64_t bar = (uint64_t)kprobe_size(in, n) * KOLMO_PDF_JPEG_BAR / 256;
    if (bar < cap) cap = (size_t)bar;
    return cap ? kjpg_compress(in, n, out, cap) : 0;
}
static const kolmo_pdfd_codecs pdf_codecs = {pdf_jpeg_enc, kjpg_decompress, kjpg_need, kfont_sniff, kfont_fwd, kfont_inv, kjpg_has_restart};   /* the codecs of a PDF frame's layout */
#include "core/pool.c"
#include "core/container.h"
#include "transforms/lines.c"
#include "plan/plan.h"
#include "transforms/json.c"
#include "plan/planner.c"
#include "core/io.c"
#include "transforms/table_cols.c"   /* column-split table blocks (flag 13), the column reader of IDX1 queries */
#include "core/memneed.c"           /* working-set estimates: frame declaration, reservations (docs/MEMORY-MODEL.md) */
#include "core/trials.c"
#ifdef KOLMO_IMPACT
#include "core/impact.c"           /* research harness (build/kolmo-impact only; benchmark/impact/) */
#endif
#include "core/blocks.c"
#include "plan/segment.c"
#include "plan/frontier.c"
#include "plan/parallel.c"
/* Opt-in typed encoder route ported from the RC1 integration (PR #10). It writes ordinary version 7 graph frames. */
#include "transforms/graph_typed.c"
#include "core/compress.c"
#include "core/decode.c"
#include "api/api.c"
#include "core/stream.c"

/* rc3 features (features-a lane): --target and calibration, with the public entry points (trained profiles: stubs) */
#include "plan/target.c"
#include "api/features.c"
/* container extensions (docs: SPEC.md): KEXT trailer, IDX1 queryable archives, DDP1 deduplicating archives */
#include "core/extension.c"
#include "core/index.c"
#include "core/dedup.c"
