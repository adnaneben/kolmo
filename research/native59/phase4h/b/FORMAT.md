# HB1 experimental primitive

This is a private, scalar whole-buffer experiment. It has no registered archive id. Only [build.sh](build.sh) builds the candidate archive. Callers supply disjoint buffers, exact externally bounded raw length, compressed length for reading, and an outer integrity check. No global mutable state, worker threads or retained TLS. The writer returns the strictly smaller size or zero. The reader returns zero on full structural success. Both stage output until success. A zero writer result can mean a memory failure, cap failure, unsupported size or insufficient shrinkage. A production interface would need distinct statuses.

## Wire

| Order | Bytes | Meaning |
| --- | ---: | --- |
| 1 | 3 | ASCII HB1 |
| Per chunk | 1 | 0 for verbatim, 1 for transformed |
| If 0 | b | Exact raw bytes |
| If 1 | 3 × ceil(b / 262144) | Unsigned little-endian rows starting with the primary |
| Then for each group of at most 4,096 runs | 1 | Predictor selector, 0 shared or 1 local blend |
| Per group | variable | Normalization bytes, followed by the lower interval endpoint in four big-endian bytes |

The caller supplies N ≤ 128 MiB. Chunk length b is min(4 MiB, raw bytes left). A transformed chunk strictly beats b including its row table, excluding the identical tag. HB1 must beat N including every tag and its magic. No explicit chunk length, embedded raw length, padding, checksum, dictionary, table or seed bytes. Stop at exactly b output bytes. A group always ends after 4,096 maximal runs or end of chunk. No run crosses a group boundary. A new chunk resets all state. Groups share learned tables and the recency list, so a coding interval restart gives no independent access. Verbatim chunks are useful in multichunk payloads only. The writer declines all N < 13 since 12 is the structural minimum for any transformed payload.

## Sort and inverse

[order.h](order.h) starts with a byte histogram plus an extra minimal character. Sort cyclic starts of the extended text by doubling length d. Rotate an already ordered vector back by d, which orders the second keys, then stably sort by first ranks in 12-bit digits. Relabel adjacent rank pairs in a separate array. Stop at unique ranks or when the entire word is covered. Uniqueness of the terminal ensures that crossing it cannot reverse a suffix comparison. Row zero is the empty suffix. For starts 0, 262144, … below b, record the row. The compact column is the preceding byte of every positive start in row order. The missing cell belongs to start zero. This follows the [public sentinel convention](../../../../docs/independence/BASELINE.md), with a new sampling and payload contract.

Build the stable LF link of each non-primary row using increasing occurrence numbers starting at one plus the number of strictly smaller symbols. A word packs the link above an eight-bit byte. Destination range 1 through b leaves zero as a failure mark. Walk at most 16 strips in interleaved reverse order, starting at the following sample or terminal row 0, writing from the end of each strip towards its start. Clear each consumed link. Reject out-of-range samples, any previously consumed edge or the primary as an interior edge, or an endpoint different from its declared sample. Joining all accepted strips gives exactly b distinct links from 0 to the primary. The first column and expanded last column are therefore related by one complete occurrence traversal. No external visitation bitmap. Clearing costs one store per link. [ref.py](ref.py) builds the inverse permutation Psi instead and walks forwards, checking each sample and the final 0.

## Prediction and entropy

Use the maximal run heads in column order. Maintain a recency list of symbols already observed, most recent first. Its head cannot repeat. With d symbols seen, encode the zero-based rank in 1 through min(d,255), implicit zero if d=0. Rank d signals a previously unseen byte followed by eight modelled bits, high bit first. Reject duplicates in this branch. Move the symbol to front. Encode positive length bounded by remaining column bytes. This bypasses impossible continuations near the end and for a tiny active alphabet.

[runs.h](runs.h) represents each positive v by floor(log₂ v) unary successes and a failure, then suffix bits in descending significance. Skip any choice where a one would exceed the bound even with every remaining bit zero. Exponent decisions use node j, suffix decisions use 24 + 2^j + the leading-one prefix for j < 7, otherwise 152 + bit position. New bytes use 176 + bit position. Rank and length have separate node banks. Exponents used in history are saturated at seven. Two histories R, L begin at zero and update as X ← X + exponent − floor(X/8).

