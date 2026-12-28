# P4J1 and P4J2 frames (phase4j, lanes C and E, Claude 2026-12-17)

> **CLAUDE 2026-12-17 (lane E): version 2.** Policies 8-12 (`B4_PJM_LITE`, `B4_PJM_MIX`, `B4_PJM_FAST`,
> `B4_PJM_STRONG`, `B4_PJM_AUTO`) write **P4J2**: the P4J1 layout below with version byte 2 and one field more, the
> column coder in entry byte 7 (section "Version 2" at the end). Policy 7 still writes version 1 with lane C's bytes.
> The decoder reads P4B1, P4J1 and P4J2.
>
> **CLAUDE 2026-12-17 (lane F): versions 3 and 4.** A frame whose run-coded streams hold a run of 2^23 - 1 bytes
> or more is written as version 3 (the P4J1 layout) or 4 (the P4J2 layout), with the run coder's long-run escape
> (section "Long runs" at the end). Lane C's rank-0 continuation, described here until lane E, could not be
> decoded (lanes/E-verify.md, finding 1). Every other frame keeps version 1 or 2 and its bytes. The decoder reads
> versions 1 to 4.
>
> **CLAUDE 2026-12-17 (lane I): three changes, no new version.**
> 1. **Blocks up to 64 MiB.** The block size B in the header may now be any equal split of n into k blocks with
>    1 <= k <= ceil(n / 32 MiB) (header table below). The encoder writes k = 1, one block, when n <= 64 MiB, and
>    k = 2 above (n is at most `B4_MAX` = 128 MiB): one block of 128 MiB took more encoder memory than codec 18
>    (881 against 835 MiB on a 128 MiB input; lanes/I.md), one of 64 MiB less (394 against 423). Every frame lanes C
>    to F wrote (k = ceil(n / 32 MiB)) is still valid and decodes as before; for n <= 32 MiB nothing changes (k = 1
>    is the only value). A decoder of lanes C to F refuses the new frames of more than 32 MiB (its block-size test),
>    so no reader can misread them. Why no version bump: no frame that was valid changes its bytes or its meaning;
>    only the encoder's choice changed. Inputs larger than 128 MiB are not one frame: the command-line shell
>    (`kwrap.h`, `KW_SEG_MAX` = `B4_MAX`) cuts them into independent frames of 128 MiB.
> 2. **One encoding for the 2^23 - 1 edge** (lanes/F-verify.md, finding 1): in versions 1 and 2 a run-coded
>    stream with a run of exactly 2^23 - 1 bytes is now refused (section "Long runs"). The encoder never wrote one
>    since lane F (it writes such a frame as version 3 or 4), so no frame of this encoder changes. Frames that lane
>    C or E wrote with such a run (research binaries p4j-c, p4j-e) no longer decode.
> 3. **Policy 12 (`B4_PJM_AUTO`)** picks strong, fast or mix per block from the column's runs per byte (section
>    "Version 2"). Same entries and streams; only the encoder's choice changed.

> **CLAUDE 2026-12-17 (lane R2, integration of lanes G, H, I): versions 5 and 6 replace 2 and 4.** Lane G's PJM
> writes stream version 2 (up to 8 independent segments per block) and refuses version 1 streams. Policies 8-12 now
> write **version 5** (the P4J2 layout with PJM stream version 2 columns) or **6** (version 5 with the long-run
> escape). Versions 2 and 4 are refused (this decoder has no PJM version 1 model); 1 and 3 are unchanged. The
> decoder reads P4B1 and P4J versions 1, 3, 5 and 6. Section "Versions 5 and 6" at the end.

P4J1 is the frame written by policy `B4_P4J` (= 7) of `phase4j/frame.c`. It is P4B1 (Codex, `phase4b/frame.c`,
commit `e998066d`) with larger blocks, 32-bit entry fields and sampled rows. The block modes, their payloads and the
CRC are P4B1's, unchanged. Policies 0-6 still write P4B1 frames with the same bytes as before; `b4_unpack()` reads
both kinds and tells them apart by the magic. Research format only: no codec id, not wired into Kolmo.

All integers are little-endian.

## Header (16 bytes)

