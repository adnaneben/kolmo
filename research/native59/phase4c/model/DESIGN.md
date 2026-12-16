# Model and framing

The [C11 implementation](model.c) uses libc only. [model.h](model.h)
publishes a whole-buffer API. No shared mutable state, threading, production
codec registration, external search, comparator or fallback implementation
enters the candidate. Caller buffers must be disjoint. The caller supplies
an independently bounded exact output size. Treat any output as invalid
if the call fails.

## Prediction

Each channel maps a previous-byte context plus a nibble prefix to a page
of 15 binary nodes. One node stores counts for a zero and a one, each in
a byte. On overflow halve both, rounding up. A direct-mapped hash table
per channel holds one 16-bit tag per page. A tag change resets the page.
Hash aliases can affect the prediction, with identical updates at both
ends. Nibble contexts use a leading one marker and the already emitted
high nibble when coding the low nibble.

The backoff control starts at probability 1/2 and visits byte histories of
length 0, 1, 2, 3, 5 and 8. Each count pair contributes a smoothed estimate
`(ones + prior) / (zeros + ones + 1)` in Q16, rounded down and clamped
above zero.

The default mixer adds a case-folded current alphanumeric token, six
recent character classes, the second preceding byte and the fourth
preceding byte. All ten pairs supply approximate log odds in units of
1/32 bit using a quarter-count prior. The eleventh feature is the next
bit of a nominated earlier occurrence, signed and weighted by the length
of the successful streak. A hash hit requires the five preceding bytes
to match. Continuation uses the next earlier byte, including for overlapping
patterns. If an earlier bit in the current byte disagrees, the match
feature stays zero for the remainder of the byte.

The two learned weight rows depend on the longest recently seen history
and match strength at a bit pair, and on the last byte class at a bit
position. A bounded Q12 dot product of their summed weights yields an
approximate base-two logistic prediction. The implementation generates
both link tables locally by iterating a rounded Q16 approximation to
2^(1/32). Each weight receives a truncated integer update proportional to
feature times prediction error and is clipped to ±8,192. With at most 11
features of magnitude 384 the dot product fits in signed 32 bits. The
largest update numerator is under 26 million. Work is linear at fixed
alphabet, table limits and match-confidence cap.

## Private M4C1 frame

| Offset | Size | Meaning |
|---:|---:|---|
| 0 | 4 | ASCII M4C1 |
| 4 | 4 | Little-endian raw length in low 30 bits and mode in top two |
| 8 | 4 | Little-endian CRC32C of reconstructed bytes |
| 12 | 4 | Little-endian CRC32C of bytes 0–11 followed by the payload |
| 16 | variable | Literal bytes (0), backoff stream (1) or mixer stream (2) |

Mode 3 is invalid. Use the supplied exact frame length. Both checksums
use initial and final xor of all ones. They detect accidental corruption
and provide no authentication. The private magic has no assigned Kolmo id.

Each coded bit divides a closed 32-bit interval at
`lo + floor((hi - lo) * p1 / 65536)`. A one takes the inclusive lower
part. Both subintervals are nonempty because p1 lies between 1 and 65,535
and lo is strictly below hi before division. Emit each common leading
byte and widen by shifting in a zero byte at the bottom endpoint and
255 at the top. The final four bytes are the lower endpoint, most
significant byte first. The reader initializes a four-byte code, consumes
exactly one byte per normalization and requires code equal to the final
lower endpoint and no unused input.

If a coded payload cannot beat n, store n literals. A short caller buffer
cannot trigger a substitute larger frame. Up to the 128 MiB raw limit,
`m4_bound(n)` is n + 16. Above it the bound is zero and both scratch queries
return SIZE_MAX. No coded payload has fewer than four bytes.

## Scratch and attribution

The query reserves zero for n ≤ 4. Otherwise s is the next power of two
at or above n/4, clamped to 1,024 through 131,072. Backoff uses 6s pages.
Mix uses 10s pages, 4s unsigned 32-bit match offsets and one learner.
The common query covers either mode. With 32-byte pages and the observed
7,170-byte learner this caps at 44,047,362 bytes per simultaneous call.
The allocation is made once. A failure is reported independently of the
input's compressibility. Caller buffers, stack and allocator overhead are
excluded. This is an allocation bound, with no process RSS measurement.

This is original Kolmo research by Codex under Apache-2.0. The algorithms
use standard arithmetic interval subdivision, count smoothing, hash-based
prediction and online logistic regression. Together they form a
PAQ/lpaq-family context mixer (Matt Mahoney's PAQ series, in particular
lpaq1): hashed nibble pages with check tags and count-pair states, a
match model, a small logistic mixer with selected weight rows and a
carryless binary arithmetic coder. lpaq1 and paq8 are GPL. No side-by-side
comparison with their sources has been made ([provenance](../PROVENANCE.md)). Prior Kolmo research documents
and public test contracts informed the experiment. No vendor code,
probability tables or third-party implementation were imported into the
candidate. [baseline.c](baseline.c) explicitly calls the historical test
oracle for comparison only. The provenance review and full replacement
requirements in docs/ACCEPTANCE.md remain open.