For each decision, start with 2048 in Q12. At each visited pair with zero and one counts u,v, replace p by floor((4096u + wp)/(u+v+w)). Counts begin at zero. Visit these successive rows.

| Strength w | Rank and new byte | Length |
| ---: | --- | --- |
| 1 | global | global |
| 12 | previous rank exponent, previous length exponent | previous length exponent, current rank exponent |
| 20 | floor(R/8), floor(L/8) | previous length exponent of this byte, floor(L/8) |
| 12, local only | group rank node | group length node |

The first row is quantized half-count smoothing before rescaling. No regret guarantee is assumed for the combination. Update all four pairs once after each bit. At a count of 128 halve both counts, rounding down. Reset only the fourth row at each group. The writer codes shared and locally blended probabilities in two actual intervals in the same traversal. The shorter complete interval wins, shared on a tie. Decoder symbol history and all rows evolve independently of which interval was chosen. A saturated arm cannot win over an in-cap arm. Both trials including discarded work count against the writer.

Start a closed 32-bit interval at [0, 2^32−1]. Use p₀ = max(1,p), always below 4096, and cut at lo + floor((hi−lo)p₀/4096). Zero takes [lo,cut], one [cut+1,hi]. Both are nonempty. Emit common leading bytes and shift in zero and 255 respectively until the leading bytes differ. A singleton normalizes through four shifts. Reader initialization consumes four bytes. Every normalization consumes one further byte. At the group end require code equal to lo and at the payload end require exact input exhaustion. The reference uses a relative offset and width.

## Resources and dependency paths

For m = min(N,4194304), size-supported inputs with sufficient minimum cap reserve the following explicit heap in three malloc calls. On this arm64 build sizeof(Model) = 133,784. The count bank alone costs 2×130×256×2 = 133,120 B.

* Writer reserves 12(m+1) + sizeof(Model) + 3 + N + ceil(N/4194304) + 48 bytes. The order vector is consumed left-to-right, so the compact column overwrites only already read words. Scratch then holds the alternative stream. Storage for one extra maximal row table covers a losing attempt.
* Reader reserves 4(m+1) + sizeof(Model) + N bytes. The staged column becomes its own inversion destination. Both formulas exclude caller buffers, allocator metadata, stacks, code and any outer fallback. Add every concurrent call. They describe allocation requests only. No physical peak evidence.
* Largest named local array is the 16,384-byte radix histogram. No recursion. Forward cost O(b log b) for these fixed widths, up to 23 rounds, each digit doing histogram and scatter passes, plus relabeling via indexed ranks. Random rank lookups can dominate. LF construction, consumption and invalidation alone involve one word write, read and clearing store per byte in addition to the byte passes. Each strip is a dependency chain of length at most 262,144. Interleaving strips at T1 cannot demonstrate worker scaling.
* Per run the list search and move touch up to 256 entries. At most 14 rank decisions, eight unseen decisions and 44 length decisions. The reader evaluates both probability estimates even for a shared interval. There is one adaptive dependency per bit. Independent LF strips cannot shorten that dependency. No assumption about the relative durations of sort, inversion or prediction.

## Separate cyclic contract

[rotate.c](rotate.c) targets the rotation step only in [FORMAT.md](../../../../FORMAT.md) kind 1. It sorts cyclic starts without a sentinel, obtains the least tiling period p from the longest proper border, and reverses each run of b/p equal rotations from ascending to descending start. Indeed two equal shifts differ by a period in the cyclic group. Each residue class has equal multiplicity. Of their two doubled-text suffixes the shorter is a proper prefix of the longer, so larger starts come first. This changes the default primary for periodic inputs. Preserve a supplied in-range original-pointer override. A non-equivalent override can change the restored text and must be checked by a surrounding rebuild. This adapter expects post-RLE bytes. No bzip2 syntax, pointer list parsing, entropy stage or SRB integration is present.
