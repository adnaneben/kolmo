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
#include "codecs/kjpg.c"             /* codec 52: JPEG files and streams, recompressed (ultra) */
#include "codecs/gr6.c"
#include "codecs/cm_par.c"
#include "transforms/shuffle.c"
#include "codecs/fastq.c"
#include "transforms/x86.c"
#include "transforms/arm64.c"         /* ARM64 branch transform (plan type 11, tflag 14; plan/meta.c chooses it) */
#include "transforms/font.c"          /* font table transform (R19, codec 54: core/compress.c font_compress_frame) */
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
#include "codecs/mp3.c"               /* codec 56: lossless MP3 (Layer III) recoding (ultra) */
#include "transforms/sqlite.c"         /* SQLite database pages (codec 53, format 2; core/compress.c, core/decode.c) */
#include "algo/snappy.c"            /* Snappy: decoder and the reference compressor, for exact page rebuilds */
#include "codecs/kcol.c"            /* codec 57: columnar files (Parquet), whole-file layout (format 2)*/
#include "codecs/planes_leaf.c"
#include "codecs/zrun_leaf.c"
#include "codecs/nplane.c"
#include "transforms/graph.c"

/* core, plan, api */
/* PDF frames call the JPEG codec's entry points (codecs/kjpg.c, codec 52, included above) for DCTDecode streams. */
#include "algo/pdfflate.h"          /* PDF frames (plan type 12, tflag 15): compiled on its own, like the coders above */
/* PDF frames also call the font table transform (transforms/font.c, included above) for FontFile2 and FontFile3 programs. */
/* A DCTDecode stream keeps the JPEG coder's stream only when the JPEG coder's own direct-path test holds
 * (kjpg_direct, codecs/kjpg.c, with the numbers behind it): the stream through the quick reference (the fast LZ
 * coder, KJPG_REF_CODEC at KJPG_REF_LEVEL) must stay at 95% of its size or more, and the JPEG coder's output must be
 * at most 78% of that reference. It is the test of that coder's block route, applied to a stored stream. Nothing
 * else compares the coder with what the general model would make of the same bytes: a smooth synthetic JPEG came
 * out 25% larger through it. Where the test fails the stream stays as it is in the layout and the nested frame's
 * general model codes it; a block route would code both ways and keep the smaller, which a stream inside a layout
 * cannot do. The reference is run first, so a stream it shortens never reaches the JPEG coder, and the bound is the
 * coder's output limit, so a stream over it stops early. A function of the stream only (one thread). */
/* The explicit memory limit of the call whose PDF route is running on this thread (0: none), set around the route's
 * forward pass (core/compress.c). The JPEG coder's working memory follows the picture's blocks, which the size of the
 * stream bounds only loosely: the coder is given the figure its own lane counts for a stream of this size
 * (KJPG_ENC_NEED), and under a limit no more than half of it (the other half is the route's own: the input, the
 * layout, the nested coding). A picture that needs more stays as it is. A function of the stream and the limit. */
static _Thread_local uint64_t pdf_jpeg_xcap;
static uint64_t pdf_jpeg_mem(size_t n) { const uint64_t m = KJPG_ENC_NEED(n); return pdf_jpeg_xcap && pdf_jpeg_xcap / 2 < m ? pdf_jpeg_xcap / 2 : m; }
static size_t pdf_jpeg_enc(const uint8_t *in, size_t n, uint8_t *out, size_t cap) {
#ifdef KOLMO_PDF_TUNE
    if (getenv("KOLMO_PDF_NOBAR")) return kjpg_compress(in, n, out, cap, pdf_jpeg_mem(n));   /* research build: the coder unchecked */
#endif
    const size_t rcap = kolmo_klzh_bound(n); uint8_t *r = malloc(rcap); if (!r) return 0;
    size_t ref = codec_compress(NULL, KJPG_REF_CODEC, KJPG_REF_LEVEL, in, n, r, rcap); free(r);
    if (!ref || ref > n) ref = n;
    const uint64_t top = (uint64_t)ref * KJPG_DIRECT_BAR_PCT / 100;   /* the largest output kjpg_direct accepts */
    if (!kjpg_direct(0, ref, n) || !top) return 0;
    if (top < cap) cap = (size_t)top;
    const size_t kz = kjpg_compress(in, n, out, cap, pdf_jpeg_mem(n));
    return kz && kjpg_direct(kz, ref, n) ? kz : 0;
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