| offset | size | field |
|---:|---:|---|
| 0 | 4 | magic `P4J` and version byte 1: `50 34 4A 01` (P4B1's magic is `P4B1`) |
| 4 | 4 | n, original length (at most `B4_MAX` = 128 MiB; the caller passes the same n to the decoder) |
| 8 | 4 | block size B. CLAUDE 2026-12-18 (lane L): and B <= 64 MiB (section "Lane L"). CLAUDE 2026-12-17 (lane I): n > 0: B = ceil(n / k) for a block count k with 1 <= k <= ceil(n / 32 MiB); the frame then holds ceil(n / B) blocks of B bytes, the last up to k-1 bytes shorter. The decoder computes k = ceil(n / B) from B and refuses B unless 1 <= B <= n, k <= ceil(n / 32 MiB) and B = ceil(n / k) (`frame.c` `j_valid_block()`). The encoder writes k = 1 (B = n) when n <= 64 MiB, k = 2 above. CLAUDE 2026-12-18 (lane P): no longer exact since lane L: the encoder's k is `j_enc_split()`, which also writes k = 2 for some inputs of 32 to 64 MiB (sections "Lane L" and "Lane P"). CLAUDE 2026-12-18 (lane R4G): lane P's addition (P7) is disabled; the k = 2 for 32-64 MiB is lane L's rule alone again, as in round 3. 0 when n = 0. (Lanes C to F: B = ceil(n / k) with k = ceil(n / 32 MiB) exactly, still accepted.) |
| 12 | 4 | CRC-32C, as P4B1: `crc32c(crc32c(crc32c(0, bytes 0..11), bytes 16..z-1), original bytes)` |

## Entry table (immediately after the header)

k entries, one per block, in block order. Each entry is 8 bytes plus 4 per sampled row:

| offset | size | field |
|---:|---:|---|
| 0 | 4 | len: payload bytes of the block (P4B1: 24 bits, packed with the mode) |
| 4 | 1 | mode: 0 RAW, 1 COLUMN, 2 DIRECT_RUN, 3 STATIC, 4 DIFFERENCE, 5 COPIED, 6 COPIED_COLUMN, 7 DELTA, 8 MEAN (P4B1's modes) |
| 5 | 1 | lag: DIFFERENCE's lane distance (1, 2, 4, 8, 16 or 32); 0 for every other mode |
| 6 | 1 | R, number of sampled rows: 0 for modes without a BWT column (RAW, DIRECT_RUN, STATIC, COPIED, DELTA, MEAN); for COLUMN, DIFFERENCE and COPIED_COLUMN R = rows(m) below |
| 7 | 1 | reserved, must be 0 |
| 8 | 4R | rows r_0 .. r_{R-1}, each a u32 (P4B1: one 24-bit primary) |

m is the length of the block's BWT column: the block length for COLUMN and DIFFERENCE, the reduced length (the first
u32 of the payload, as in P4B1) for COPIED_COLUMN.

rows(m) = 1 if m < 64 KiB, 8 if m < 16 MiB, 16 otherwise.

step = ceil(m / R). Row r_k is 1 + the rank, among the suffixes of the column's input (the block, its lane delta
for DIFFERENCE, the reduced bytes for COPIED_COLUMN), of the suffix that starts at text position k * step;
r_0 is P4B1's primary. The ranks follow P4B1's convention (implicit smallest terminal; `sort.c` `b4_forward`).
Because m > R(R-1) whenever R > 1, exactly R positions k * step lie inside the column, so the decoder can walk R
chains: chain k produces bytes [k * step, min((k+1) * step, m)) backwards, starting from r_{k+1} (or from the
terminal row for the last chain) and must end on r_k.

## Payloads

Immediately after the table, in block order, each exactly `len` bytes, coded as in P4B1 (run coder for COLUMN,
DIFFERENCE, DIRECT_RUN and inside COPIED_COLUMN after its u32 m; KRANS for STATIC, DELTA, MEAN; the long-copy
stream for COPIED and COPIED_COLUMN; the raw bytes for RAW). The frame ends exactly at the last payload.

The run coder codes a run length of at most 2^23 - 1 in versions 1 and 2. A longer run is possible only in blocks
above 8 MiB (P4B1 blocks, at most 4 MiB, never reach it); a frame whose run-coded streams contain one is version 3
or 4 (section "Long runs").

> CLAUDE 2026-12-17 (lane F): this paragraph said until lane E that "a longer run is coded as several runs of the
> same byte, the later ones with move-to-front rank 0" and "needs no decoder change". That was false: the number
> coder cannot express rank 0 (it writes 0 with the bits of 1), so the decoder continued with another byte and
> the frame was refused by every decoder (lanes/E-verify.md, finding 1). No such frame can be decoded, so none
> needs to be read.

## What the decoder checks (`frame.c` `prepare_j`, then `decode`)

Magic and version; n; B = the value above; every entry and its rows lie inside the frame; reserved byte 0; R <= 16;
P4B1's per-mode rules (len > 0; RAW has len = block length, every other mode len < block length; COPIED_COLUMN
len >= 9; COPIED and COPIED_COLUMN m + 4 <= 7/8 of the block; lag rules); R = rows(m) for the column modes and 0
otherwise; every row in 1..m; the payloads fill the frame exactly. Then the run decoder's own checks, every chain
of the inverse ending on its stored row, the copy expander's checks, and the CRC.
CLAUDE 2026-12-18 (lane L): also B <= 64 MiB, coder 1..4 in every column entry of a P4J2 frame, and at least one
column block in a P4J2 frame (section "Lane L").

## Overhead against P4B1

Per column block 8 + 4R bytes instead of 8: +4 bytes below 64 KiB (none for the primary itself: it moved from the
24-bit field to a u32), +32 bytes up to 16 MiB, +64 bytes above. Blocks without a column: 8 bytes, as P4B1.

## Memory

- Encoder, per block of n bytes being coded (one per thread): the sort order of the m sorted bytes (4m) plus the
  sorter's own buffers, or the copy dictionary (512 KiB) while the prefilter runs; the column and the coded column
  live inside the sort order, and the blocks are coded in place in the caller's output buffer (when its capacity is
  at least `b4_bound(n)`). P4B1's path needed 5n + m plus an n-byte staging buffer. Bound: `b4_encode_heap()`.
- Decoder, per block: 4(m+1) for the inverse's links, plus n for DIFFERENCE's lane buffer, plus m when a symbol
  occurs more than 2^24 times in a column inverted in place (inverse `wide` mode). Bound: `b4_decode_heap()`.
  CLAUDE 2026-12-18 (lane L): now per FRAME, not per block: one inverse at a time in one scratch buffer; worst case
  in section "Lane L".
