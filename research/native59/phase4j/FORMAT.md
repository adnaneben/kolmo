# P4J1 frame (phase4j, lane C, Claude 2026-12-17)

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
| 8 | 4 | block size B = ceil(n / k), k = ceil(n / 32 MiB): one block when n <= 32 MiB, otherwise k equal blocks of at most 32 MiB (the last may be up to k-1 bytes shorter). 0 when n = 0. The decoder refuses any other value. |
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

One coding detail is new and needs no decoder change: the run coder codes a run length of at most 2^23 - 1; a
longer run (possible only in blocks above 8 MiB) is coded as several runs of the same byte, the later ones with
move-to-front rank 0 (`runs.h`, `RF_RUN_MAX`). P4B1 blocks (at most 4 MiB) never reach it.

## What the decoder checks (`frame.c` `prepare_j`, then `decode`)

Magic and version; n; B = the value above; every entry and its rows lie inside the frame; reserved byte 0; R <= 16;
P4B1's per-mode rules (len > 0; RAW has len = block length, every other mode len < block length; COPIED_COLUMN
len >= 9; COPIED and COPIED_COLUMN m + 4 <= 7/8 of the block; lag rules); R = rows(m) for the column modes and 0
otherwise; every row in 1..m; the payloads fill the frame exactly. Then the run decoder's own checks, every chain
of the inverse ending on its stored row, the copy expander's checks, and the CRC.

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

## Threads

The bytes do not depend on the thread count. Blocks are coded and decoded in parallel; with more decoder threads
than blocks, each block's inverse gets threads / k of them (histogram, links and chain groups). With one thread the
R chains of a block are walked interleaved in one task (`inverse.c` `chains()`).
