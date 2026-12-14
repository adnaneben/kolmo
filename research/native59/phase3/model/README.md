# Run and future rank coder

The input is a Burrows–Wheeler column. There is no dependence on the sorter, the original data or any outside dictionary. This is an experimental format. Variant 0 uses a context mixer. Variant 1 uses the same sequence of decisions and one count model. The enclosing experiment must specify variant, original size, compressed size and integrity check.

## Queue invariant

Replace each maximal run by one symbol. At a given run the queue lists all remaining distinct symbols in the order they will first appear, including the current symbol at position zero. The stream begins with the initial queue, one byte per symbol preceded by its length minus one. Empty input is a separate zero-byte case.

1. The queue front gives the symbol. Encode its run length, then its position in the next queue. This lets both sides use the current symbol and its length when modelling the rank.
2. With L live symbols the possible positions are 1 through L−1. The next run must use another symbol. Use L to signal that this symbol has no further run. The decoder removes the front and reinserts it at the coded position unless it retired. This produces exactly the queue for the next run by the definition of first occurrence.
3. The remaining input must contain at least one byte per live symbol. Cap a run at remaining length minus L plus one. Check the lower bound again after the rank update. With only one live symbol, the entire remainder is that symbol. Each ordinary step consumes at least one byte. The algorithm cannot run indefinitely on malformed input.

For encoding, split *run starts* into groups by 128 KiB of column positions. A run crossing a boundary belongs only to its start group. In reverse group order build the queue for each boundary by scanning local starts forward, then appending symbols from the next boundary that did not occur locally. Boundary after the last group is empty. Within one group, visit starts backwards from the known next boundary, record the current index and move the symbol to the front. An absent symbol records zero and is added. Looking up the rank for each start in forward order now implements the invariant. The first-occurrence list is transmitted only once. These internal groups never reset probabilities and are separate from independently coded entropy blocks.

## Adaptive model and bounds

Each positive number is split into a unary exponent and the remaining binary digits, suppressing decisions implied by the inclusive upper bound. Decoded exponents are at most 27. The exact prefix table uses indices at most 543, and the pooled tables use 0–63. Magnitude classes are capped at 7. The running activity A advances by subtracting floor(A/8) and adding the new magnitude. Starting at zero it stays in 0–56, giving trend indices 0–3.

Variant 0 mixes short and long prefix counts with five additional contexts. These use recent activity in both streams, recent magnitude history, current symbol, previous magnitudes of this symbol, and a hash of the previous and current symbols. Each count pair contributes a smoothed binary log-odds estimate. The mixer trains signed integer weights from observed minus predicted probability, grouped by stream, decision class and trend. Every multiplication uses bounded integer values. Counts stay below 224, absolute log-odds below 2,304 in Q8 and absolute weights at most 8,192 in Q12. The sum of eight products fits signed 32 bits. Integer squaring and a fixed-point geometric recurrence generate probability tables. No floating-point rounding or serialized model parameters are required.

The 32-bit inclusive arithmetic interval always has different high bytes before the next split. Its width is at least two, and the split assigns both outcomes at least one value. Both directions drain common high bytes. The encoder finishes with the four-byte lower endpoint. The decoder must consume the exact byte count and finish on that endpoint. This detects missing and extra bytes but is not an integrity check.

Scalar arm64 workspace is 729,544 bytes through 128 MiB, shared between at most 1,025 boundary queues, one 128 KiB rank array and predictor state. Both APIs require the same caller arena for simplicity. Neither allocates memory. The decoder never needs the boundary or rank arrays. Time is linear with fixed alphabet and length caps, with at most two 55-decision integers per run. Memory traffic for queue moves and mixer updates needs separate measurement.

## Verification

`./check.sh` compares optimized and ASan+UBSan builds. The small screen includes tiny inputs, a complete group with no start, an active alphabet change at a boundary, output canaries, exact and short capacity, endpoint and length rejection and invalid workspace. Run `./check.sh full` outside reserved windows for all ternary columns through length seven, random and patterned inputs around both group boundaries, and both model variants.