- CLAUDE 2026-12-17 (lane I): with blocks up to 64 MiB the encoder's block is the whole input up to 64 MiB. Measured
  peak footprint at one thread (`/usr/bin/time -l`, PJM mix; codec 18 `bench/bin/c18` in brackets): webster 41.5 MB
  240 MiB (292), akiyo 203 (237), devstral 282 (302); 32 MiB input 194 (239), 64 MiB 394 (423), 64 MiB + 1 (two
  blocks) 245 (423), 128 MiB 586 (835), 130 MiB 588 (844). Encoder peak at or below codec 18 on all 30 panel files
  for policies 7, 9 and 12. The decoder's peak is above codec 18's on some files (akiyo 180 against 171 MiB, the
  feather file 90 against 83, a 64 MiB input 333 against 303; lanes/I.md lists all).

## Threads

The bytes do not depend on the thread count. Blocks are coded and decoded in parallel; with more decoder threads
than blocks, each block's inverse gets threads / k of them (histogram, links and chain groups).
CLAUDE 2026-12-18 (lane L): the decoder now decodes the blocks' columns in parallel and their inverses one at a
time (all threads when no column is still being decoded); section "Lane L". With one thread the
R chains of a block are walked interleaved in one task (`inverse.c` `chains()`).

CLAUDE 2026-12-17 (lane I): since the encoder writes one block up to 64 MiB, an input of 32 to 64 MiB is now one
block, encoded on one thread whatever the thread count (lanes C to F: two blocks, two threads). The decoder still
uses all its threads inside the block (the R chains).

## Version 2 (P4J2; lane E, Claude 2026-12-17)

Written by policies 8-12. Everything above holds, with these differences:

- **Magic** `P4J` and version byte 2: `50 34 4A 02`. The CRC covers it as before.
- **Entry byte 7 is the column coder** (in version 1 it is reserved and must be 0):

  | value | coder of the BWT column (the run-coder stream of P4J1) |
  |---:|---|
  | 0 | Codex's run coder (`runs.h`), as P4J1 |
  | 1 | PJM preset lite (lane D's model, `model/pjm.c`) |
  | 2 | PJM preset mix |
  | 3 | PJM preset fast |
  | 4 | PJM preset strong |
  | 5-255 | refused |

  The coder may be non-zero only for the modes with a BWT column (COLUMN, DIFFERENCE, COPIED_COLUMN); every other
  mode must have 0 (DIRECT_RUN keeps the run coder). The policies write 1, 2, 3 or 4 for their preset;
  `B4_PJM_AUTO` (12) picks strong or mix per block (mix when the column has more than 0.7 runs per byte, lane D's
  rule) and writes the one it used. The encoder never writes 0 in a version-2 column entry, the decoder accepts it.
  CLAUDE 2026-12-17 (lane I): `B4_PJM_AUTO` now counts the runs of the block's column (r = runs / m, in integers:
  100 runs < 55 m, 100 runs < 70 m) and writes strong (3+1 = 4) when r < 0.55, fast (3) when 0.55 <= r < 0.70, mix
  (2) when r >= 0.70 (`frame.c` `auto_coder()`; why and what it promises: the comment there and lanes/I.md). The
  decoder needs nothing new: the entry and the stream's first byte name the preset, as for every policy.
  CLAUDE 2026-12-18 (lane L): the thresholds are now 0.24 and 0.98 (100 runs < 24 m: strong; 100 runs < 98 m: fast;
  else mix), refitted to round 2's model costs and lane L's blocks (`frame.c` `auto_coder()`, lanes/L.md). An
  encoder choice only: frames of either rule are valid and decode the same way.
- **Payload of a column block coded by PJM**: COLUMN and DIFFERENCE: the PJM stream of the m-byte column (`pjm.c`,
  "STREAM": first byte `0x40 | shaped << 2 | preset`, then one arithmetic-coded stream ending in a 4-byte flush);
  COPIED_COLUMN: the u32 m, then that stream. The stream's preset must equal coder - 1, and the stream must be at
  least 5 bytes. The sampled rows, the inverse, the prefilter and the CRC are as in P4J1.
- The PJM stream as of lane E: for blocks of at most 1 MiB the strong preset's hashed context table uses 2^16
  (up to 512 KiB) or 2^17 slots (up to 1 MiB) instead of 2^18 (`pjm.c`, `t2_bits()`); lane D's stand-alone probe
  used 2^18 for every block. Both directions derive it from m.

What the decoder checks in addition (`frame.c` `prepare_j`, `col_dec`): magic version 1 or 2 (CLAUDE 2026-12-17,
lane F: or 3 and 4, read as 1 and 2 with the escape, section "Long runs"); in version 1 byte 7
is 0; in version 2 byte 7 is at most 4, is 0 for a mode without a column, and a PJM-coded payload has at least 5
stream bytes; the stream's first byte names the same preset; then PJM's own checks (`pjm_dec`: valid tree, every
run inside the block, the stream consumed exactly and ending on its flush), every chain ending on its row, the CRC.

**Memory.** Encoder: the PJM model state (`pjm_state_bytes()`, 2,504,772 bytes, of which lite and mix touch about
0.65 MB, fast 1.4 MB, strong 1.7 to 2.4 MB) lives in the block's sort-order buffer, which a PJM policy allocates
as max(4n, 2n rounded to 64 + state) bytes at the start of the column path: the column stays in its first m bytes
(a copied block's coded column in the next m), the state starts behind them, and lane B's copy trial uses the same
buffer as scratch before the sort. Blocks of more than about 0.85 MB keep the state inside the 4m bytes the sort
used. Bound: `b4_encode_heap()`. Decoder: the state is allocated while the column is decoded and freed before the
inverse's links are allocated; per block max(state, links) for COLUMN and DIFFERENCE, m + max(links, dictionary,
state) for COPIED_COLUMN. Bound: `b4_decode_heap()`.

