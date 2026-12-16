# P4X1 research contract · revision 1

The [C API](exchange.h) accepts a trusted 0–128 MiB length, non-null disjoint buffers and T1–T16. The selector knows only bytes, length and model eligibility. The decoder has no learned state. No persistent profiles, user files, format IDs or registered codecs are changed.

| Offset | Little-endian field |
|---|---|
| 0 | Four ASCII bytes P4X1 |
| 4 | 32-bit route tag: 0 raw, 1 P4B1 with 1 MiB blocks (policy 0), 5 P4B1 with 4 MiB blocks (policies 1 to 5), 7 M4C1 mixer. Other values are refused |
| 8 | Trusted raw size must match this 32-bit count |
| 12 | Payload bytes, excluding envelope, no trailing bytes |
| 16 | CRC32C over first 16 bytes then entire payload |
| 20 | Exactly one raw or strictly shrinking nested stream |

Policy 0 uses 1 MiB P4B1 blocks. Other P4B1 policies use 4 MiB. P4B1 records the block size but not the policy, so the envelope carries one tag per block-size class and the decoder refuses every other tag ([x4_tag](exchange.h)). Until 16 December each 4 MiB policy wrote its own tag, 2 to 6, and the decoder accepted any of those five on any 4 MiB frame: one stream had five valid encodings (review finding B155-2). Frames from policies 1, 2, 3 and 5 now carry tag 5 with unchanged payload and length. The tag names a block-size class, never the encoder's route. Their algorithm-selection labels are diagnostic. The inner records contain the actual transform decisions. M4 is a serial whole-block coder, automatic only to 8 MiB. Decoding rejects mismatched lengths and model family, checks inner integrity and reconstructs through the inner codec. Checksums detect accidental damage. They do not authenticate inputs. Discard output on error. Allocation failure is an error, never an invitation to silently switch algorithms.

## Capacity and cost

Maximum emitted bytes are n+20. Preferred allocation is 20 plus b4_bound(n) so a candidate can try an incompressible representation without a second output allocation. At a capacity between n+20 and the nested bound plus 19 inclusive, reserve the nested bound again in temporary heap. Below n+20, raw fallback is impossible and exact nested caps are used. The [capacity table](evidence/capacity.csv) gives both reservations. The full preferred capacity is still caller memory, even with zero encoder heap. Stacks, thread runtime, allocator and resident pages require separate accounting. Query encoder and decoder separately and enforce budgets before running.

## Composition

The [build](build.sh) changes only the selected frame translation unit. Ref uses the original P4B1. Scalar places output in caller storage. SIMD additionally dispatches delta and prefix-sum restoration. Full additionally uses the stricter paired inverse for supported blocks, retaining B4 fallback elsewhere. The optional forward transform and SIMD match-prefix kernel are isolated. The [portfolio](portfolio/README.md) is a separate encoder paying for both streams. It returns an ordinary P4X1 frame. No path receives an offline score. This envelope has no stream index, random access contract or production compatibility guarantee.
