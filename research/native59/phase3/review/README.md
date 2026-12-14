# Phase 2 packet and arena audit

Scope is the isolated code at `1c564ca7`. The suffix algorithms have a separate review. This note assumes ordinary 32-bit or wider unsigned arithmetic, disjoint buffers, valid malloc work aligned to eight bytes and an independently enforced raw size up to 128 MiB.

## Findings

- The trial chooses by **payload** length. For three zero bytes, static rANS needs two bytes. The trial also writes a 24-byte header, costing 26 bytes overall. A caller enforcing no expansion must price the complete candidate against its actual stored alternative. Preserve external fallback even when the winning mode is compressed.
- The KLZP admission limit is a memory policy. It rejects whole encoded outputs larger than 7n/8 without evaluating subsequent entropy coding. Treat rejected cases as unevaluated. An increased limit requires a fresh proof of both arenas.
- `klzp.h` requests NULL when no work is needed. The trial passes an available arena for n ≤ 8. The implementation deliberately ignores the pointer in that range and cannot emit a match before byte 9. Clarify this contract or pass NULL explicitly during integration.
- Trial errors discard partially written buffers. The 32-bit FNV comparison checks decoded content only. It supplies neither integrity for encoded bytes nor a guarantee of a unique encoding. A production decoder still needs the enclosing integrity check and independent length policy.
- The audit found no bound or restoration error in the reviewed paths under these assumptions. This does not qualify worker stacks, allocator overhead, speed, platform equivalence or format acceptance.

## Arena reasoning

Write L = floor(7n/8). In each trial m is n for the original or at most L for the predicted text. The predicted text lives in the last L arena bytes until gathering ends. Before then, the only live intervals are KLZP scratch and its output, or a 4m-byte SA, alignment padding and a slab large enough for both induced scratch and the subsequent m-byte column. The scratch requirement and aligned SA size are nondecreasing in m. Thus reserving at L suffices for every accepted prediction.

After gathering, at most floor(3m/2) packet bytes and strictly fewer than n candidate bytes coexist. This fits either entirely before the column or, after relocating that column to offset zero, after it in a span of m + floor(3m/2) + n. The latter is explicitly included. Even the rANS encoder may use its entire declared capacity. Caller output is updated only on a strict size improvement. If an earlier winner is too large, any later fitting winner overwrites all its own bytes. Equal lengths retain a fixed first choice.

During decode, expanded packets use no more than floor(3m/2) bytes in the front of the future 4m link table. The column is in caller output. Without prediction the table alone suffices. With prediction the restored m-byte text occupies the last m bytes of the arena during the link walk. 5L bounds both. The next stage consumes at most KLZP scratch + L. At the cap these calculations reproduce 686 MiB encode and 560 MiB decode, excluding I/O and stack. These bounds rely on the present stage lifetimes.

## Component invariants

- **KLZP.** Every nonzero reference is a position strictly before the current position. Sparse maps have at least twice as many slots as input bytes and probe at most the table size. Hash collisions can alter match opportunities but the same context sequence is reconstructed on both sides. Each overlap copy covers at most the currently available distance and then doubles that distance. A match consumes 4–259 bytes and all intermediate positions update the context.
- **KQLFC.** Current front is the previous run symbol, so only the first maximal run may use rank zero. A zero after a rank is therefore unambiguous, including the second zero distinguishing a long run in pair mode. A two-byte run costs at most three bytes, a three-byte run at most four. Every later ULEB digit requires sufficient extra run length to remain under floor(3r/2) for a run of length r. The sum of floors is bounded by the floor of the sum. Removing the incoming tail member and reinserting the old front maintains band counts. Ageing shifts every positive band down by one, preserving tail order.
- **KRange.** At a split the post-renormalisation interval straddles the midpoint and cannot lie wholly within the middle half. Width is at least 2^30, far above either branch's one-pseudocount denominator of at most 8193. Both subintervals remain nonempty. The full lower endpoint, exact consumed length and zero padding are checked by the decoder.
- **Static rANS.** Occupied frequencies are positive and reserve at least one slot for every remaining symbol, ending at 4096. Each spill divides the state by 256. Starting below 2^31, at most two spills bring it below the minimum threshold of 2^19. The post-spill state is at least 2048 times the current frequency, and below 524288 times that frequency. Re-encoding therefore returns a state in [2^23, 2^31). Counts, headers and restored endpoint are checked on decode.
- **Joint rank and run coder.** Positive gamma values fit through exponent 27, including the raw length cap. The rank activity recurrence preserves [0,12], keeping rank contexts in [0,15]. Run contexts span [16,31]. The shared-high-byte drain leaves two or more interval points. Half-count priors keep the split below the full width and a minimum split of one handles skew. First rank offsets and positive later ranks maintain a permutation with distinct neighbouring maximal runs. Endpoint and consumed lengths are exact.

## Regression checks

Run `research/native59/phase3/review/check.sh` outside reserved timing windows. The probe checks arena intervals around powers of two and the packet placement transition without allocating large blocks. For four small inputs it compares every one of the 1,024 masks against individually encoded candidates in precedence order, then verifies exact capacity, byte identity, restoration, short output rejection and canaries. It also reproduces the three-byte fallback example.