**Threads.** Unchanged: each block's column is coded and decoded by one thread; the bytes do not depend on the
thread count (PJM is integer-only, has no SIMD path and depends only on the column and the preset).

## Long runs: versions 3 and 4 (lane F, Claude 2026-12-17)

> CLAUDE 2026-12-17 (lane F): new section. Code: `runs.h` ("THE LONG-RUN ESCAPE", `runs_j_encode`,
> `runs_j_decode`), `frame.c` (`pack_j`, `prepare_j`, `b4_unpack_limited`). Tests: `longrun_test.c`.

**Versions.** Magic `P4J` and version byte 3 (`50 34 4A 03`) is version 1 with the escape; version byte 4
(`50 34 4A 04`) is version 2 with the escape. Header, entries (byte 7 as in the version without the escape), rows,
payloads and CRC are unchanged. The CRC covers the version byte as before.

**The escape.** It applies to every stream coded by the run coder in a version 3 or 4 frame: COLUMN, DIFFERENCE
and COPIED_COLUMN columns with column coder 0, and every DIRECT_RUN block. PJM streams are unchanged: PJM codes a
run length as an exponent of up to 31 steps and a mantissa (`model/pjm.c`), so its lengths reach 2^32 - 1 in any
version. In the run coder, a run length L is coded as before when L < 2^23 - 1. When L >= 2^23 - 1:

1. the length 2^23 - 1 is coded exactly as before (same model, same context);
2. then E = L - (2^23 - 1) + 1, 1 <= E <= 2^32 - 1, with a model of its own: 31 stop probabilities s[0..30] and 31
   bit probabilities t[0..30], all 12-bit, set to 2048 when the stream's first escape is met and adapted as every
   other probability of the coder (shift 5). With k = the bit length of E minus 1: for j = 0, 1, ... the decision
   "E >= 2^(j+1)" is coded with s[j] while it is true and j < 31, the first false one included (none after s[30]);
   then the k bits of E below its leading 1, from bit k-1 down to bit 0, bit i with t[i];
3. the decoder takes L = 2^23 - 2 + E (in 64 bits) and refuses the stream when L exceeds the bytes left in the
   block. The contexts that follow (the run byte's length class, the rank context) are computed from L as for any
   run.

The extra cost is one decision per bit length of E plus its k bits, about 2 log2(E) + 1 decisions per long run.

**When the encoder writes 3 or 4.** `frame.c` codes every run-coder stream of a P4J frame with the escape and
writes version 3 or 4 exactly when at least one stream of the frame holds a run of at least 2^23 - 1 bytes;
otherwise it writes version 1 or 2, whose streams are then byte for byte those of the run coder without the escape.
The decoder reads versions 1 and 2 without the escape (a length of 2^23 - 1 is a run of that length; CLAUDE
2026-12-17 (lane I): now refused, see the end of this paragraph) and versions
3 and 4 with it, and **refuses a version 3 or 4 frame in which no stream uses the escape**, so each frame the
encoder writes has one version. One case can keep two readings: E = 1 is a single false decision, which leaves the
coder's lower bound unchanged, so a stream whose only escaped run is its last run and has exactly 2^23 - 1 bytes
has the same bytes with and without the escape unless that decision makes the coder emit a byte. Such a frame
(version 3 or 4) then also decodes, to the same output, when relabelled 1 or 2 with the CRC recomputed (seen in
`longrun_test.c`: two such streams in its unit part). The encoder never writes the relabelled form.

CLAUDE 2026-12-17 (lane I): **that case is closed.** In versions 1 and 2 the run decoder now refuses a run of
exactly 2^23 - 1 bytes in any run-coded stream (`runs.h` `runs_j_plain_decode()`; P4B1 frames keep Codex's decoder,
where no run can reach that length). The encoder writes every stream with such a run as version 3 or 4, so each
frame it writes is still valid, and the relabelled version 1/2 form of the edge case is refused: every frame has one
version. `longrun_test.c` now requires the refusal (unit part U2 and every frame case of part F).

**Which existing frames change.** None that a decoder could read before lane F, except one kind: a P4J1/P4J2 frame
whose run-coded streams held a run of exactly 2^23 - 1 bytes was valid in versions 1 and 2 and is now written as
version 3 or 4 (the run gains its E = 1, the header its version byte and CRC); the lane F decoder still reads the
old version 1 or 2 frame. Frames with a longer run were written by lanes C and E but could not be decoded by any
decoder. None of the 30 panel files has a run-coded run of 2^23 - 1 bytes or more under any policy, so all their
frames keep their bytes (lanes/F.md).

**Other length fields checked for the same limit at 32 MiB blocks** (lane F): the entry's u32 length, the u32 rows
and COPIED_COLUMN's u32 m (all below 2^25 + 1, checked in 64 bits where they are added); the copy prefilter's
lengths (`copy.h`: 7-bit groups, the decoder accepts up to four, 2^28 - 1, and every copy is checked against the
block's bytes left); PJM's run lengths (`model/pjm.c`: exponent at most 31, 32-bit mantissa, checked against the
bytes left); the run coder's ranks (at most 255 by construction); KRANS (`src/algo/krans.c`: size_t lengths,
variable-length stream sizes); the inverse's rank counts (its `wide` mode above 2^24, lane C). None has a limit
below 2^32 - 1 other than the ones listed.

## Versions 5 and 6: PJM stream version 2 (lane R2, Claude 2026-12-17)

Lane G (`model/pjm.c`, "STREAM"; lanes/G.md) changed the PJM stream, and its decoder refuses the old one. The frame
therefore has two new versions; nothing else in the layout changes.

| version | layout | column coders | run coder | written by |
|---:|---|---|---|---|
| 1 | P4J1 (entry byte 7 = 0) | run coder only | plain | policy 7 |
| 3 | P4J1 | run coder only | long-run escape | policy 7 |
| 2 | P4J2 (entry byte 7 = coder) | PJM stream version 1 | plain | lanes E to I; **refused now** |
| 4 | P4J2 | PJM stream version 1 | escape | lanes E to I; **refused now** |
| 5 | P4J2 | PJM stream version 2 | plain | policies 8-12 |
| 6 | P4J2 | PJM stream version 2 | escape | policies 8-12, when a run-coded stream needs the escape |

> **CLAUDE 2026-12-18 (round-3 verification): compatibility.** Since lane L (round 3) a version 5 or 6 frame must
> hold a column block and name a coder (1..4) in every column entry (section "Lane L", "One layout per frame").
> Column-free frames that round-2 builds (`claude/p4j-r2` and earlier P4J2 encoders) wrote as version 5 under
> policies 8 to 12 (for example 4 MiB of one byte: `v5`, one COPIED block) are therefore **refused by this decoder,
> with no version bump** (lanes/R3-verify.md, section 4: exit 3 for policies 8-12). The encoder now writes such
> frames as version 1 or 3. The other direction holds: the round-2 decoder reads every frame of this encoder.
> P4J frames are research frames and are **not stable between rounds**: a frame written by one round's build is not
> guaranteed to decode with another round's.

- **Magic** `50 34 4A 05` or `50 34 4A 06`. Everything in "Version 2" and "Long runs" holds with 5 for 2 and 6 for 4:
  the escape version is written exactly when a run-coded stream of the frame uses the escape, and a version 6 frame
  without an escape is refused (one representation per frame).
- **PJM stream version 2** (lane G): first byte `1 0 (K-1) S0 0 preset` (bit 7 set, bit 3 clear, so
  `(b & 0x88) == 0x80`); a block of m bytes is cut into K = `pjm_segments(m)` = min(8, max(1, floor(m / 4 MiB)))
  segments, segment k covering bytes floor(m k / K) .. floor(m (k+1) / K) - 1; for K > 1 byte 1 holds the shaped flags of segments
  1..K-1 and then K-1 u32 segment lengths follow; each segment is coded alone (own model state, tree and coder
  flush). The decoder refuses K != `pjm_segments(m)`, reserved bits, flags above K, a segment shorter than 4 bytes
  and lengths that do not add up to the stream. Blocks under 8 MiB have K = 1 and the same stream length as
  before (only the first byte differs).
- **Size cost**: on the 30 panel files at most +0.047% per preset (lane G; blocks of 8 MiB or more). With lane I's
  blocks up to 64 MiB a block has at most 8 segments of 4 to 8 MiB each.
- **Threads**: both directions give each block threads / k of the threads (`frame.c` `j_inner()`; k = blocks), and
  PJM uses them for the segments (`pjm_enc_t`, `pjm_dec_t`). The bytes do not depend on the thread count. At one
  thread nothing changes.
- **Memory**: one model state per running segment task: the bounds count min(inner, K) states
  (`pjm_state_bytes()` each) for a PJM column, against one before; at one thread the bounds are unchanged. The
  encoder's extra states live while the sort order buffer holds the column (the sorter's buffers are freed by
  then).


## Lane L (Claude 2026-12-18): block limit, one layout per frame, block count by content, decoder memory

No new version: every frame the lane L encoder writes is a valid frame of the versions above and decodes with the
round-2 decoder (`claude/p4j-r2`). Three rules are tightened in the decoder, and two encoder choices change.
CLAUDE 2026-12-18 (round-3 verification): but not the reverse. The tightened layout rule below refuses the
column-free version 5 frames that round-2 encoders wrote under policies 8-12, with no version bump (see the
compatibility note under the table of "Versions 5 and 6").

- **Block size at most 64 MiB** (`frame.c` `j_valid_block()`; lanes/R2-verify.md finding 2). The header's B must now
  also satisfy B <= 64 MiB (J_ONE). Was: any equal split into at most ceil(n / 32 MiB) blocks, so a 128 MiB input
  as ONE block was valid although no encoder writes it. Every frame of lanes C to I stays valid (their blocks are at
  most 32 MiB, or 64 MiB from lane I on).
- **One layout per frame** (finding 5). In the P4J2 layout (versions 5 and 6) every block with a column (COLUMN,
  DIFFERENCE, COPIED_COLUMN) must name a PJM preset, coder 1..4; coder 0 is refused there. A frame in which no
  block has a column is valid only in the P4J1 layout (versions 1 and 3); the encoder of policies 8-12 writes such
  a frame (all blocks RAW, DIRECT_RUN, COPIED or a KRANS mode: empty, tiny or incompressible inputs) as version 1,
  or 3 with escapes. Was: written as 5 or 6, and coder 0 accepted in a P4J2 column entry, so a run-coder-only
  version 1 frame relabelled 5 (CRC recomputed) also decoded. Frames with a column are unchanged. Together with
  the long-run rules ("Long runs"; lanes/F-verify.md finding 1, closed by lane I's plain-mode refusal of a run of
  exactly 2^23-1 bytes) the version byte of a valid frame is now determined by its contents. Not unique, by design:
  the block count of an input of 32 to 128 MiB (any k <= ceil(n / 32 MiB) with B <= 64 MiB), so that the frames of
  lanes C to I stay valid.
- **Encoder block count** (`frame.c` `j_enc_split()`): one block up to 64 MiB and two above, as lane I, except that
  an input of more than 32 MiB and at most 64 MiB is cut into TWO equal blocks when, over the trial's 16 chunks of
  n/1024 bytes, the mean of each chunk's smallest order-0 entropy (raw bytes and lane differences of lags 1 to 32;
  integer arithmetic) is at least 5.5 bits per byte. On the panel this splits only devstral (5.83 bits; -0.43% bytes
  with mix); webster (4.95) and akiyo (3.57) stay one block, and so do mixed inputs made of them. The decoder is not
  involved: two equal blocks are a split every decoder since lane C accepts.
  CLAUDE 2026-12-18 (lane P): and also when the input's two halves are unrelated (section "Lane P"): no sampled
  chunk of the first half has an order-0 byte histogram within L1 distance len/2 of any sampled chunk of the second.
  CLAUDE 2026-12-18 (lane R4G): that addition (P7) is disabled; lane L's rule above is the only one again.
  CLAUDE 2026-12-24 (lane T): policy 8 (PJM lite) now cuts EVERY input of more than 32 MiB and at most 64 MiB into two
  equal blocks, without lane L's measure (lite trades bytes for encoder memory and time: lanes/T.md). Policies 7 and
  9-12 keep the rule above. The decoder is not involved (k = 2 is valid for 32-64 MiB since lane C), so every
  decoder since lane L reads these frames; no version change.
  CLAUDE 2026-12-24 (lane RF): WHICH DECODERS READ LITE'S SPLIT FRAMES, stated once here (R5-verify-review nit 6;
  frame.c and README.md point here): every decoder that reads lite's one-block frames of the same encoder. The split
  adds nothing to the format: k = 2 with B = ceil(n/2) <= 32 MiB is valid in `j_valid_block()` since lane C, and
  each block is coded exactly as the block of a one-block lite frame. Checked, not only argued: the unmodified
  p4j-sf and p4j-r4g decode every changed lite frame of the differential sets (lanes/R5.md, lanes/RF.md). Was: "every
  decoder since lane L" here and "every decoder since lane C accepts" in frame.c, two lanes for two different
  claims. Lane RF also adds a guard: lite keeps lane L's rule (one block unless the input looks like noise) when its
  halves share long repeats or the cut would lose the copy prefilter (`frame.c` `lite_keep_one()`); an encoder
  choice, no format change.
  CLAUDE 2026-12-24 (lane G2): the guard is replaced (version 2, `frame.c` "LITE'S SPLIT GUARD, VERSION 2"): it is
  asked only when lane L's rule gives one block, and keeps that block when an estimate of the bytes the cut loses (a
  probe-table scan of repeats of 12 bytes and more over 65,536 sampled positions, costed as an LZ77 parse) is at
  least 5.6%, when nearly the whole input repeats itself, or when the cut would lose the copy prefilter. Still an
  encoder choice: the same two block counts, no format change; which decoders read the frames is unchanged.
- **Auto** (policy 12): thresholds 0.24 and 0.98 runs per byte (see "Version 2"). Encoder choice only.

### Decoder memory, worst case

The decoder (`b4_unpack_limited()`) decodes the blocks of a P4J frame in two phases (`frame.c`, "TWO-PHASE DECODE"):
first every block's column (or the whole block for the modes without an inverse) into its own output region, all
blocks at once; then the inverses, ONE BLOCK AT A TIME whatever the thread count, in one scratch buffer allocated
once per frame. Was: all blocks decoded at once, so at 2 or more threads two blocks' inverse links could be live
together (a 128 MiB auto frame decoded in 479 MiB at one thread and 690 MiB at four; finding 1).

Heap beyond the caller's input (z bytes) and output (n bytes), with B the block size, S = `pjm_state_bytes()`
(2.5 MB) and T threads:

- phase 1, the columns: one PJM model per running segment, at most min(T, 8k) models in all (k blocks, at most 8
  segments each), so at most T x S; a COPIED block's copy dictionary (512 KiB) instead;
- phase 2, the scratch, the largest of the frame's blocks: COLUMN 4(B+1) bytes for the links, plus B for
  `b4_inverse()`'s own copy when a symbol occurs more than 2^24 times in a column of more than 2^24 bytes;
  DIFFERENCE 4(B+1) + B (the lane buffer); COPIED_COLUMN m + max(4(m+1), 512 KiB) with m <= 7B/8 - 4;
- so at most **5B + T x S + 1 MiB**, and with B <= 64 MiB: **at most 321 MiB + T x 2.5 MB** for any valid frame
  (before lane L: 5 x 128 MiB = 640 MiB for one 128 MiB block, or two 64 MiB blocks decoded together).
- CLAUDE 2026-12-18 (lane R3), after merging lane K: `b4_inverse()` no longer copies a wide column (inverse.c K3),
  so COLUMN needs 4(B+1) only, and a COPIED_COLUMN block is inverted in place in its output region, its scratch
  being max(4(m+1), m + 512 KiB) (16-byte rounding aside; was m + max(4(m+1), 512 KiB)). DIFFERENCE's 4(B+1) + B is
  now the only 5B case, so the worst case above is unchanged; COLUMN and COPIED_COLUMN frames need about B less.

The exact bound of a given frame is `b4_decode_heap()` (`j_decode_bound()`). Measured peak footprint (whole command
line, `/usr/bin/time -l`, input and output included) of the 128 MiB auto frame of lanes/R2-verify.md: 430 MiB at
one thread and 433 MiB at four (round 2: 479 and 690; codec 18: 607 and 617). lanes/L.md has the other sizes.

CLAUDE 2026-12-18 (round-3 verification): the bound above is for any valid frame; against codec 18 the one-block
case is the expensive one. Measured (lanes/R3-verify.md, section 5; whole command line, `/usr/bin/time -l`, mix): a
64 MiB input coded as ONE column block decodes in **333 to 338 MiB against codec 18's 275 to 303 MiB** (webster plus
an akiyo prefix: 333 against 303 at one thread, 335 against 314 at four; 16 MiB each of webster, akiyo, devstral and
the feather file: 338 against 275), and on the mixed input it also **encodes in up to 404 MiB against 376**. So
single-block inputs of 32 to 64 MiB use more memory than codec 18 (the links alone are 4(n+1) bytes beside the
n-byte output). **Open** (round 4).
CLAUDE 2026-12-18 (lane P): the ENCODER half is closed at one thread for both inputs, the four-file input by coding
it as two blocks (section "Lane P"): encoder 269 MiB against codec 18's 376 (was 404), webster plus akiyo 390 against
423 (was 394). Still open: the four-file input at four threads (the two blocks are coded at once: 428 against codec
18's 397; was 423), and the DECODER of a 64 MiB one-block frame (webster plus akiyo: 333 against 303, unchanged; the
four-file input now decodes in 209 MiB against 275).
CLAUDE 2026-12-18 (lane R4G): lane P's split of the four-file input (P7) is disabled (section "Lane P"); that input
is one block again and its encoder needs 382-383 MiB at one thread against codec 18's 376, 388-403 at four against
397; it decodes in 275 MiB at one thread (codec 18 275) and 276-281 at four (286). The encoder half is OPEN again
for such inputs (CHANGES.md, section "Lane R4G").
CLAUDE 2026-12-18 (lane R4, after merging lane M and applying its frame patch): no format change; the DECODER half
is closed too. `b4_inverse()` inverts a column of more than 32 MiB with compact links (inverse.c, "Compact links"):
`b4_inverse_scratch(n)` = 4(n+1) up to 32 MiB and about 3.02n above (202,376,206 bytes = 193 MiB for n = 64 MiB,
was 256 MiB), and `decode_inv()` / `j_scratch_size()` now allocate exactly that. On two or more threads the inverse
walks the column by list ranking with a ruling set (inverse.c, "The walk on several threads"), which allocates
`b4_inverse_heap(n, T)` more (1.66 MB at T = 4 and 2.71 MB at T = 8 for 64 MiB; 0 at one thread), counted in
`j_decode_bound()`. The worst case above becomes, for B <= 64 MiB: COLUMN about 3.02B; DIFFERENCE about 4.02B;
COPIED_COLUMN max(scratch(m), m + 512 KiB); so **at most about 257 MiB + T x S + b4_inverse_heap(64 MiB, T)** for
any valid frame (S = 2.62 MB since lane Q's decoder caches; was 321 MiB + T x 2.5 MB). Measured (whole command
line, mix, lanes/R4.md section 3): webster plus akiyo as one 64 MiB block decodes in 270 MiB at one thread and 273
at four (codec 18 303 and 313; round 3 333 and 335); the four-file input (two blocks since lane P) in 210 / 213
(codec 18 276 / 286). Still open: the ENCODER of the four-file input at four threads (413-432 MiB against codec
18's 394; its two 32 MiB blocks are coded at once, and two 128 MiB order arrays plus the 64 MiB input and the 64 MiB
output are already 384 MiB).
CLAUDE 2026-12-24 (lane U): no format change, and the heap bound above (`b4_decode_heap()`) is unchanged. What
changes is the caller's part: with `b4_unpack_ex()` (frame.h) the caller may free the frame (z bytes) once every
block's column is decoded, before the inverse's scratch is allocated, so the whole decoder's peak is about
n + max(z + phase 1's heaps, scratch + the inverse's own heap) instead of n + z + the bound (bench/bin/p4j-u's shell,
kwrap_p4j.h, does it). Measured (whole command line, fast, one thread): webster 161.5 MiB (was 167.7), akiyo 147.1
(155.3), the gguf 119.8 (142.4). A one-block frame of n bytes above 32 MiB still needs n + 3.02n of the output and
the compact links at the inverse, so 160 MiB is out of reach above about 41 MB with this link format.
CLAUDE 2026-12-24 (lane D1): no format change; the bound (`b4_decode_heap()`) gains sizeof(PjmLinks) (2,096 bytes)
per PJM column block in phase 1's term. At ONE thread, a PJM-coded COLUMN, DIFFERENCE or COPIED_COLUMN block may be
decoded "fused": the model decoder writes the inverse's links straight into the scratch (model/pjm.c
`pjm_dec_links()`), the column is never written, and the inverse starts from those links (inverse.c
`b4_inverse_links()`). The scratch is then live during phase 1, beside the model and (with `b4_unpack_ex()`'s release)
the frame, while the output region is untouched until the walk. A block is fused only when that cannot raise the
peak: pjm_state_bytes() + sizeof(PjmLinks) + held <= m + b4_inverse_heap(m, 1), where held is the frame's z bytes
while the caller still holds them (frame.c `j_fusable()`); with several blocks, a fused block before the last one
walks while the frame is held, so it is fused only when z is at most the output of the fused blocks after it
(`j_links_pass()`). Two or more threads: the two-phase decoder of lane U, unchanged. So the one-thread peak is about
max(z + model + scratch, n + scratch + the walk's heap) for a fused block, which the rule keeps at or below lane U's
max(z + model + m, n + scratch + the walk's heap); measured per file in lanes/D1.md.
CLAUDE 2026-12-25 (lane DW): no format change. The one-thread walk's heap, b4_inverse_heap(n, 1), is smaller (the walk
of lane DW: 64 lanes, chunks of 8 KiB + 256, rulers twice as far apart): 670,772 bytes at 2 MiB, 795,876 at 32 MiB,
990,500 at 64 MiB (were 746,276 / 907,828 / 1,202,484), never above the old figure; so its one-thread term in
`b4_decode_heap()` and the right-hand side of the fusion rule above shrink by as much. The smallest fusable column is unchanged
(2 MiB), and on the 30-file panel the same 62 blocks fuse. b4_inverse_heap(n, T) for T >= 2 is unchanged.

## Lane P (Claude 2026-12-18): encoder only, no format change

No new version and no new rule: every frame the lane P encoder writes is a frame the round-3 decoder
(`claude/p4j-r3`) reads, and the decoder is unchanged. On the 30 panel files, under every policy 7-12 and at 1, 2, 4
and 8 threads, the frames are byte-identical to round 3's (lanes/P.md, "Checks"). What changed is how the encoder
reaches the same choices, plus one new choice:

- **Copy prefilter** (`copy.h` `reduce_step()`): the same output whenever it completes. Faster literal loop; the
  6-bit slot tag is now a hash of the whole 64-byte window a copy must match (was: of its first 8 bytes; equal
  windows still have equal tags, so no copy is lost, and fewer false candidates reach the byte check); the rolling hash is written as one multiply-add (same values mod 2^32). For a block of
  at least 256 KiB the prefix test (was: output above 31/32 of the input at n/8 stops it) is now strict: above 7/8 at
  n/8 or at n/4 stops it, since a prefiltered block is only taken at or below 7n/8 - 4 bytes. This can change a
  verdict on an input whose prefix copies badly and whose rest copies well (none on the panel); such a block is then
  coded without the prefilter, which is valid in every version.
- **Trial sample** (`frame.c` `trial_sample_capped()`): the sampled trial of a block reads at most 256 KiB (was
  n/64, up to 1 MiB for a 64 MiB block). An encoder choice; the panel's verdicts and frames are unchanged.
- **Threads** (encoder only; the bytes do not depend on them): with a block's thread share above 1, the first step of
  the copy prefilter runs on a second thread during the trial; with at least three threads and n >= 1 MiB the input's
  CRC runs on a thread of its own while the blocks are coded, and is combined with the header's CRC by CRC-32C's
  linearity (`crc.h` `p4j_crc32c_cat()`). The CRC field holds the same value as before.
- **Encoder block count** (`frame.c` `j_enc_split()`), new choice: an input of more than 32 MiB and at most 64 MiB is
  also cut into TWO equal blocks when its halves are unrelated: over the trial's 16 chunks of n/1024 bytes (chunks
  0-7 in the first half, 8-15 in the second), with h the order-0 histogram of a chunk of len bytes, split when
  sum_c |h_a[c] - h_b[c]| >= len/2 for every a in the first half and b in the second (integer arithmetic). Two equal
  blocks are a split every decoder since lane C accepts (`j_valid_block()`). On the panel no file changes (webster,
  akiyo and devstral have related halves); the four-file 64 MiB input of lanes/R3-verify.md is now two blocks
  (16,143,281 bytes with mix, was 16,437,750), its encoder peak 269 MiB at one thread (was 404; codec 18 376).
  CLAUDE 2026-12-18 (lane R4G): DISABLED. Halves with different byte histograms can still share content (a fastq
  followed by the same reads as FASTA, lines followed by the same lines with a hash), and then two blocks cost 9-14.5%
  in bytes (lanes/R4F-verify.md section 3.3). The encoder's block count is lane L's rule alone, as in round 3, and the
  four-file input is one block again (16,437,750 bytes with mix; encoder peak in CHANGES.md, section "Lane R4G").
- **Auto** (policy 12): unchanged (lanes/P.md, "Auto").

## Lane SC (Claude 2026-12-27): no format change

CLAUDE 2026-12-27 (lane SC). No new version and no new rule. The frame's CRC field (header bytes 12-15) holds the same
value as before, `crc32c(check(header, entries, payloads), original bytes)`; lane SC only changes how it is computed
when the caller also wants the CRC-32C of the original bytes (frame.h `b4_pack_crc()`, `b4_unpack_crc()`): one pass
gives the raw register r(0, original bytes) and both values follow from it by CRC-32C's linearity (crc.h
`p4j_crc32c_cat()`, the identity lane P's CRC thread has used since round 4). The research shell's KWB1 container
(kwrap_p4j.h) is unchanged too: its last four bytes are still the CRC-32C of the original bytes, now taken from that
shared pass (below 64 KiB from a second, short pass inside the wrapper; from the shell's own chain for the segments
the codec declined or failed when compressing, and for the stored segments when decompressing). Whole .kwb files are
byte-identical to round 9's (lanes/SC.md). The decoder still checks both values, the frame's and the container's.
CLAUDE 2026-12-28 (lane M1): the parenthesis above made exact (lanes/R10-verify-review.md, nit N1). Was: "for stored,
declined or failed segments from the shell's own chain"; a segment the codec coded but the shell stores (frame not
smaller than the segment) takes its CRC from the codec's pass when compressing.

## Lane M1 (Claude 2026-12-28): no format change

CLAUDE 2026-12-28 (lane M1). Lane SC's CRC state now reaches the frame's check statements as a function parameter
instead of two thread-local pointers (frame.c, lanes/R10-verify-review.md finding M1). Nothing a frame or a KWB1 file
holds changes: frames and whole .kwb files are byte-identical to p4j-r10's (lanes/M1.md).
